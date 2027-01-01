#include "automindai/runtime_control.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <string_view>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#elif defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif


namespace automindai {
namespace {

bool decode_hex_field(std::string_view input, std::string& output,
                      const bool response_safe = false) {
    if (input.size() % 2U != 0U || input.size() > 8192U) return false;
    output.clear();
    output.reserve(input.size() / 2U);
    const auto nibble = [](const char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < input.size(); i += 2U) {
        const int hi = nibble(input[i]);
        const int lo = nibble(input[i + 1U]);
        if (hi < 0 || lo < 0) return false;
        const char value = static_cast<char>((hi << 4) | lo);
        if (value == '\0' || value == '\r' ||
            (response_safe && (value == '\n' || value == '|'))) return false;
        output.push_back(value);
    }
    return true;
}

bool parse_apsds_proposal(
    const std::string& id, const std::string& domain, const std::string& payload,
    apsds::Proposal& proposal, std::string& error) {
    if (id.empty() || id.size() > 127U || domain.empty() || domain.size() > 128U ||
        payload.size() > 8192U) {
        error = "APSDS proposal exceeds field limits";
        return false;
    }
    proposal.id = id;
    proposal.domain = domain;
    bool version_seen=false, title_seen=false, priority_seen=false, resources_seen=false, risk_seen=false;
    bool evidence_source_seen=false, evidence_observation_seen=false;
    bool step_id_seen=false, step_description_seen=false, approval_seen=false;
    std::string evidence_source, evidence_observation, step_id, step_description;
    std::size_t position=0;
    while (position < payload.size()) {
        const auto end = payload.find('\n', position);
        const auto line = std::string_view(payload).substr(
            position, (end == std::string::npos ? payload.size() : end) - position);
        position = end == std::string::npos ? payload.size() : end + 1U;
        if (line.empty()) continue;
        const auto split = line.find('=');
        if (split == std::string_view::npos) { error="Malformed APSDS proposal field"; return false; }
        const auto key=line.substr(0,split);
        const auto value=line.substr(split+1U);
        const auto parse_unsigned=[&](unsigned& out) {
            const auto result=std::from_chars(value.data(),value.data()+value.size(),out);
            return result.ec==std::errc{} && result.ptr==value.data()+value.size();
        };
        if (key=="v") {
            if (version_seen || value!="1") {
                error="Unsupported or duplicate APSDS proposal version";
                return false;
            }
            version_seen=true;
        } else if (key=="title_hex") {
            if (title_seen || !decode_hex_field(value,proposal.title,true)) { error="Invalid APSDS title"; return false; }
            title_seen=true;
        } else if (key=="priority") {
            unsigned v=0; if(priority_seen||!parse_unsigned(v)||v>100U){error="Invalid APSDS priority";return false;}
            proposal.priority=static_cast<int>(v); priority_seen=true;
        } else if (key=="resources") {
            unsigned v=0; if(resources_seen||!parse_unsigned(v)||v==0U||v>100U){error="Invalid APSDS resource units";return false;}
            proposal.resource_units=v; resources_seen=true;
        } else if (key=="risk") {
            if(risk_seen){error="Duplicate APSDS risk";return false;}
            if(value=="internal") proposal.risk=apsds::Risk::InternalReversible;
            else if(value=="external") proposal.risk=apsds::Risk::External;
            else if(value=="irreversible") proposal.risk=apsds::Risk::Irreversible;
            else if(value=="safety-critical") proposal.risk=apsds::Risk::SafetyCritical;
            else {error="Invalid APSDS risk";return false;}
            risk_seen=true;
        } else if (key=="evidence_source_hex") {
            if(evidence_source_seen||!decode_hex_field(value,evidence_source)){error="Invalid APSDS evidence source";return false;}
            evidence_source_seen=true;
        } else if (key=="evidence_observation_hex") {
            if(evidence_observation_seen||!decode_hex_field(value,evidence_observation)){error="Invalid APSDS evidence observation";return false;}
            evidence_observation_seen=true;
        } else if (key=="step_id_hex") {
            if(step_id_seen||!decode_hex_field(value,step_id,true)){error="Invalid APSDS step id";return false;}
            step_id_seen=true;
        } else if (key=="step_description_hex") {
            if(step_description_seen||!decode_hex_field(value,step_description)){error="Invalid APSDS step description";return false;}
            step_description_seen=true;
        } else if (key=="requires_approval") {
            if(approval_seen||(value!="0"&&value!="1")){error="Invalid APSDS approval flag";return false;}
            proposal.steps.push_back({step_id,step_description,value=="1",false,false});
            approval_seen=true;
        } else { error="Unknown APSDS proposal field"; return false; }
    }
    if (!version_seen||!title_seen||!priority_seen||!resources_seen||!risk_seen||
        !evidence_source_seen||!evidence_observation_seen||!step_id_seen||
        !step_description_seen||!approval_seen) {
        error="APSDS proposal is missing required fields";
        return false;
    }
    if (proposal.steps.size()!=1U || proposal.steps.front().id.empty() ||
        proposal.steps.front().description.empty() || evidence_source.empty() ||
        evidence_observation.empty() || proposal.title.empty()) {
        error="APSDS proposal contains empty required values";
        return false;
    }
    proposal.evidence.push_back({std::move(evidence_source),std::move(evidence_observation)});
    return true;
}

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
class ScopedFd final {
public:
    explicit ScopedFd(const int fd = -1) noexcept : fd_(fd) {}
    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;
    ~ScopedFd() {
        if (fd_ >= 0) {
            (void)::close(fd_);
        }
    }
    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] int release() noexcept {
        const int result = fd_;
        fd_ = -1;
        return result;
    }
private:
    int fd_;
};

constexpr std::uint32_t kMagic = 0x414d4149U;
constexpr std::uint16_t kVersion = 1;
constexpr std::size_t kRequestHeaderSize = 24;
constexpr std::size_t kResponseHeaderSize = 12;
constexpr std::uint32_t kMaxRequestBytes = 1024U * 1024U;
constexpr std::uint32_t kMaxResponseBytes = 8192U;
constexpr auto kIoTimeout = std::chrono::seconds(5);

enum class ResponseCode : std::uint16_t {
    Ok = 0,
    Rejected = 1,
    Error = 2
};

bool valid_type(const std::string& type) {
    if (type.empty() || type.size() > 128) {
        return false;
    }
    for (const unsigned char character : type) {
        const bool lower = character >= 'a' && character <= 'z';
        const bool digit = character >= '0' && character <= '9';
        const bool punctuation = character == '.' || character == '_' || character == '-';
        if (!lower && !digit && !punctuation) {
            return false;
        }
    }
    const auto first = static_cast<unsigned char>(type.front());
    return (first >= 'a' && first <= 'z') || (first >= '0' && first <= '9');
}

bool valid_id_suffix(const std::string& id) {
    if (id.empty() || id.size() > 127) {
        return false;
    }
    return std::none_of(id.begin(), id.end(), [](const unsigned char character) {
        return character < 0x20 || character == 0x7f || character == '|';
    });
}

void append_u16(std::vector<std::uint8_t>& output, const std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>(value & 0xffU));
}

void append_u32(std::vector<std::uint8_t>& output, const std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>(value & 0xffU));
}

std::uint16_t read_u16(const std::uint8_t* input) {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(input[0]) << 8U) |
        static_cast<std::uint16_t>(input[1]));
}

std::uint32_t read_u32(const std::uint8_t* input) {
    return (static_cast<std::uint32_t>(input[0]) << 24U) |
           (static_cast<std::uint32_t>(input[1]) << 16U) |
           (static_cast<std::uint32_t>(input[2]) << 8U) |
           static_cast<std::uint32_t>(input[3]);
}

std::string task_state_name(const TaskState state) {
    switch (state) {
        case TaskState::Pending: return "Pending";
        case TaskState::Running: return "Running";
        case TaskState::Paused: return "Paused";
        case TaskState::Completed: return "Completed";
        case TaskState::Cancelled: return "Cancelled";
        case TaskState::Failed: return "Failed";
        case TaskState::CancelRequested: return "CancelRequested";
        case TaskState::Quarantined: return "Quarantined";
    }
    return "Unknown";
}

