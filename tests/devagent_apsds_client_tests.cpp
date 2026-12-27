#include "learning/devagent_apsds_client.hpp"

#include <cassert>
#include <chrono>
#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <cstdlib>

#if defined(__linux__)
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <thread>
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#endif

using automind::learning::apsds::DevAgentApsdsClient;
using automind::learning::apsds::DevAgentIpcStatus;
using automind::learning::apsds::DevAgentRemoteGoal;

#if defined(__linux__)
namespace {
void put16(std::uint8_t* p, std::uint16_t value) {
    p[0] = static_cast<std::uint8_t>(value >> 8U);
    p[1] = static_cast<std::uint8_t>(value);
}
void put32(std::uint8_t* p, std::uint32_t value) {
    p[0] = static_cast<std::uint8_t>(value >> 24U);
    p[1] = static_cast<std::uint8_t>(value >> 16U);
    p[2] = static_cast<std::uint8_t>(value >> 8U);
    p[3] = static_cast<std::uint8_t>(value);
}
std::uint16_t get16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(p[0]) << 8U) | p[1]);
}
std::uint32_t get32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24U) |
        (static_cast<std::uint32_t>(p[1]) << 16U) |
        (static_cast<std::uint32_t>(p[2]) << 8U) | p[3];
}
bool read_exact(int fd, void* output, std::size_t size) {
    auto* bytes = static_cast<std::uint8_t*>(output);
    std::size_t offset = 0;
    while (offset < size) {
        const auto count = ::recv(fd, bytes + offset, size - offset, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}
bool write_exact(int fd, const void* input, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(input);
    std::size_t offset = 0;
    while (offset < size) {
        const auto count = ::send(fd, bytes + offset, size - offset, MSG_NOSIGNAL);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}
void verify_request_roundtrip(std::uint16_t expected_command,
                              const std::string& response_body,
                              const std::string& expected_id = {},
                              const std::string& expected_type = {},
                              const std::string& expected_payload = {},
                              mode_t socket_mode = 0600) {
    char directory_template[] = "/tmp/automindai-ipc-contract-XXXXXX";
    char* directory = ::mkdtemp(directory_template);
    assert(directory != nullptr);
    const int directory_mode_result = ::chmod(directory, 0700);
    assert(directory_mode_result == 0);
    const auto socket_path = std::filesystem::path(directory) / "control.sock";
    const int server_fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    assert(server_fd >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto native_path = socket_path.string();
    assert(native_path.size() < sizeof(address.sun_path));
    std::memcpy(address.sun_path, native_path.c_str(), native_path.size() + 1U);
    const int bind_result = ::bind(server_fd,
        reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    assert(bind_result == 0);
    const int socket_mode_result = ::chmod(native_path.c_str(), socket_mode);
    assert(socket_mode_result == 0);
    const int listen_result = ::listen(server_fd, 1);
    assert(listen_result == 0);

    std::thread server([&]() {
        pollfd listener{server_fd, POLLIN, 0};
        const int ready = ::poll(&listener, 1, 7000);
        if (ready <= 0 || (listener.revents & POLLIN) == 0) return;
        const int peer = ::accept(server_fd, nullptr, nullptr);
        if (peer < 0) return;
        std::array<std::uint8_t, 24> request{};
        const bool request_received = read_exact(peer, request.data(), request.size());
        assert(request_received);
        assert(get32(request.data()) == 0x414d4149U);
        assert(get16(request.data() + 4U) == 1U);
        assert(get16(request.data() + 6U) == expected_command);
        const auto id_size = get32(request.data() + 12U);
        const auto type_size = get32(request.data() + 16U);
        const auto payload_size = get32(request.data() + 20U);
        assert(get32(request.data() + 8U) == 0U);
        assert(id_size == expected_id.size());
        assert(type_size == expected_type.size());
        assert(payload_size == expected_payload.size());
        std::string received_id(id_size, static_cast<char>(0));
        std::string received_type(type_size, static_cast<char>(0));
        std::string received_payload(payload_size, static_cast<char>(0));
        const bool id_read = read_exact(peer, received_id.data(), received_id.size());
        const bool type_read = read_exact(peer, received_type.data(), received_type.size());
        const bool payload_read = read_exact(
            peer, received_payload.data(), received_payload.size());
        assert(id_read);
        assert(type_read);
        assert(payload_read);
        assert(received_id == expected_id);
        assert(received_type == expected_type);
        assert(received_payload == expected_payload);

        std::array<std::uint8_t, 12> response{};
        put32(response.data(), 0x414d4149U);
        put16(response.data() + 4U, 1U);
        put16(response.data() + 6U, 0U);
        put32(response.data() + 8U,
              static_cast<std::uint32_t>(response_body.size()));
        const bool header_written = write_exact(peer, response.data(), response.size());
        const bool body_written = write_exact(peer, response_body.data(), response_body.size());
        assert(header_written);
        assert(body_written);
        ::close(peer);
    });

    const DevAgentApsdsClient client(socket_path);
    automind::learning::apsds::DevAgentIpcResult result;
    if (expected_command == 1U) result = client.status();
    else if (expected_command == 7U) result = client.goals();
    else if (expected_command == 8U)
        result = client.authorize_step(expected_id, expected_type);
    else
        result = client.submit_engineering_goal(
            expected_id, "Audit", 42U, "source", "evidence",
            "workspace-audit", "read only");
    server.join();
    assert(result.status == DevAgentIpcStatus::Success);
    assert(result.message == response_body);
    ::close(server_fd);
    const int unlink_result = ::unlink(native_path.c_str());
    const int rmdir_result = ::rmdir(directory);
    assert(unlink_result == 0);
    assert(rmdir_result == 0);
}
void verify_unsafe_socket_mode_rejected(mode_t socket_mode) {
    char directory_template[] = "/tmp/automindai-ipc-permissions-XXXXXX";
    char* directory = ::mkdtemp(directory_template);
    assert(directory != nullptr);
    assert(::chmod(directory, 0700) == 0);
    const auto socket_path = std::filesystem::path(directory) / "control.sock";
    const int server_fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    assert(server_fd >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto native_path = socket_path.string();
    assert(native_path.size() < sizeof(address.sun_path));
    std::memcpy(address.sun_path, native_path.c_str(), native_path.size() + 1U);
    assert(::bind(server_fd, reinterpret_cast<const sockaddr*>(&address),
                  sizeof(address)) == 0);
    assert(::chmod(native_path.c_str(), socket_mode) == 0);
    assert(::listen(server_fd, 1) == 0);
    const DevAgentApsdsClient client(socket_path);
    assert(client.status().status == DevAgentIpcStatus::TransportError);
    ::close(server_fd);
    assert(::unlink(native_path.c_str()) == 0);
    assert(::rmdir(directory) == 0);
}

void verify_response_failure(std::uint16_t response_code,
                               std::uint32_t declared_size,
                               std::size_t header_bytes,
                               const std::string& response_body,
                               std::size_t body_bytes,
                               DevAgentIpcStatus expected_status,
                               std::uint32_t magic = 0x414d4149U,
                               std::uint16_t version = 1U,
                               unsigned delay_ms = 0U,
                               bool submit_request = false) {
    char directory_template[] = "/tmp/automindai-ipc-negative-XXXXXX";
    char* directory = ::mkdtemp(directory_template);
    assert(directory != nullptr);
    assert(::chmod(directory, 0700) == 0);
    const auto socket_path = std::filesystem::path(directory) / "control.sock";
    const int server_fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    assert(server_fd >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto native_path = socket_path.string();
    assert(native_path.size() < sizeof(address.sun_path));
    std::memcpy(address.sun_path, native_path.c_str(), native_path.size() + 1U);
    assert(::bind(server_fd, reinterpret_cast<const sockaddr*>(&address),
                  sizeof(address)) == 0);
    assert(::chmod(native_path.c_str(), 0600) == 0);
    assert(::listen(server_fd, 1) == 0);

    bool server_ok = false;
    bool request_ok = false;
    std::thread server([&]() {
        pollfd listener{server_fd, POLLIN, 0};
        const int ready = ::poll(&listener, 1, 7000);
        if (ready <= 0 || (listener.revents & POLLIN) == 0) return;
        const int peer = ::accept(server_fd, nullptr, nullptr);
        if (peer < 0) return;
        std::array<std::uint8_t, 24> request{};
        if (!read_exact(peer, request.data(), request.size())) {
            ::close(peer);
            return;
        }
        const auto request_body_size =
            static_cast<std::size_t>(get32(request.data() + 12U)) +
            static_cast<std::size_t>(get32(request.data() + 16U)) +
            static_cast<std::size_t>(get32(request.data() + 20U));
        std::string request_body(request_body_size, '\0');
        if (request_body_size != 0U &&
            !read_exact(peer, request_body.data(), request_body.size())) {
            ::close(peer);
            return;
        }
        request_ok = get32(request.data()) == 0x414d4149U &&
            get16(request.data() + 4U) == 1U &&
            get16(request.data() + 6U) == (submit_request ? 9U : 1U) &&
            (submit_request ? request_body_size != 0U : request_body_size == 0U);
        if (!request_ok) {
            ::close(peer);
            return;
        }
        if (delay_ms != 0U)
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
        std::array<std::uint8_t, 12> response{};
        put32(response.data(), magic);
        put16(response.data() + 4U, version);
        put16(response.data() + 6U, response_code);
        put32(response.data() + 8U, declared_size);
        bool sent = true;
        if (header_bytes != 0U)
            sent = write_exact(peer, response.data(), header_bytes);
        if (sent && body_bytes != 0U)
            sent = write_exact(peer, response_body.data(), body_bytes);
        server_ok = sent;
        ::close(peer);
    });

    const DevAgentApsdsClient client(socket_path);
    const auto result = submit_request
        ? client.submit_engineering_goal(
              "goal-error-case", "Audit", 42U, "test-source", "evidence",
              "workspace-audit", "read only")
        : client.status();
    server.join();
    assert(request_ok);
    assert(result.status == expected_status);
    if (delay_ms == 0U && header_bytes == 12U &&
        declared_size == response_body.size() && body_bytes == response_body.size() &&
        response_code == 1U)
        assert(result.message == response_body);
    if (delay_ms == 0U && header_bytes != 0U) assert(server_ok);
    ::close(server_fd);
    assert(::unlink(native_path.c_str()) == 0);
    assert(::rmdir(directory) == 0);
}
} // namespace
#endif

int main() {
    std::vector<DevAgentRemoteGoal> goals;
    std::string error;

    const std::string valid =
        "goals=1\ngoal=goal-1|Workspace audit|engineering|active"
        "\nstep=goal-1|workspace-audit|approval|pending|pending";
    assert(DevAgentApsdsClient::parse_goals(valid, goals, error));
    assert(goals.size() == 1U);
    assert(goals.front().id == "goal-1");
    assert(goals.front().steps.size() == 1U);
    assert(goals.front().steps.front().requires_approval);
    assert(!goals.front().steps.front().approved);

    assert(DevAgentApsdsClient::parse_goals("goals=0", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=2\ngoal=goal-1|Title|engineering|active"
        "\ngoal=goal-1|Duplicate|engineering|active", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=1\ngoal=goal-1|Title|engineering|active|injected", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=2\ngoal=goal-1|Title|engineering|active", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=1\nstep=missing|step-1|approval|pending|pending", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=1\ngoal=goal-1|Title|engineering|active"
        "\nstep=goal-1|step|with|pipe|approval|pending|pending", goals, error));
    assert(goals.empty());

    assert(!DevAgentApsdsClient::parse_goals(
        "goals=1\ngoal=goal-1|Title\nInjected|engineering|active", goals, error));
    assert(goals.empty());

    const DevAgentApsdsClient relative_path_client("relative-control-socket");
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    assert(relative_path_client.status().status == DevAgentIpcStatus::TransportError);
#else
    assert(relative_path_client.status().status == DevAgentIpcStatus::Unsupported);
#endif

    const DevAgentApsdsClient client("/absolute/path/that/does/not/exist.sock");
    assert(client.submit_engineering_goal(
        "goal-1", "invalid|title", 50U, "test-source", "evidence",
        "workspace-audit", "read-only audit").status == DevAgentIpcStatus::Rejected);
    assert(client.submit_engineering_goal(
        "goal-1", "valid title", 101U, "test-source", "evidence",
        "workspace-audit", "read-only audit").status == DevAgentIpcStatus::Rejected);
    assert(client.authorize_step("goal|injected", "workspace-audit").status ==
           DevAgentIpcStatus::Rejected);

#if defined(__linux__)
    verify_request_roundtrip(1U, "healthy=true");
    // The production systemd service exposes its control socket to the
    // explicitly authorized ubuntu group using mode 0660.
    verify_request_roundtrip(1U, "healthy=true", {}, {}, {}, 0660);
    verify_unsafe_socket_mode_rejected(0640);
    verify_unsafe_socket_mode_rejected(0666);
    verify_request_roundtrip(7U, "goals=0");
    verify_request_roundtrip(8U, "authorized", "goal-1", "workspace-audit");
    verify_request_roundtrip(9U, "accepted", "goal-2", "engineering",
        "v=1\ntitle_hex=4175646974\npriority=42\nresources=1\nrisk=internal"
        "\nevidence_source_hex=736f75726365"
        "\nevidence_observation_hex=65766964656e6365"
        "\nstep_id_hex=776f726b73706163652d6175646974"
        "\nstep_description_hex=72656164206f6e6c79\nrequires_approval=1");

    verify_response_failure(1U, 8U, 12U, "rejected", 8U,
                            DevAgentIpcStatus::Rejected);
    verify_response_failure(2U, 5U, 12U, "error", 5U,
                            DevAgentIpcStatus::TransportError);
    verify_response_failure(2U, 5U, 12U, "error", 5U,
                            DevAgentIpcStatus::Indeterminate,
                            0x414d4149U, 1U, 0U, true);
    verify_response_failure(1U, 8U, 12U, "rejected", 8U,
                            DevAgentIpcStatus::Rejected,
                            0x414d4149U, 1U, 0U, true);
    verify_response_failure(3U, 0U, 12U, "", 0U,
                            DevAgentIpcStatus::TransportError);
    verify_response_failure(0U, 0U, 12U, "", 0U,
                            DevAgentIpcStatus::TransportError, 0xDEADBEEFU);
    verify_response_failure(0U, 0U, 12U, "", 0U,
                            DevAgentIpcStatus::TransportError, 0x414d4149U, 2U);
    verify_response_failure(0U, 0U, 5U, "", 0U,
                            DevAgentIpcStatus::TransportError);
    verify_response_failure(0U, 10U, 12U, "abc", 3U,
                            DevAgentIpcStatus::TransportError);
    verify_response_failure(0U, 8193U, 12U, "", 0U,
                            DevAgentIpcStatus::TransportError);
    verify_response_failure(0U, 0U, 0U, "", 0U,
                            DevAgentIpcStatus::Indeterminate,
                            0x414d4149U, 1U, 5500U, true);
    if (const char* live_socket = std::getenv("AUTOMINDAI_TEST_REAL_SOCKET")) {
        const DevAgentApsdsClient live_client(live_socket);
        const auto live_status = live_client.status();
        assert(live_status.success());
        assert(!live_status.message.empty());
        const auto live_goals = live_client.goals();
        assert(live_goals.success());
        std::vector<DevAgentRemoteGoal> live_parsed_goals;
        std::string live_parse_error;
        assert(DevAgentApsdsClient::parse_goals(
            live_goals.message, live_parsed_goals, live_parse_error));
    }
#endif

    return 0;
}
