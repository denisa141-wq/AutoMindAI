#include "learning/devagent_apsds_client.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <string_view>
#include <system_error>
#include <utility>

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace automind::learning::apsds {
namespace {
constexpr std::uint32_t kMagic = 0x414d4149U;
constexpr std::uint16_t kVersion = 1U;
constexpr std::size_t kRequestHeaderSize = 24U;
constexpr std::size_t kResponseHeaderSize = 12U;
constexpr std::uint32_t kMaxResponseBytes = 8192U;
constexpr std::size_t kMaxSubmitBytes = 8192U;
constexpr auto kTimeout = std::chrono::seconds(5);

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
void put16(std::uint8_t* p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>(v >> 8U);
    p[1] = static_cast<std::uint8_t>(v);
}
void put32(std::uint8_t* p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>(v >> 24U);
    p[1] = static_cast<std::uint8_t>(v >> 16U);
    p[2] = static_cast<std::uint8_t>(v >> 8U);
    p[3] = static_cast<std::uint8_t>(v);
}
std::uint16_t get16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8U) | p[1]);
}
std::uint32_t get32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24U) |
           (static_cast<std::uint32_t>(p[1]) << 16U) |
           (static_cast<std::uint32_t>(p[2]) << 8U) | p[3];
}
#endif
bool valid_id(const std::string& s) {
    if (s.empty() || s.size() > 127U) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return c >= 0x21U && c != 0x7fU && c != static_cast<unsigned char>('|');
    });
}
bool valid_domain(const std::string& s) {
    if (s.empty() || s.size() > 128U) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
               c == '.' || c == '_' || c == '-';
    });
}
bool valid_text(const std::string& s, std::size_t limit) {
    if (s.empty() || s.size() > limit) return false;
    return std::none_of(s.begin(), s.end(), [](unsigned char c) {
        return c < 0x20U || c == 0x7fU || c == static_cast<unsigned char>('|');
    });
}
std::string hex_encode(const std::string& s) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() * 2U);
    for (const unsigned char c : s) {
        out.push_back(digits[c >> 4U]);
        out.push_back(digits[c & 0x0fU]);
    }
    return out;
}
bool split_exact(const std::string& s, char delimiter, std::size_t expected,
                 std::vector<std::string>& fields) {
    fields.clear();
    std::size_t begin = 0;
    for (;;) {
        const auto end = s.find(delimiter, begin);
        fields.emplace_back(s.substr(begin, end == std::string::npos ? end : end - begin));
        if (end == std::string::npos) break;
        begin = end + 1U;
    }
    return fields.size() == expected;
}
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
bool peer_uid_matches(int fd, uid_t uid) {
#if defined(__linux__) && defined(SO_PEERCRED)
    struct Credentials { pid_t pid; uid_t uid; gid_t gid; } credentials{};
    socklen_t size = sizeof(credentials);
    return ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) == 0 &&
           credentials.uid == uid;
#else
    uid_t peer_uid = 0;
    gid_t peer_gid = 0;
    return ::getpeereid(fd, &peer_uid, &peer_gid) == 0 && peer_uid == uid;
#endif
}
bool current_process_in_group(gid_t expected_group) {
    if (::getegid() == expected_group) return true;
    const int count = ::getgroups(0, nullptr);
    if (count < 0) return false;
    std::vector<gid_t> groups(static_cast<std::size_t>(count));
    if (count != 0 && ::getgroups(count, groups.data()) != count) return false;
    return std::find(groups.begin(), groups.end(), expected_group) != groups.end();
}
bool wait_fd(int fd, short events, std::chrono::steady_clock::time_point deadline) {
    for (;;) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
        pollfd pfd{fd, events, 0};
        const int rc = ::poll(&pfd, 1, static_cast<int>(std::clamp<std::int64_t>(ms.count(), 1, 100)));
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) { if (rc == 0) continue; return false; }
        if ((pfd.revents & events) != 0) return true;
        if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) return false;
    }
}
bool transfer(int fd, void* data, std::size_t size, bool writing,
              std::chrono::steady_clock::time_point deadline) {
    auto* bytes = static_cast<std::uint8_t*>(data);
    std::size_t done = 0;
    while (done < size) {
        if (!wait_fd(fd, writing ? POLLOUT : POLLIN, deadline)) return false;
        ssize_t n = 0;
        if (writing) {
            int flags = 0;
#ifdef MSG_NOSIGNAL
            flags |= MSG_NOSIGNAL;
#endif
            n = ::send(fd, bytes + done, size - done, flags);
        } else {
            n = ::recv(fd, bytes + done, size - done, 0);
        }
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (n <= 0) return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
}
#endif
} // namespace