std::string priority_name(const TaskPriority priority) {
    switch (priority) {
        case TaskPriority::Low: return "Low";
        case TaskPriority::Normal: return "Normal";
        case TaskPriority::High: return "High";
        case TaskPriority::Critical: return "Critical";
    }
    return "Unknown";
}

std::string state_name(const RuntimeSupervisor::State state) {
    switch (state) {
        case RuntimeSupervisor::State::Stopped: return "Stopped";
        case RuntimeSupervisor::State::Starting: return "Starting";
        case RuntimeSupervisor::State::Running: return "Running";
        case RuntimeSupervisor::State::Restarting: return "Restarting";
        case RuntimeSupervisor::State::Stopping: return "Stopping";
        case RuntimeSupervisor::State::Degraded: return "Degraded";
    }
    return "Unknown";
}

bool set_cloexec(const int fd) {
    const int flags = ::fcntl(fd, F_GETFD);
    return flags >= 0 && ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}

bool set_nonblocking(const int fd) {
    const int flags = ::fcntl(fd, F_GETFL);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

bool set_no_sigpipe(const int fd) {
#if defined(SO_NOSIGPIPE)
    const int enabled = 1;
    return ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) == 0;
#else
    (void)fd;
    return true;
#endif
}

bool peer_is_uid(const int fd, const uid_t expected_uid) {
#if defined(__linux__) && defined(SO_PEERCRED)
    struct PeerCredentials { pid_t process_id; uid_t user_id; gid_t group_id; } credentials {};
    socklen_t length = sizeof(credentials);
    return ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &length) == 0 &&
           credentials.user_id == expected_uid;
#elif defined(__APPLE__) || defined(__FreeBSD__)
    uid_t user_id = 0; gid_t group_id = 0;
    return ::getpeereid(fd, &user_id, &group_id) == 0 && user_id == expected_uid;
#else
    (void)fd; (void)expected_uid; return false;
#endif
}

bool peer_is_allowed_user(const int fd, const std::vector<std::uint32_t>& allowed_uids) {
    if (peer_is_uid(fd, ::geteuid())) return true;
#if defined(__linux__) && defined(SO_PEERCRED)
    struct PeerCredentials { pid_t process_id; uid_t user_id; gid_t group_id; } credentials {};
    socklen_t length = sizeof(credentials);
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &length) != 0) return false;
    return std::find(allowed_uids.begin(), allowed_uids.end(),
                     static_cast<std::uint32_t>(credentials.user_id)) != allowed_uids.end();
#elif defined(__APPLE__) || defined(__FreeBSD__)
    uid_t user_id=0; gid_t group_id=0;
    if (::getpeereid(fd,&user_id,&group_id)!=0) return false;
    return std::find(allowed_uids.begin(),allowed_uids.end(),
                     static_cast<std::uint32_t>(user_id))!=allowed_uids.end();
#else
    (void)fd; (void)allowed_uids; return false;
#endif
}

bool wait_for_io(
    const int fd,
    const short events,
    const std::stop_token stop_token,
    const std::chrono::steady_clock::time_point deadline) {
    while (!stop_token.stop_requested()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return false;
        }
        const auto remaining =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
        const auto timeout = static_cast<int>(
            std::clamp<std::int64_t>(remaining.count(), 1, 100));
        pollfd descriptor{fd, events, 0};
        const int result = ::poll(&descriptor, 1, timeout);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result < 0) {
            return false;
        }
        if (result == 0) {
            continue;
        }
        if ((descriptor.revents & events) != 0) {
            return true;
        }
        if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            return false;
        }
    }
    return false;
}

bool read_exact(
    const int fd,
    void* destination,
    const std::size_t size,
    const std::stop_token stop_token,
    const std::chrono::steady_clock::time_point deadline) {
    auto* output = static_cast<std::uint8_t*>(destination);
    std::size_t offset = 0;
    while (offset < size) {
        if (!wait_for_io(fd, POLLIN, stop_token, deadline)) {
            return false;
        }
        const auto received = ::recv(fd, output + offset, size - offset, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received <= 0) {
            return false;
        }
        offset += static_cast<std::size_t>(received);
    }
    return true;
}

