#pragma once

#include "automindai/runtime_host.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace automindai {

enum class RuntimeControlCommand : std::uint16_t {
    Status = 1,
    Enqueue = 2,
    Restart = 3,
    Stop = 4,
    TaskStatus = 5,
    CancelTask = 6,
    ApsdsGoals = 7,
    ApsdsAuthorizeStep = 8,
    ApsdsSubmitGoal = 9,
    QuarantinedTasks = 10
};

struct RuntimeControlRequest {
    RuntimeControlCommand command{RuntimeControlCommand::Status};
    std::string id;
    std::string type;
    std::string payload;
    TaskPriority priority{TaskPriority::Normal};
};

struct RuntimeControlResponse {
    bool success{false};
    std::string message;
};

// Local runtime control endpoint. Uses same-user AF_UNIX sockets on POSIX and
// same-user, local-only named pipes on Windows.
class RuntimeControlServer final {
public:
    RuntimeControlServer(RuntimeHost& host, std::filesystem::path socket_path,
                         std::vector<std::uint32_t> allowed_client_uids = {});
    RuntimeControlServer(const RuntimeControlServer&) = delete;
    RuntimeControlServer& operator=(const RuntimeControlServer&) = delete;
    ~RuntimeControlServer();

    [[nodiscard]] bool start(std::string& error);
    void stop() noexcept;
    [[nodiscard]] bool running() const noexcept;

private:
    void run(std::stop_token stop_token, int listener_fd);
    void handle_client(int client_fd, std::stop_token stop_token);

    RuntimeHost& host_;
    std::filesystem::path socket_path_;
    std::vector<std::uint32_t> allowed_client_uids_;
    mutable std::mutex mutex_;
    bool running_{false};
    int listener_fd_{-1};
    int lock_fd_{-1};
    std::atomic_int active_client_fd_{-1};
    std::jthread worker_;
};

class RuntimeControlClient final {
public:
    [[nodiscard]] static std::optional<RuntimeControlResponse> request(
        const std::filesystem::path& socket_path,
        const RuntimeControlRequest& request,
        std::string& error);
};

} // namespace automindai