DevAgentApsdsClient::DevAgentApsdsClient(std::filesystem::path socket_path)
    : socket_path_(std::move(socket_path)) {}

DevAgentIpcResult DevAgentApsdsClient::status() const {
    return request(1U);
}
DevAgentIpcResult DevAgentApsdsClient::goals() const {
    return request(7U);
}
DevAgentIpcResult DevAgentApsdsClient::authorize_step(
    const std::string& goal_id, const std::string& step_id) const {
    if (!valid_id(goal_id) || !valid_id(step_id))
        return {DevAgentIpcStatus::Rejected, "Invalid goal or step identifier"};
    return request(8U, goal_id, step_id);
}
DevAgentIpcResult DevAgentApsdsClient::submit_engineering_goal(
    const std::string& id, const std::string& title, unsigned priority,
    const std::string& evidence_source, const std::string& evidence,
    const std::string& step_id, const std::string& step_description) const {
    if (!valid_id(id) || !valid_id(step_id) || !valid_text(title, 512U) ||
        !valid_text(evidence_source, 512U) || !valid_text(evidence, 4096U) ||
        !valid_text(step_description, 2048U) || priority > 100U) {
        return {DevAgentIpcStatus::Rejected, "Invalid or oversized APSDS proposal fields"};
    }
    std::string payload = "v=1\ntitle_hex=" + hex_encode(title) +
        "\npriority=" + std::to_string(priority) +
        "\nresources=1\nrisk=internal\nevidence_source_hex=" + hex_encode(evidence_source) +
        "\nevidence_observation_hex=" + hex_encode(evidence) +
        "\nstep_id_hex=" + hex_encode(step_id) +
        "\nstep_description_hex=" + hex_encode(step_description) +
        "\nrequires_approval=1";
    if (payload.size() > kMaxSubmitBytes)
        return {DevAgentIpcStatus::Rejected, "APSDS proposal exceeds protocol limit"};
    // Exactly one attempt. A lost response after dispatch is indeterminate.
    return request(9U, id, "engineering", payload);
}

DevAgentIpcResult DevAgentApsdsClient::request(
    std::uint16_t command, const std::string& id,
    const std::string& type, const std::string& payload) const {
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    if ((command == 9U && (!valid_id(id) || !valid_domain(type) ||
         payload.empty() || payload.size() > kMaxSubmitBytes)) ||
        (command == 8U && (!valid_id(id) || !valid_id(type) || !payload.empty())) ||
        ((command == 1U || command == 7U) && (!id.empty() || !type.empty() || !payload.empty()))) {
        return {DevAgentIpcStatus::Rejected, "Invalid Runtime Control request"};
    }
    if (socket_path_.empty() || !socket_path_.is_absolute())
        return {DevAgentIpcStatus::TransportError,
                "Control socket path must be a non-empty absolute path"};
    std::error_code ec;
    auto absolute = socket_path_.lexically_normal();
    auto parent = std::filesystem::weakly_canonical(absolute.parent_path(), ec);
    if (ec) return {DevAgentIpcStatus::TransportError, "Cannot canonicalize socket directory"};
    const auto path = parent / absolute.filename();
    if (path.string().size() >= sizeof(sockaddr_un::sun_path))
        return {DevAgentIpcStatus::TransportError, "Control socket path exceeds platform limit"};
    struct stat socket_stat{};
    struct stat parent_stat{};
    if (::lstat(path.c_str(), &socket_stat) != 0 || !S_ISSOCK(socket_stat.st_mode))
        return {DevAgentIpcStatus::TransportError, "Control endpoint is missing or not a socket"};
    const auto socket_mode = static_cast<mode_t>(socket_stat.st_mode & 0777);
    // Support both a private same-user endpoint (0600) and the explicitly
    // provisioned service endpoint (0660) whose group grants the client UID
    // access. The parent must remain owned by the service UID, share the
    // socket group, and never be group/world writable.
    const bool private_socket = socket_stat.st_uid == ::geteuid() && socket_mode == 0600;
    const bool group_authorized_socket = socket_mode == 0660 &&
        current_process_in_group(socket_stat.st_gid);
    if (::stat(parent.c_str(), &parent_stat) != 0 || !S_ISDIR(parent_stat.st_mode) ||
        parent_stat.st_uid != socket_stat.st_uid || parent_stat.st_gid != socket_stat.st_gid ||
        (parent_stat.st_mode & (S_IWGRP | S_IWOTH)) != 0 ||
        (socket_stat.st_mode & (S_ISUID | S_ISGID | S_ISVTX)) != 0 ||
        (!private_socket && !group_authorized_socket)) {
        return {DevAgentIpcStatus::TransportError, "Control socket ownership or permissions are unsafe"};
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return {DevAgentIpcStatus::TransportError, "Cannot create IPC socket"};
    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    const int old_flags = ::fcntl(fd, F_GETFD);
    const int status_flags = ::fcntl(fd, F_GETFL);
    if (old_flags < 0 || status_flags < 0 ||
        ::fcntl(fd, F_SETFD, old_flags | FD_CLOEXEC) != 0 ||
        ::fcntl(fd, F_SETFL, status_flags | O_NONBLOCK) != 0) {
        ::close(fd);
        return {DevAgentIpcStatus::TransportError, "Cannot secure IPC socket descriptor"};
    }
#if defined(SO_NOSIGPIPE)
    const int no_sigpipe = 1;
    if (::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe)) != 0) {
        ::close(fd);
        return {DevAgentIpcStatus::TransportError, "Cannot disable SIGPIPE on IPC socket"};
    }
