#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace automind::learning::apsds {

enum class DevAgentIpcStatus : std::uint8_t {
    Success, Rejected, TransportError, Indeterminate, Unsupported
};

struct DevAgentIpcResult {
    DevAgentIpcStatus status{DevAgentIpcStatus::TransportError};
    std::string message;
    [[nodiscard]] bool success() const noexcept {
        return status == DevAgentIpcStatus::Success;
    }
};

struct DevAgentRemoteStep {
    std::string id;
    bool requires_approval{false};
    bool approved{false};
    bool completed{false};
};

struct DevAgentRemoteGoal {
    std::string id;
    std::string title;
    std::string domain;
    std::string status;
    std::vector<DevAgentRemoteStep> steps;
};

// Strict Runtime Control v1 client: peer UID must match socket owner; group access is limited to 0660 sockets in a group held by this process. Submit is never retried.
class DevAgentApsdsClient final {
public:
    explicit DevAgentApsdsClient(std::filesystem::path socket_path);

    [[nodiscard]] DevAgentIpcResult status() const;
    [[nodiscard]] DevAgentIpcResult goals() const;
    [[nodiscard]] DevAgentIpcResult submit_engineering_goal(
        const std::string& id, const std::string& title, unsigned priority,
        const std::string& evidence_source, const std::string& evidence,
        const std::string& step_id, const std::string& step_description) const;
    [[nodiscard]] DevAgentIpcResult authorize_step(
        const std::string& goal_id, const std::string& step_id) const;

    [[nodiscard]] static bool parse_goals(
        const std::string& message, std::vector<DevAgentRemoteGoal>& output,
        std::string& error);

private:
    [[nodiscard]] DevAgentIpcResult request(
        std::uint16_t command, const std::string& id = {},
        const std::string& type = {}, const std::string& payload = {}) const;

    std::filesystem::path socket_path_;
};

} // namespace automind::learning::apsds