bool write_exact(
    const int fd,
    const void* source,
    const std::size_t size,
    const std::stop_token stop_token,
    const std::chrono::steady_clock::time_point deadline) {
    const auto* input = static_cast<const std::uint8_t*>(source);
    std::size_t offset = 0;
    while (offset < size) {
        if (!wait_for_io(fd, POLLOUT, stop_token, deadline)) {
            return false;
        }
        int flags = 0;
#if defined(MSG_NOSIGNAL)
        flags |= MSG_NOSIGNAL;
#endif
        const auto sent = ::send(fd, input + offset, size - offset, flags);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            return false;
        }
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

bool socket_parent_is_private(const std::filesystem::path& parent, const uid_t expected_owner,
                              std::string& error) {
    struct stat status {};
    if (::stat(parent.c_str(), &status) != 0) {
        error = std::string("Cannot inspect control socket directory: ") + std::strerror(errno);
        return false;
    }
    if (!S_ISDIR(status.st_mode) || status.st_uid != expected_owner ||
        (status.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        error = "Control socket directory must be owned by the socket owner and not group/world writable";
        return false;
    }
    return true;
}

bool encode_request(
    const RuntimeControlRequest& request,
    std::vector<std::uint8_t>& header,
    std::string& error) {
    std::uint32_t id_length = 0;
    std::uint32_t type_length = 0;
    std::uint32_t payload_length = 0;
    std::uint8_t priority = 0;

    if (request.command == RuntimeControlCommand::Enqueue) {
        if (!valid_type(request.type) || !valid_id_suffix(request.id) ||
            request.payload.size() > kMaxRequestBytes ||
            static_cast<unsigned int>(request.priority) >
                static_cast<unsigned int>(TaskPriority::Critical)) {
            error = "Invalid enqueue request fields";
            return false;
        }
        id_length = static_cast<std::uint32_t>(request.id.size());
        type_length = static_cast<std::uint32_t>(request.type.size());
        payload_length = static_cast<std::uint32_t>(request.payload.size());
        priority = static_cast<std::uint8_t>(request.priority);
    } else if (request.command == RuntimeControlCommand::ApsdsSubmitGoal) {
        if (!valid_type(request.type) || !valid_id_suffix(request.id) ||
            request.payload.empty() || request.payload.size() > 8192U) {
            error = "Invalid APSDS submit fields"; return false;
        }
        id_length=static_cast<std::uint32_t>(request.id.size());
        type_length=static_cast<std::uint32_t>(request.type.size());
        payload_length=static_cast<std::uint32_t>(request.payload.size());
    } else if (request.command == RuntimeControlCommand::ApsdsAuthorizeStep) {
        if (!valid_id_suffix(request.id) || !valid_id_suffix(request.type) || !request.payload.empty()) {
            error = "Invalid APSDS authorization fields"; return false;
        }
        id_length = static_cast<std::uint32_t>(request.id.size());
        type_length = static_cast<std::uint32_t>(request.type.size());
    } else if (request.command == RuntimeControlCommand::TaskStatus ||
               request.command == RuntimeControlCommand::CancelTask) {
        if (!valid_type(request.type) || !valid_id_suffix(request.id) ||
            !request.payload.empty()) {
            error = "Invalid task control request fields";
            return false;
        }
        id_length = static_cast<std::uint32_t>(request.id.size());
        type_length = static_cast<std::uint32_t>(request.type.size());
    } else if (request.command != RuntimeControlCommand::Status &&
               request.command != RuntimeControlCommand::ApsdsGoals &&
               request.command != RuntimeControlCommand::Restart &&
               request.command != RuntimeControlCommand::Stop &&
               request.command != RuntimeControlCommand::QuarantinedTasks) {
        error = "Unknown runtime control command";
        return false;
    } else if (!request.id.empty() || !request.type.empty() || !request.payload.empty()) {
        error = "Non-enqueue command must not contain task fields";
        return false;
    }

    const std::uint64_t total = static_cast<std::uint64_t>(id_length) +
                                static_cast<std::uint64_t>(type_length) +
                                static_cast<std::uint64_t>(payload_length);
    if (total > kMaxRequestBytes) {
        error = "Runtime control request exceeds size limit";
        return false;
    }

    header.clear();
    header.reserve(kRequestHeaderSize);
    append_u32(header, kMagic);
    append_u16(header, kVersion);
    append_u16(header, static_cast<std::uint16_t>(request.command));
    header.push_back(priority);
    header.push_back(0);
    append_u16(header, 0);
    append_u32(header, id_length);
    append_u32(header, type_length);
    append_u32(header, payload_length);
    return header.size() == kRequestHeaderSize;
}

std::string status_message(const RuntimeSupervisor::Status& status) {
    return "state=" + state_name(status.state) +
           "\nhealthy=" + (status.healthy ? std::string("true") : std::string("false")) +
           "\nactive_workers=" + std::to_string(status.active_workers) +
           "\nworker_failures=" + std::to_string(status.worker_failures) +
           "\nrestart_attempts=" + std::to_string(status.restart_attempts) +
           "\nlast_error=" + status.last_error;
}

std::string apsds_goals_message(const std::vector<apsds::Goal>& goals) {
    std::string result = "goals=" + std::to_string(goals.size());
    for (const auto& goal : goals) {
        const auto& proposal = goal.proposal;
        const char* status = "unknown";
        switch (goal.status) {
            case apsds::GoalStatus::Active: status = "active"; break;
            case apsds::GoalStatus::Blocked: status = "blocked"; break;
            case apsds::GoalStatus::Completed: status = "completed"; break;
            case apsds::GoalStatus::Rejected: status = "rejected"; break;
        }
        result += "\ngoal=" + proposal.id + "|" + proposal.title + "|" + proposal.domain + "|" + status;
        for (const auto& step : proposal.steps) {
            result += "\nstep=" + proposal.id + "|" + step.id + "|" +
                      (step.requires_approval ? "approval" : "no-approval") + "|" +
                      (step.approved ? "approved" : "pending") + "|" +
                      (step.completed ? "completed" : "pending");
        }
    }
    return result;
}
std::string quarantined_tasks_message(const std::vector<ScheduledTask>& tasks) {
    constexpr std::size_t kMaxListedTasks = 16;
    const auto listed = std::min(tasks.size(), kMaxListedTasks);
    std::string result = "quarantined=" + std::to_string(tasks.size());
    for (std::size_t index = 0; index < listed; ++index) {
        const auto& task = tasks[index];
        // Task identifiers reject control characters. Keep payloads out of this
        // response so an operator query cannot disclose opaque task input or secrets.
        result += "\ntask_id=" + task.id +
                  "\nattempts=" + std::to_string(task.attempts) +
                  "\npriority=" + priority_name(task.priority);
    }
    if (tasks.size() > listed) {
        result += "\ntruncated=" + std::to_string(tasks.size() - listed);
    }
    return result;
}


#endif

} // namespace


#if defined(_WIN32)
namespace {
constexpr std::uint32_t kMagic = 0x414d4149U;
constexpr std::uint16_t kVersion = 1;
constexpr std::size_t kRequestHeaderSize = 24;
constexpr std::size_t kResponseHeaderSize = 12;
constexpr std::uint32_t kMaxRequestBytes = 1024U * 1024U;
constexpr std::uint32_t kMaxResponseBytes = 8192U;
constexpr DWORD kPipeTimeoutMs = 5000;

enum class ResponseCode : std::uint16_t { Ok = 0, Rejected = 1, Error = 2 };

bool valid_type(const std::string& type) {
    if (type.empty() || type.size() > 128) return false;
    for (const unsigned char c : type) {
        const bool lower = c >= 'a' && c <= 'z';
        const bool digit = c >= '0' && c <= '9';
        if (!lower && !digit && c != '.' && c != '_' && c != '-') return false;
    }
    const auto c = static_cast<unsigned char>(type.front());
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}
bool valid_id_suffix(const std::string& id) {
    return !id.empty() && id.size() <= 127 &&
        std::none_of(id.begin(), id.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f || c == '|'; });
}
void append_u16(std::vector<std::uint8_t>& o, std::uint16_t v) {
    o.push_back(static_cast<std::uint8_t>(v >> 8U)); o.push_back(static_cast<std::uint8_t>(v));
}
void append_u32(std::vector<std::uint8_t>& o, std::uint32_t v) {
    o.push_back(static_cast<std::uint8_t>(v >> 24U)); o.push_back(static_cast<std::uint8_t>(v >> 16U));
    o.push_back(static_cast<std::uint8_t>(v >> 8U)); o.push_back(static_cast<std::uint8_t>(v));
}
std::uint16_t read_u16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8U) | p[1]);
}
std::uint32_t read_u32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24U) | (static_cast<std::uint32_t>(p[1]) << 16U) |
        (static_cast<std::uint32_t>(p[2]) << 8U) | p[3];
}
std::string task_state_name(TaskState s) {
    switch (s) {
        case TaskState::Pending: return "Pending"; case TaskState::Running: return "Running";
        case TaskState::Paused: return "Paused"; case TaskState::Completed: return "Completed";
        case TaskState::Cancelled: return "Cancelled"; case TaskState::Failed: return "Failed";
        case TaskState::CancelRequested: return "CancelRequested";
        case TaskState::Quarantined: return "Quarantined";
    } return "Unknown";
}
std::string priority_name(TaskPriority p) {
    switch (p) {
        case TaskPriority::Low: return "Low"; case TaskPriority::Normal: return "Normal";
        case TaskPriority::High: return "High"; case TaskPriority::Critical: return "Critical";
    } return "Unknown";
}
std::string state_name(RuntimeSupervisor::State s) {
    switch (s) {
        case RuntimeSupervisor::State::Stopped: return "Stopped";
        case RuntimeSupervisor::State::Starting: return "Starting";
        case RuntimeSupervisor::State::Running: return "Running";
        case RuntimeSupervisor::State::Restarting: return "Restarting";
        case RuntimeSupervisor::State::Stopping: return "Stopping";
        case RuntimeSupervisor::State::Degraded: return "Degraded";
    } return "Unknown";
}
std::string status_message(const RuntimeSupervisor::Status& s) {
    return "state=" + state_name(s.state) + "\nhealthy=" + (s.healthy ? "true" : "false") +
        "\nactive_workers=" + std::to_string(s.active_workers) +
        "\nworker_failures=" + std::to_string(s.worker_failures) +
        "\nrestart_attempts=" + std::to_string(s.restart_attempts) + "\nlast_error=" + s.last_error;
}

std::string apsds_goals_message(const std::vector<apsds::Goal>& goals) {
    std::string result = "goals=" + std::to_string(goals.size());
    for (const auto& goal : goals) {
        const auto& proposal = goal.proposal;
        const char* status = "unknown";
        switch (goal.status) {
            case apsds::GoalStatus::Active: status = "active"; break;
            case apsds::GoalStatus::Blocked: status = "blocked"; break;
            case apsds::GoalStatus::Completed: status = "completed"; break;
            case apsds::GoalStatus::Rejected: status = "rejected"; break;
        }
        result += "\ngoal=" + proposal.id + "|" + proposal.title + "|" + proposal.domain + "|" + status;
        for (const auto& step : proposal.steps) {
            result += "\nstep=" + proposal.id + "|" + step.id + "|" +
                      (step.requires_approval ? "approval" : "no-approval") + "|" +
                      (step.approved ? "approved" : "pending") + "|" +
                      (step.completed ? "completed" : "pending");
        }
    }
    return result;
}
std::string quarantined_tasks_message(const std::vector<ScheduledTask>& tasks) {
    constexpr std::size_t kMaxListedTasks = 16;
    const auto listed = std::min(tasks.size(), kMaxListedTasks);
    std::string result = "quarantined=" + std::to_string(tasks.size());
    for (std::size_t index = 0; index < listed; ++index) {
        const auto& task = tasks[index];
        // Task identifiers reject control characters. Keep payloads out of this
        // response so an operator query cannot disclose opaque task input or secrets.
        result += "\ntask_id=" + task.id +
                  "\nattempts=" + std::to_string(task.attempts) +
                  "\npriority=" + priority_name(task.priority);
    }
    if (tasks.size() > listed) {
        result += "\ntruncated=" + std::to_string(tasks.size() - listed);
    }
    return result;
}