#endif
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto path_string = path.string();
    std::memcpy(address.sun_path, path_string.c_str(), path_string.size() + 1U);
    const int connect_result = ::connect(
        fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    if (connect_result != 0 && errno != EINPROGRESS && errno != EAGAIN) {
        ::close(fd);
        return {DevAgentIpcStatus::TransportError,
                "IPC connect failed before request dispatch"};
    }
    if (connect_result != 0) {
        if (!wait_fd(fd, POLLOUT, deadline)) {
            ::close(fd);
            return {DevAgentIpcStatus::TransportError,
                    "IPC connect timed out before request dispatch"};
        }
        int connect_error = 0;
        socklen_t connect_error_size = sizeof(connect_error);
        if (::getsockopt(fd, SOL_SOCKET, SO_ERROR,
                         &connect_error, &connect_error_size) != 0 || connect_error != 0) {
            ::close(fd);
            return {DevAgentIpcStatus::TransportError,
                    "IPC connection could not be established"};
        }
    }
    if (!peer_uid_matches(fd, socket_stat.st_uid)) {
        ::close(fd);
        return {DevAgentIpcStatus::TransportError, "Runtime control peer UID mismatch"};
    }
    std::array<std::uint8_t, kRequestHeaderSize> header{};
    put32(header.data(), kMagic);
    put16(header.data() + 4U, kVersion);
    put16(header.data() + 6U, command);
    put32(header.data() + 12U, static_cast<std::uint32_t>(id.size()));
    put32(header.data() + 16U, static_cast<std::uint32_t>(type.size()));
    put32(header.data() + 20U, static_cast<std::uint32_t>(payload.size()));
    const auto write_part = [&](const void* ptr, std::size_t size) {
        return size == 0U || transfer(fd, const_cast<void*>(ptr), size, true, deadline);
    };
    bool dispatched = write_part(header.data(), header.size()) &&
        write_part(id.data(), id.size()) && write_part(type.data(), type.size()) &&
        write_part(payload.data(), payload.size());
    if (!dispatched) {
        ::close(fd);
        return {command == 9U ? DevAgentIpcStatus::Indeterminate : DevAgentIpcStatus::TransportError,
                "IPC request write failed; submission may have reached DevAgent"};
    }
    std::array<std::uint8_t, kResponseHeaderSize> response_header{};
    if (!transfer(fd, response_header.data(), response_header.size(), false, deadline)) {
        ::close(fd);
        return {command == 9U ? DevAgentIpcStatus::Indeterminate : DevAgentIpcStatus::TransportError,
                "IPC response lost; submission may have been persisted"};
    }
    const auto code = get16(response_header.data() + 6U);
    const auto length = get32(response_header.data() + 8U);
    if (get32(response_header.data()) != kMagic ||
        get16(response_header.data() + 4U) != kVersion || code > 2U ||
        length > kMaxResponseBytes) {
        ::close(fd);
        return {command == 9U ? DevAgentIpcStatus::Indeterminate : DevAgentIpcStatus::TransportError,
                "Invalid Runtime Control response header"};
    }
    std::string message(length, '\0');
    if (length != 0U && !transfer(fd, message.data(), length, false, deadline)) {
        ::close(fd);
        return {command == 9U ? DevAgentIpcStatus::Indeterminate : DevAgentIpcStatus::TransportError,
                "Incomplete Runtime Control response"};
    }
    ::close(fd);
    if (code == 0U) return {DevAgentIpcStatus::Success, std::move(message)};
    if (code == 1U) return {DevAgentIpcStatus::Rejected, std::move(message)};
    // Runtime Control Error can be emitted after a handler has already changed
    // persistent state (for example, when its response exceeds the wire limit).
    // A dispatched Submit must therefore remain indeterminate, never retryable.
    return {command == 9U ? DevAgentIpcStatus::Indeterminate
                          : DevAgentIpcStatus::TransportError,
            std::move(message)};
#else
    (void)command; (void)id; (void)type; (void)payload;
    return {DevAgentIpcStatus::Unsupported,
            "Runtime Control v1 Unix-domain transport is unsupported on this platform"};
#endif
}