bool encode_request(const RuntimeControlRequest& r, std::vector<std::uint8_t>& h, std::string& error) {
    std::uint32_t il=0, tl=0, pl=0; std::uint8_t priority=0;
    if (r.command == RuntimeControlCommand::Enqueue) {
        if (!valid_type(r.type) || !valid_id_suffix(r.id) || r.payload.size() > kMaxRequestBytes ||
            static_cast<unsigned int>(r.priority) > static_cast<unsigned int>(TaskPriority::Critical)) {
            error="Invalid enqueue request fields"; return false;
        }
        il=static_cast<std::uint32_t>(r.id.size()); tl=static_cast<std::uint32_t>(r.type.size());
        pl=static_cast<std::uint32_t>(r.payload.size()); priority=static_cast<std::uint8_t>(r.priority);
    } else if (r.command == RuntimeControlCommand::ApsdsSubmitGoal) {
        if (!valid_type(r.type) || !valid_id_suffix(r.id) || r.payload.empty() || r.payload.size()>8192U) {
            error="Invalid APSDS submit fields"; return false;
        }
        il=static_cast<std::uint32_t>(r.id.size()); tl=static_cast<std::uint32_t>(r.type.size());
        pl=static_cast<std::uint32_t>(r.payload.size());
    } else if (r.command == RuntimeControlCommand::ApsdsAuthorizeStep) {
        if (!valid_id_suffix(r.id) || !valid_id_suffix(r.type) || !r.payload.empty()) {
            error="Invalid APSDS authorization fields"; return false;
        }
        il=static_cast<std::uint32_t>(r.id.size()); tl=static_cast<std::uint32_t>(r.type.size());
    } else if (r.command == RuntimeControlCommand::TaskStatus || r.command == RuntimeControlCommand::CancelTask) {
        if (!valid_type(r.type) || !valid_id_suffix(r.id) || !r.payload.empty()) {
            error="Invalid task control request fields"; return false;
        }
        il=static_cast<std::uint32_t>(r.id.size()); tl=static_cast<std::uint32_t>(r.type.size());
    } else if (r.command != RuntimeControlCommand::Status && r.command != RuntimeControlCommand::ApsdsGoals && r.command != RuntimeControlCommand::Restart &&
               r.command != RuntimeControlCommand::Stop &&
               r.command != RuntimeControlCommand::QuarantinedTasks) {
        error="Unknown runtime control command"; return false;
    } else if (!r.id.empty() || !r.type.empty() || !r.payload.empty()) {
        error="Non-enqueue command must not contain task fields"; return false;
    }
    if (static_cast<std::uint64_t>(il)+tl+pl > kMaxRequestBytes) {
        error="Runtime control request exceeds size limit"; return false;
    }
    h.clear(); h.reserve(kRequestHeaderSize); append_u32(h,kMagic); append_u16(h,kVersion);
    append_u16(h,static_cast<std::uint16_t>(r.command)); h.push_back(priority); h.push_back(0);
    append_u16(h,0); append_u32(h,il); append_u32(h,tl); append_u32(h,pl);
    return h.size()==kRequestHeaderSize;
}
std::wstring pipe_name_for(const std::filesystem::path& path) {
    std::error_code path_error;
    const auto normalized = std::filesystem::absolute(path, path_error).lexically_normal();
    const auto utf8 = (path_error ? path : normalized).generic_u8string();
    std::uint64_t hash = 1469598103934665603ULL;
    for (const auto c : utf8) { hash ^= static_cast<unsigned char>(c); hash *= 1099511628211ULL; }
    wchar_t suffix[17]{};
    (void)swprintf_s(suffix, 17, L"%016llx", static_cast<unsigned long long>(hash));
    return std::wstring(L"\\\\.\\pipe\\automindai-devagent-") + suffix;
}
bool current_user_pipe_security(SECURITY_ATTRIBUTES& attributes, PSECURITY_DESCRIPTOR& descriptor) {
    HANDLE token=nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD needed=0;
    (void)GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    if (needed == 0) {
        CloseHandle(token);
        return false;
    }

    std::vector<std::uint8_t> buffer(needed);
    const bool got = GetTokenInformation(
        token, TokenUser, buffer.data(), needed, &needed) != FALSE;
    CloseHandle(token);
    if (!got || buffer.size() < sizeof(TOKEN_USER)) {
        return false;
    }

    const auto* user = reinterpret_cast<const TOKEN_USER*>(buffer.data());
    if (user->User.Sid == nullptr || !IsValidSid(user->User.Sid)) {
        return false;
    }

    LPWSTR sid_text = nullptr;
    if (!ConvertSidToStringSidW(user->User.Sid, &sid_text)) {
        return false;
    }

    const std::wstring sddl = std::wstring(L"D:P(A;;GA;;;") + sid_text + L")";
    LocalFree(sid_text);
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
        return false;
    }

    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    return true;
}
bool pipe_read_exact(HANDLE pipe, void* dst, std::size_t size, std::stop_token stop) {
    auto* out = static_cast<std::uint8_t*>(dst);
    std::size_t offset = 0;
    const ULONGLONG deadline = GetTickCount64() + kPipeTimeoutMs;
    while (offset < size && !stop.stop_requested()) {
        const auto now = GetTickCount64();
        if (now >= deadline) return false;
        const auto remaining = deadline - now;
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) return false;

        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(size - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD transferred = 0;
        const BOOL immediate = ReadFile(
            pipe, out + offset, chunk, nullptr, &operation);
        bool completed = false;
        if (immediate) {
            // With FILE_FLAG_OVERLAPPED, always obtain the transfer count from
            // GetOverlappedResult, including operations completed synchronously.
            completed = GetOverlappedResult(
                pipe, &operation, &transferred, FALSE) != FALSE;
        } else {
            const DWORD read_error = GetLastError();
            if (read_error != ERROR_IO_PENDING) {
                CloseHandle(operation.hEvent);
                return false;
            }
            const DWORD wait_ms = static_cast<DWORD>(
                std::min<ULONGLONG>(remaining, 25));
            const DWORD wait_result = WaitForSingleObject(operation.hEvent, wait_ms);
            if (wait_result == WAIT_OBJECT_0) {
                completed = GetOverlappedResult(
                    pipe, &operation, &transferred, FALSE) != FALSE;
            } else {
                (void)CancelIoEx(pipe, &operation);
                (void)WaitForSingleObject(operation.hEvent, INFINITE);
                completed = GetOverlappedResult(
                    pipe, &operation, &transferred, FALSE) != FALSE;
                CloseHandle(operation.hEvent);
                if (completed && transferred > 0) {
                    offset += transferred;
                    continue;
                }
                if (wait_result != WAIT_TIMEOUT || stop.stop_requested() ||
                    GetTickCount64() >= deadline) return false;
                continue;
            }
        }
        CloseHandle(operation.hEvent);
        if (!completed || transferred == 0) return false;
        offset += transferred;
    }
    return offset == size && !stop.stop_requested();
}

bool pipe_write_exact(HANDLE pipe, const void* src, std::size_t size,
                      const std::stop_token stop = {}) {
    const auto* input = static_cast<const std::uint8_t*>(src);
    std::size_t offset = 0;
    const ULONGLONG deadline = GetTickCount64() + kPipeTimeoutMs;
    while (offset < size && !stop.stop_requested()) {
        const auto now = GetTickCount64();
        if (now >= deadline) return false;
        const auto remaining = deadline - now;
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) return false;

        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(size - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD transferred = 0;
        const BOOL immediate = WriteFile(
            pipe, input + offset, chunk, nullptr, &operation);
        bool completed = false;
        if (immediate) {
            // As above, do not rely on lpNumberOfBytesWritten for overlapped I/O.
            completed = GetOverlappedResult(
                pipe, &operation, &transferred, FALSE) != FALSE;
        } else {
            const DWORD write_error = GetLastError();
            if (write_error != ERROR_IO_PENDING) {
                CloseHandle(operation.hEvent);
                return false;
            }
            const DWORD wait_ms = static_cast<DWORD>(
                std::min<ULONGLONG>(remaining, 25));
            const DWORD wait_result = WaitForSingleObject(operation.hEvent, wait_ms);
            if (wait_result == WAIT_OBJECT_0) {
                completed = GetOverlappedResult(
                    pipe, &operation, &transferred, FALSE) != FALSE;
            } else {
                (void)CancelIoEx(pipe, &operation);
                (void)WaitForSingleObject(operation.hEvent, INFINITE);
                completed = GetOverlappedResult(
                    pipe, &operation, &transferred, FALSE) != FALSE;
                CloseHandle(operation.hEvent);
                if (completed && transferred > 0) {
                    offset += transferred;
                    continue;
                }
                if (wait_result != WAIT_TIMEOUT || stop.stop_requested() ||
                    GetTickCount64() >= deadline) return false;
                continue;
            }
        }
        CloseHandle(operation.hEvent);
        if (!completed || transferred == 0) return false;
        offset += transferred;
    }
    return offset == size && !stop.stop_requested();
}
void handle_pipe_client(RuntimeHost& host, HANDLE pipe, std::stop_token stop) {
    std::array<std::uint8_t,kRequestHeaderSize> h{};
    if(!pipe_read_exact(pipe,h.data(),h.size(),stop) || read_u32(h.data())!=kMagic ||
       read_u16(h.data()+4)!=kVersion || h[9]!=0 || h[10]!=0 || h[11]!=0) return;
    const auto command=static_cast<RuntimeControlCommand>(read_u16(h.data()+6));
    const auto priority=h[8]; const auto il=read_u32(h.data()+12), tl=read_u32(h.data()+16), pl=read_u32(h.data()+20);
    if(static_cast<std::uint64_t>(il)+tl+pl>kMaxRequestBytes) return;
    std::string id(il,'\0'),type(tl,'\0'),payload(pl,'\0');
    if(!pipe_read_exact(pipe,id.data(),id.size(),stop) || !pipe_read_exact(pipe,type.data(),type.size(),stop) ||
       !pipe_read_exact(pipe,payload.data(),payload.size(),stop)) return;
    RuntimeControlResponse response; bool stop_after=false,restart_after=false;
    bool submit_outcome_indeterminate = false;
    if(command==RuntimeControlCommand::Status && il+tl+pl==0 && priority==0) {
        response.success=true; response.message=status_message(host.status());
    } else if(command==RuntimeControlCommand::QuarantinedTasks &&
              il+tl+pl==0 && priority==0) {
        response.success=true;
        response.message=quarantined_tasks_message(host.quarantined_tasks());
    } else if(command==RuntimeControlCommand::ApsdsSubmitGoal && valid_type(type) &&
              valid_id_suffix(id) && priority==0) {
        apsds::Proposal proposal; std::string submit_error;
        const bool parsed = parse_apsds_proposal(id,type,payload,proposal,submit_error);
        if (parsed) {
            const auto before_submit = host.goals();
            const bool already_exists = std::any_of(
                before_submit.begin(), before_submit.end(),
                [&](const apsds::Goal& goal) { return goal.proposal.id == id; });
            if (already_exists) {
                submit_error = "Duplicate goal id";
            } else {
                response.success = host.submit_goal(std::move(proposal),submit_error);
                if (!response.success) {
                    // RuntimeHost may fail after a durable planning-journal write.
                    // The boolean API cannot prove that Submit had no side effect.
                    submit_outcome_indeterminate = true;
                }
            }
        }
        response.message=response.success?"APSDS goal submitted":submit_error;
    } else if(command==RuntimeControlCommand::ApsdsGoals && il+tl+pl==0 && priority==0) {
        response.success=true; response.message=apsds_goals_message(host.goals());
    } else if(command==RuntimeControlCommand::ApsdsAuthorizeStep && pl==0 && priority==0 &&
              valid_id_suffix(id) && valid_id_suffix(type)) {
        std::string authorization_error;
        response.success=host.authorize_goal_step(id,type,authorization_error);
        response.message=response.success?"APSDS step authorized":authorization_error;
    } else if(command==RuntimeControlCommand::Enqueue) {
        if(!valid_type(type)||!valid_id_suffix(id)||priority>static_cast<std::uint8_t>(TaskPriority::Critical))
            response.message="Invalid task type, id or priority";
        else { ScheduledTask task; task.id=type+"/"+id; task.payload=std::move(payload);
            task.priority=static_cast<TaskPriority>(priority); response.success=host.enqueue(std::move(task));
            response.message=response.success?"queued":"Host is not running or scheduler rejected the task"; }
    } else if(command==RuntimeControlCommand::TaskStatus && pl==0 && priority==0 && valid_type(type)&&valid_id_suffix(id)) {
        const auto task=host.find(type+"/"+id);
        if(task) { response.success=true; response.message="task_id="+task->id+"\nstate="+task_state_name(task->state)+
            "\npriority="+priority_name(task->priority)+"\nattempts="+std::to_string(task->attempts)+
            "\nnot_before_unix_ms="+std::to_string(task->not_before_unix_ms); }
        else response.message="task not found";
    } else if(command==RuntimeControlCommand::CancelTask && pl==0 && priority==0 && valid_type(type)&&valid_id_suffix(id)) {
        const auto task_id=type+"/"+id; const auto task=host.find(task_id);
        if(!task) response.message="task not found";
        else if(host.cancel_task(task_id)) { response.success=true; response.message="cancellation accepted; query task status for final state"; }
        else response.message="task is terminal or cancellation could not be persisted";
    } else if(command==RuntimeControlCommand::Restart && il+tl+pl==0 && priority==0) {
        response.success=true; response.message="restart requested"; restart_after=true;
    } else if(command==RuntimeControlCommand::Stop && il+tl+pl==0 && priority==0) {
        response.success=true; response.message="stop requested"; stop_after=true;
    } else response.message="Invalid runtime control command or fields";
    ResponseCode response_code = response.success ? ResponseCode::Ok :
        (submit_outcome_indeterminate ? ResponseCode::Error : ResponseCode::Rejected);
    if (response.message.size() > kMaxResponseBytes) {
        response.success = false;
        response_code = ResponseCode::Error;
        response.message = "Runtime control response exceeds size limit; request a smaller result";
    }
    std::vector<std::uint8_t> rh; rh.reserve(kResponseHeaderSize);
    append_u32(rh,kMagic); append_u16(rh,kVersion);
    append_u16(rh,static_cast<std::uint16_t>(response_code));
    const auto message_size=static_cast<std::uint32_t>(response.message.size());
    append_u32(rh,message_size);
    if(!pipe_write_exact(pipe,rh.data(),rh.size(),stop) ||
       (message_size>0 && !pipe_write_exact(pipe,response.message.data(),message_size,stop))) return;
    if(restart_after) host.request_restart(); else if(stop_after) host.request_stop();
}
} // namespace
#endif

RuntimeControlServer::RuntimeControlServer(
    RuntimeHost& host, std::filesystem::path socket_path,
    std::vector<std::uint32_t> allowed_client_uids)
    : host_(host), socket_path_(std::move(socket_path)),
      allowed_client_uids_(std::move(allowed_client_uids)) {
    std::sort(allowed_client_uids_.begin(), allowed_client_uids_.end());
    allowed_client_uids_.erase(
        std::unique(allowed_client_uids_.begin(), allowed_client_uids_.end()),
        allowed_client_uids_.end());
}

RuntimeControlServer::~RuntimeControlServer() {
    stop();
}