bool DevAgentApsdsClient::parse_goals(
    const std::string& message, std::vector<DevAgentRemoteGoal>& output,
    std::string& error) {
    output.clear();
    error.clear();
    if (message.size() > kMaxResponseBytes || message.empty()) {
        error = "Goals response is empty or oversized";
        return false;
    }
    std::vector<std::string> lines;
    std::size_t pos = 0;
    while (pos <= message.size()) {
        const auto end = message.find('\n', pos);
        lines.emplace_back(message.substr(pos, end == std::string::npos ? end : end - pos));
        if (end == std::string::npos) break;
        pos = end + 1U;
    }
    if (lines.empty() || lines.front().rfind("goals=", 0U) != 0U) {
        error = "Goals response has no count header";
        return false;
    }
    std::size_t expected = 0;
    const auto count_text = std::string_view(lines.front()).substr(6U);
    const auto parsed = std::from_chars(count_text.data(), count_text.data() + count_text.size(), expected);
    if (parsed.ec != std::errc{} || parsed.ptr != count_text.data() + count_text.size() ||
        expected > 256U) {
        error = "Goals count is invalid";
        return false;
    }
    for (std::size_t i = 1; i < lines.size(); ++i) {
        std::vector<std::string> fields;
        if (lines[i].rfind("goal=", 0U) == 0U) {
            if (!split_exact(lines[i].substr(5U), '|', 4U, fields) ||
                !valid_id(fields[0]) || !valid_text(fields[1], 512U) ||
                !valid_domain(fields[2]) ||
                (fields[3] != "active" && fields[3] != "blocked" &&
                 fields[3] != "completed" && fields[3] != "rejected")) {
                error = "Malformed or ambiguous goal record";
                output.clear();
                return false;
            }
            if (std::any_of(output.begin(), output.end(), [&](const auto& g) { return g.id == fields[0]; })) {
                error = "Duplicate goal identifier in Goals response";
                output.clear();
                return false;
            }
            output.push_back({fields[0], fields[1], fields[2], fields[3], {}});
        } else if (lines[i].rfind("step=", 0U) == 0U) {
            if (!split_exact(lines[i].substr(5U), '|', 5U, fields) ||
                !valid_id(fields[0]) || !valid_id(fields[1]) ||
                (fields[2] != "approval" && fields[2] != "no-approval") ||
                (fields[3] != "approved" && fields[3] != "pending") ||
                (fields[4] != "completed" && fields[4] != "pending")) {
                error = "Malformed or ambiguous step record";
                output.clear();
                return false;
            }
            const auto goal = std::find_if(output.begin(), output.end(),
                [&](const auto& g) { return g.id == fields[0]; });
            if (goal == output.end()) {
                error = "Step record references an unknown goal";
                output.clear();
                return false;
            }
            if (std::any_of(goal->steps.begin(), goal->steps.end(),
                [&](const auto& s) { return s.id == fields[1]; })) {
                error = "Duplicate step identifier in goal";
                output.clear();
                return false;
            }
            goal->steps.push_back({fields[1], fields[2] == "approval",
                                   fields[3] == "approved", fields[4] == "completed"});
        } else {
            error = "Unknown or empty record in Goals response";
            output.clear();
            return false;
        }
    }
    if (output.size() != expected) {
        error = "Goals count does not match the number of parsed goals";
        output.clear();
        return false;
    }
    return true;
}

} // namespace automind::learning::apsds