bool RuntimeControlServer::start(std::string& error) {
    error.clear();
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    std::lock_guard lock(mutex_);
    if (running_ || worker_.joinable()) {
        error = "Runtime control server is already started";
        return false;
    }
    if (socket_path_.empty()) {
        error = "Runtime control socket path must not be empty";
        return false;
    }

    std::error_code filesystem_error;
    auto absolute_path = std::filesystem::absolute(socket_path_, filesystem_error);
    if (filesystem_error) {
        error = "Cannot resolve control socket path: " + filesystem_error.message();
        return false;
    }
    auto parent = absolute_path.parent_path();
    if (parent.empty()) {
        parent = std::filesystem::current_path(filesystem_error);
        if (filesystem_error) {
            error = "Cannot resolve control socket directory: " + filesystem_error.message();
            return false;
        }
    }
    std::filesystem::create_directories(parent, filesystem_error);
    if (filesystem_error) {
        error = "Cannot create control socket directory: " + filesystem_error.message();
        return false;
    }
    parent = std::filesystem::weakly_canonical(parent, filesystem_error);
    if (filesystem_error) {
        error = "Cannot canonicalize control socket directory: " + filesystem_error.message();
        return false;
    }
    absolute_path = parent / absolute_path.filename();
    if (absolute_path.string().size() >= sizeof(sockaddr_un::sun_path)) {
        error = "Control socket path exceeds the platform limit";
        return false;
    }
    if (!socket_parent_is_private(parent, ::geteuid(), error)) {
        return false;
    }

    auto lock_path = absolute_path;
    lock_path += ".lock";
    int lock_flags = O_CREAT | O_RDWR | O_NONBLOCK;
#if defined(O_NOFOLLOW)
    lock_flags |= O_NOFOLLOW;
#endif
    ScopedFd lock_file(::open(lock_path.c_str(), lock_flags, S_IRUSR | S_IWUSR));
    if (lock_file.get() < 0 || !set_cloexec(lock_file.get())) {
        error = std::string("Cannot open secure control lock file: ") + std::strerror(errno);
        return false;
    }
    struct stat lock_status {};
    if (::fstat(lock_file.get(), &lock_status) != 0 ||
        !S_ISREG(lock_status.st_mode) || lock_status.st_uid != ::geteuid() ||
        lock_status.st_nlink != 1) {
        error = "Control lock file must be a regular file owned by the current user";
        return false;
    }
    if (::fchmod(lock_file.get(), S_IRUSR | S_IWUSR) != 0) {
        error = std::string("Cannot secure control lock file: ") + std::strerror(errno);
        return false;
    }
    if (::flock(lock_file.get(), LOCK_EX | LOCK_NB) != 0) {
        error = (errno == EWOULDBLOCK || errno == EAGAIN)
            ? "A runtime control server is already active at this path"
            : std::string("Cannot acquire control socket lock: ") + std::strerror(errno);
        return false;
    }

    struct stat existing {};
    if (::lstat(absolute_path.c_str(), &existing) == 0) {
        if (!S_ISSOCK(existing.st_mode) || existing.st_uid != ::geteuid()) {
            error = "Refusing to replace a non-owned or non-socket control path";
            return false;
        }
        if (::unlink(absolute_path.c_str()) != 0) {
            error = std::string("Cannot remove stale control socket: ") + std::strerror(errno);
            return false;
        }
    } else if (errno != ENOENT) {
        error = std::string("Cannot inspect control socket path: ") + std::strerror(errno);
        return false;
    }

    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        error = std::string("Cannot create control socket: ") + std::strerror(errno);
        return false;
    }
    if (!set_cloexec(fd) || !set_nonblocking(fd)) {
        error = std::string("Cannot secure control socket descriptor: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }

    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    const auto path_string = absolute_path.string();
    std::memcpy(address.sun_path, path_string.c_str(), path_string.size() + 1);
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        error = std::string("Cannot bind control socket: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }
    const mode_t socket_mode = allowed_client_uids_.empty()
        ? static_cast<mode_t>(S_IRUSR | S_IWUSR)
        : static_cast<mode_t>(S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP);
    if (::chmod(absolute_path.c_str(), socket_mode) != 0) {
        error = std::string("Cannot secure control socket permissions: ") + std::strerror(errno);
        ::close(fd);
        (void)::unlink(absolute_path.c_str());
        return false;
    }
    if (::listen(fd, 16) != 0) {
        error = std::string("Cannot listen on control socket: ") + std::strerror(errno);
        ::close(fd);
        (void)::unlink(absolute_path.c_str());
        return false;
    }

    socket_path_ = absolute_path;
    listener_fd_ = fd;
    running_ = true;
    try {
        worker_ = std::jthread([this, fd](const std::stop_token token) {
            run(token, fd);
        });
    } catch (const std::exception& exception) {
        running_ = false;
        listener_fd_ = -1;
        ::close(fd);
        (void)::unlink(socket_path_.c_str());
        error = std::string("Cannot start control server thread: ") + exception.what();
        return false;
    }
    lock_fd_ = lock_file.release();
    return true;
#elif defined(_WIN32)
    std::lock_guard lock(mutex_);
    if (running_ || worker_.joinable()) { error="Runtime control server is already started"; return false; }
    if (socket_path_.empty()) { error="Runtime control pipe path must not be empty"; return false; }
    running_=true;
    try { worker_=std::jthread([this](std::stop_token token) { run(token,-1); }); }
    catch (const std::exception& e) { running_=false; error=std::string("Cannot start control pipe thread: ")+e.what(); return false; }
    return true;
#else
    (void)error; error="Local runtime control transport is not supported on this platform"; return false;
#endif
}

void RuntimeControlServer::stop() noexcept {
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    std::string socket_path;
    int listener = -1;
    int lock_file = -1;
    {
        std::lock_guard lock(mutex_);
        if (!running_ && !worker_.joinable()) {
            return;
        }
        worker_.request_stop();
        listener = listener_fd_;
        lock_file = lock_fd_;
        try {
            socket_path = socket_path_.string();
        } catch (...) {
        }
    }

    const int active_client = active_client_fd_.load(std::memory_order_acquire);
    if (active_client >= 0) {
        (void)::shutdown(active_client, SHUT_RDWR);
    }
    if (worker_.joinable()) {
        try {
            worker_.join();
        } catch (...) {
        }
    }
    if (listener >= 0) {
        (void)::close(listener);
    }
    if (!socket_path.empty()) {
        (void)::unlink(socket_path.c_str());
    }
    if (lock_file >= 0) {
        (void)::close(lock_file);
    }

    std::lock_guard lock(mutex_);
    listener_fd_ = -1;
    lock_fd_ = -1;
    active_client_fd_.store(-1, std::memory_order_release);
    running_ = false;
#elif defined(_WIN32)
    {
        std::lock_guard lock(mutex_);
        if (!running_ && !worker_.joinable()) return;
        worker_.request_stop();
    }
    if (worker_.joinable()) {
        // The Windows worker uses overlapped pipe I/O and observes the stop
        // token while waiting. Each pending operation is cancelled by the
        // worker with CancelIoEx before its event and pipe handle are closed.
        try { worker_.join(); } catch (...) {}
    }
    std::lock_guard lock(mutex_);
    running_=false;
#endif
}

bool RuntimeControlServer::running() const noexcept {
    std::lock_guard lock(mutex_);
    return running_;
}

void RuntimeControlServer::run(const std::stop_token stop_token, const int listener_fd) {
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    while (!stop_token.stop_requested()) {
        pollfd descriptor{listener_fd, POLLIN, 0};
        const int result = ::poll(&descriptor, 1, 100);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result < 0) {
            break;
        }
        if (result == 0) {
            continue;
        }
        if ((descriptor.revents & POLLIN) == 0) {
            if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                break;
            }
            continue;
        }

        const int client = ::accept(listener_fd, nullptr, nullptr);
        if (client < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            break;
        }
        if (!set_cloexec(client) || !set_no_sigpipe(client) || !peer_is_allowed_user(client, allowed_client_uids_)) {
            ::close(client);
            continue;
        }

        active_client_fd_.store(client, std::memory_order_release);
        try {
            handle_client(client, stop_token);
        } catch (...) {
            // A malformed local request must not terminate the control server.
        }
        active_client_fd_.store(-1, std::memory_order_release);
        ::close(client);
    }
    {
        std::lock_guard lock(mutex_);
        running_ = false;
    }
#elif defined(_WIN32)
    (void)listener_fd;
    const auto name=pipe_name_for(socket_path_);
    while(!stop_token.stop_requested()) {
        SECURITY_ATTRIBUTES attributes{}; PSECURITY_DESCRIPTOR descriptor=nullptr;
        if(!current_user_pipe_security(attributes,descriptor)) break;
        const DWORD flags=PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE |
                      FILE_FLAG_OVERLAPPED;
        HANDLE pipe=CreateNamedPipeW(name.c_str(),flags,
            PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,
            1,8192,kMaxRequestBytes+ kRequestHeaderSize,0,&attributes);
        LocalFree(descriptor);
        if(pipe==INVALID_HANDLE_VALUE) break;
        OVERLAPPED connect_operation{};
        connect_operation.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(connect_operation.hEvent==nullptr) {
            CloseHandle(pipe);
            break;
        }
        BOOL connected = ConnectNamedPipe(pipe, &connect_operation);
        if (!connected) {
            const DWORD connect_error = GetLastError();
            if (connect_error == ERROR_PIPE_CONNECTED) {
                // The client connected between CreateNamedPipe and ConnectNamedPipe.
                connected = TRUE;
            } else if (connect_error == ERROR_IO_PENDING) {
                bool connect_finished = false;
                while (!stop_token.stop_requested()) {
                    const DWORD wait_result =
                        WaitForSingleObject(connect_operation.hEvent, 100);
                    if (wait_result == WAIT_OBJECT_0) {
                        DWORD ignored = 0;
                        connected = GetOverlappedResult(
                            pipe, &connect_operation, &ignored, FALSE);
                        connect_finished = true;
                        break;
                    }
                    if (wait_result != WAIT_TIMEOUT) {
                        break;
                    }
                }

                if (!connect_finished) {
                    // A non-timeout wait failure may leave the operation pending too.
                    (void)CancelIoEx(pipe, &connect_operation);
                    (void)WaitForSingleObject(connect_operation.hEvent, INFINITE);
                    DWORD ignored = 0;
                    (void)GetOverlappedResult(
                        pipe, &connect_operation, &ignored, FALSE);
                    connected = FALSE;
                }
            } else {
                connected = FALSE;
            }
        }
        CloseHandle(connect_operation.hEvent);
        if(connected && !stop_token.stop_requested()) {
            try { handle_pipe_client(host_,pipe,stop_token); } catch(...) {}
            // A completed overlapped WriteFile only means the response bytes
            // reached the pipe buffer. DisconnectNamedPipe can discard bytes
            // that the client has not consumed yet. RuntimeControlClient closes
            // its handle after reading the complete response, so wait for that
            // close (bounded by kPipeTimeoutMs and the server stop token) before
            // disconnecting this one-request pipe instance.
            std::uint8_t client_close_probe = 0;
            (void)pipe_read_exact(pipe, &client_close_probe, 1, stop_token);
            (void)DisconnectNamedPipe(pipe);
        }
        CloseHandle(pipe);
        if(stop_token.stop_requested()) break;
    }
    std::lock_guard lock(mutex_); running_=false;
#else
    (void)stop_token; (void)listener_fd;
#endif
}

void RuntimeControlServer::handle_client(
    const int client_fd,
    const std::stop_token stop_token) {
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    std::array<std::uint8_t, kRequestHeaderSize> header{};
    const auto deadline = std::chrono::steady_clock::now() + kIoTimeout;
    if (!read_exact(client_fd, header.data(), header.size(), stop_token, deadline)) {
        return;
    }
    if (read_u32(header.data()) != kMagic ||
        read_u16(header.data() + 4) != kVersion ||
        header[9] != 0 || header[10] != 0 || header[11] != 0) {
        return;
    }

    const auto command_value = read_u16(header.data() + 6);
    const auto priority_value = header[8];
    const auto id_length = read_u32(header.data() + 12);
    const auto type_length = read_u32(header.data() + 16);
    const auto payload_length = read_u32(header.data() + 20);
    const std::uint64_t total = static_cast<std::uint64_t>(id_length) +
                                static_cast<std::uint64_t>(type_length) +
                                static_cast<std::uint64_t>(payload_length);
    if (total > kMaxRequestBytes) {
        return;
    }

    std::string id(id_length, '\0');
    std::string type(type_length, '\0');
    std::string payload(payload_length, '\0');
    if (!read_exact(client_fd, id.data(), id.size(), stop_token, deadline) ||
        !read_exact(client_fd, type.data(), type.size(), stop_token, deadline) ||
        !read_exact(client_fd, payload.data(), payload.size(), stop_token, deadline)) {
        return;
    }

    RuntimeControlResponse response;
    const auto command = static_cast<RuntimeControlCommand>(command_value);
    bool stop_after_response = false;
    bool restart_after_response = false;
    bool submit_outcome_indeterminate = false;

    if (command == RuntimeControlCommand::Status &&
        total == 0 && priority_value == 0) {
        response.success = true;
        response.message = status_message(host_.status());
    } else if (command == RuntimeControlCommand::QuarantinedTasks &&
               total == 0 && priority_value == 0) {
        response.success = true;
        response.message = quarantined_tasks_message(host_.quarantined_tasks());
    } else if (command == RuntimeControlCommand::ApsdsSubmitGoal &&
               valid_type(type) && valid_id_suffix(id) && priority_value == 0) {
        apsds::Proposal proposal;
        std::string submit_error;
        const bool parsed = parse_apsds_proposal(id, type, payload, proposal, submit_error);
        if (parsed) {
            const auto before_submit = host_.goals();
            const bool already_exists = std::any_of(
                before_submit.begin(), before_submit.end(),
                [&](const apsds::Goal& goal) { return goal.proposal.id == id; });
            if (already_exists) {
                submit_error = "Duplicate goal id";
            } else {
                response.success = host_.submit_goal(std::move(proposal), submit_error);
                if (!response.success) {
                    // Once the parsed proposal reaches RuntimeHost, a failure may
                    // occur after a durable journal write (scheduler enqueue or
                    // filesystem durability failure). The boolean API cannot
                    // distinguish those cases from a clean rejection, so clients
                    // must reconcile through Goals rather than retrying Submit.
                    submit_outcome_indeterminate = true;
                }
            }
        }
        response.message = response.success ? "APSDS goal submitted" : submit_error;
    } else if (command == RuntimeControlCommand::ApsdsGoals &&
               total == 0 && priority_value == 0) {
        response.success = true;
        response.message = apsds_goals_message(host_.goals());
    } else if (command == RuntimeControlCommand::ApsdsAuthorizeStep &&
               payload_length == 0 && priority_value == 0 &&
               valid_id_suffix(id) && valid_id_suffix(type)) {
        std::string authorization_error;
        response.success = host_.authorize_goal_step(id, type, authorization_error);
        response.message = response.success ? "APSDS step authorized" : authorization_error;
    } else if (command == RuntimeControlCommand::Enqueue) {
        if (!valid_type(type) || !valid_id_suffix(id) ||
            priority_value > static_cast<std::uint8_t>(TaskPriority::Critical)) {
            response.message = "Invalid task type, id or priority";
        } else {
            ScheduledTask task;
            task.id = type + "/" + id;
            task.payload = std::move(payload);
            task.priority = static_cast<TaskPriority>(priority_value);
            response.success = host_.enqueue(std::move(task));
            response.message = response.success ? "queued" :
                "Host is not running or scheduler rejected the task";
        }
    } else if (command == RuntimeControlCommand::TaskStatus &&
               payload_length == 0 && priority_value == 0 &&
               valid_type(type) && valid_id_suffix(id)) {
        const auto task = host_.find(type + "/" + id);
        if (task) {
            response.success = true;
            response.message = "task_id=" + task->id +
                "\nstate=" + task_state_name(task->state) +
                "\npriority=" + priority_name(task->priority) +
                "\nattempts=" + std::to_string(task->attempts) +
                "\nnot_before_unix_ms=" + std::to_string(task->not_before_unix_ms);
        } else {
            response.message = "task not found";
        }
    } else if (command == RuntimeControlCommand::CancelTask &&
               payload_length == 0 && priority_value == 0 &&
               valid_type(type) && valid_id_suffix(id)) {
        const auto task_id = type + "/" + id;
        const auto task = host_.find(task_id);
        if (!task) {
            response.message = "task not found";
        } else if (host_.cancel_task(task_id)) {
            response.success = true;
            response.message = "cancellation accepted; query task status for final state";
        } else {
            response.message = "task is terminal or cancellation could not be persisted";
        }
    } else if (command == RuntimeControlCommand::Restart &&
               total == 0 && priority_value == 0) {
        response.success = true;
        response.message = "restart requested";
        restart_after_response = true;
    } else if (command == RuntimeControlCommand::Stop &&
               total == 0 && priority_value == 0) {
        response.success = true;
        response.message = "stop requested";
        stop_after_response = true;
    } else {
        response.message = "Invalid runtime control command or fields";
    }

    ResponseCode code = response.success ? ResponseCode::Ok :
        (submit_outcome_indeterminate ? ResponseCode::Error : ResponseCode::Rejected);
    if (response.message.size() > kMaxResponseBytes) {
        response.success = false;
        code = ResponseCode::Error;
        response.message = "Runtime control response exceeds size limit; request a smaller result";
    }
    std::vector<std::uint8_t> response_header;
    response_header.reserve(kResponseHeaderSize);
    append_u32(response_header, kMagic);
    append_u16(response_header, kVersion);
    append_u16(response_header, static_cast<std::uint16_t>(code));
    const auto message_size = static_cast<std::uint32_t>(response.message.size());
    append_u32(response_header, message_size);

    const auto response_deadline = std::chrono::steady_clock::now() + kIoTimeout;
    if (!write_exact(client_fd, response_header.data(), response_header.size(),
                     stop_token, response_deadline)) {
        return;
    }
    if (message_size > 0 &&
        !write_exact(client_fd, response.message.data(), message_size,
                     stop_token, response_deadline)) {
        return;
    }
    if (restart_after_response) {
        host_.request_restart();
    } else if (stop_after_response) {
        host_.request_stop();
    }
#else
    (void)client_fd;
    (void)stop_token;
#endif
}

std::optional<RuntimeControlResponse> RuntimeControlClient::request(
    const std::filesystem::path& socket_path,
    const RuntimeControlRequest& request,
    std::string& error) {
    error.clear();
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    std::vector<std::uint8_t> header;
    if (!encode_request(request, header, error)) {
        return std::nullopt;
    }
    std::error_code path_error;
    auto path = std::filesystem::absolute(socket_path, path_error);
    if (path_error) {
        error = "Cannot resolve control socket path: " + path_error.message();
        return std::nullopt;
    }
    auto canonical_parent = std::filesystem::weakly_canonical(path.parent_path(), path_error);
    if (path_error) {
        error = "Cannot canonicalize control socket directory: " + path_error.message();
        return std::nullopt;
    }
    path = canonical_parent / path.filename();
    if (path.string().size() >= sizeof(sockaddr_un::sun_path)) {
        error = "Control socket path exceeds the platform limit";
        return std::nullopt;
    }
    struct stat socket_status {};
    if (::lstat(path.c_str(), &socket_status) != 0 || !S_ISSOCK(socket_status.st_mode)) {
        error = "Control socket is missing or is not a Unix socket";
        return std::nullopt;
    }
    struct stat parent_status {};
    if (::stat(path.parent_path().c_str(), &parent_status) != 0 ||
        !socket_parent_is_private(path.parent_path(), socket_status.st_uid, error)) {
        if (error.empty()) error = "Cannot validate control socket parent directory";
        return std::nullopt;
    }
    const auto permissions = static_cast<mode_t>(socket_status.st_mode & 0777);
    const bool owner_access = (permissions & (S_IRUSR | S_IWUSR)) == (S_IRUSR | S_IWUSR);
    const bool group_access = (permissions & (S_IRGRP | S_IWGRP)) == (S_IRGRP | S_IWGRP);
    const bool unsafe_access = (permissions & (S_IXUSR | S_IXGRP | S_IRWXO)) != 0;
    if (socket_status.st_uid != parent_status.st_uid || !owner_access ||
        unsafe_access || ((permissions & (S_IRGRP | S_IWGRP)) != 0 && !group_access)) {
        error = "Control socket ownership or permissions are unsafe";
        return std::nullopt;
    }

    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        error = std::string("Cannot create control client socket: ") + std::strerror(errno);
        return std::nullopt;
    }
    if (!set_cloexec(fd) || !set_no_sigpipe(fd)) {
        error = std::string("Cannot secure control client socket: ") + std::strerror(errno);
        ::close(fd);
        return std::nullopt;
    }

    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    const auto path_string = path.string();
    std::memcpy(address.sun_path, path_string.c_str(), path_string.size() + 1);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        error = std::string("Cannot connect to runtime control socket: ") + std::strerror(errno);
        ::close(fd);
        return std::nullopt;
    }
    if (!peer_is_uid(fd, socket_status.st_uid)) {
        error = "Runtime control server peer does not match the socket owner";
        ::close(fd);
        return std::nullopt;
    }

    const auto deadline = std::chrono::steady_clock::now() + kIoTimeout;
    if (!write_exact(fd, header.data(), header.size(), {}, deadline)) {
        error = "Failed writing runtime control request header";
        ::close(fd);
        return std::nullopt;
    }
    if (!request.id.empty() &&
        !write_exact(fd, request.id.data(), request.id.size(), {}, deadline)) {
        error = "Failed writing runtime control task id";
        ::close(fd);
        return std::nullopt;
    }
    if (!request.type.empty() &&
        !write_exact(fd, request.type.data(), request.type.size(), {}, deadline)) {
        error = "Failed writing runtime control task type";
        ::close(fd);
        return std::nullopt;
    }
    if (!request.payload.empty() &&
        !write_exact(fd, request.payload.data(), request.payload.size(), {}, deadline)) {
        error = "Failed writing runtime control task payload";
        ::close(fd);
        return std::nullopt;
    }

    std::array<std::uint8_t, kResponseHeaderSize> response_header{};
    if (!read_exact(fd, response_header.data(), response_header.size(), {}, deadline)) {
        error = "Failed reading runtime control response header";
        ::close(fd);
        return std::nullopt;
    }
    if (read_u32(response_header.data()) != kMagic ||
        read_u16(response_header.data() + 4) != kVersion) {
        error = "Invalid runtime control response header";
        ::close(fd);
        return std::nullopt;
    }
    const auto response_code = read_u16(response_header.data() + 6);
    const auto message_size = read_u32(response_header.data() + 8);
    if (response_code > static_cast<std::uint16_t>(ResponseCode::Error) ||
        message_size > kMaxResponseBytes) {
        error = "Invalid runtime control response fields";
        ::close(fd);
        return std::nullopt;
    }
    RuntimeControlResponse response;
    response.success = response_code == static_cast<std::uint16_t>(ResponseCode::Ok);
    response.message.resize(message_size);
    if (message_size > 0 &&
        !read_exact(fd, response.message.data(), response.message.size(), {}, deadline)) {
        error = "Failed reading runtime control response message";
        ::close(fd);
        return std::nullopt;
    }
    ::close(fd);
    return response;
#elif defined(_WIN32)
    std::vector<std::uint8_t> header;
    if(!encode_request(request,header,error)) return std::nullopt;
    const auto name=pipe_name_for(socket_path);
    const ULONGLONG deadline=GetTickCount64()+kPipeTimeoutMs;
    while(!WaitNamedPipeW(name.c_str(),100)) {
        if(GetTickCount64()>=deadline) { error="Timed out waiting for runtime control named pipe"; return std::nullopt; }
        if(GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_SEM_TIMEOUT) {
            error="Cannot wait for runtime control named pipe"; return std::nullopt;
        }
        Sleep(25);
    }
    HANDLE pipe=CreateFileW(name.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,
                            OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
    if(pipe==INVALID_HANDLE_VALUE) { error="Cannot connect to runtime control named pipe"; return std::nullopt; }
    auto fail=[&](const char* message)->std::optional<RuntimeControlResponse> { error=message; CloseHandle(pipe); return std::nullopt; };
    if(!pipe_write_exact(pipe,header.data(),header.size())) return fail("Failed writing runtime control request header");
    if(!request.id.empty()&&!pipe_write_exact(pipe,request.id.data(),request.id.size())) return fail("Failed writing runtime control task id");
    if(!request.type.empty()&&!pipe_write_exact(pipe,request.type.data(),request.type.size())) return fail("Failed writing runtime control task type");
    if(!request.payload.empty()&&!pipe_write_exact(pipe,request.payload.data(),request.payload.size())) return fail("Failed writing runtime control task payload");
    std::array<std::uint8_t,kResponseHeaderSize> rh{};
    if(!pipe_read_exact(pipe,rh.data(),rh.size(),{})) return fail("Failed reading runtime control response header");
    if(read_u32(rh.data())!=kMagic||read_u16(rh.data()+4)!=kVersion) return fail("Invalid runtime control response header");
    const auto code=read_u16(rh.data()+6); const auto size=read_u32(rh.data()+8);
    if(code>static_cast<std::uint16_t>(ResponseCode::Error)||size>kMaxResponseBytes) return fail("Invalid runtime control response fields");
    RuntimeControlResponse response; response.success=code==static_cast<std::uint16_t>(ResponseCode::Ok);
    response.message.resize(size);
    if(size>0&&!pipe_read_exact(pipe,response.message.data(),size,{})) return fail("Failed reading runtime control response message");
    CloseHandle(pipe); return response;
#else
    (void)socket_path; (void)request; error="Local runtime control transport is not supported on this platform"; return std::nullopt;
#endif
}

} // namespace automindai
