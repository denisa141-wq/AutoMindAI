#pragma once

#include "automindai/apsds.hpp"
#include "automindai/resource_monitor.hpp"
#include "automindai/runtime_service.hpp"

#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace automindai {

// APSDS execution facade. Only explicitly registered domain/step handlers may
// run. Every handler must pass a separate verifier before durable completion.
// This object is single-owner/thread-confined; callers serialize its API.
class DeveloperAgent final {
public:
    struct Config {
        std::filesystem::path data_directory;
        apsds::Policy planning_policy;
    };

    struct StepContext {
        apsds::Goal goal;
        apsds::Step step;
        ScheduledTask task;
    };

    using CancellationProbe = RuntimeService::CancellationProbe;
    using PauseCheckpoint = RuntimeService::PauseCheckpoint;
    using StepHandler = std::function<bool(const StepContext&, const CancellationProbe&,
                                           const PauseCheckpoint&, std::string&, std::string&)>;
    using StepVerifier = std::function<bool(const StepContext&, const std::string&,
                                            const CancellationProbe&, const PauseCheckpoint&,
                                            std::string&)>;

    enum class ExecutionResult { NoTask, Completed, Retried, Failed, Rejected };

    struct Capabilities {
        bool durable_planning{true};
        bool typed_task_dispatch{true};
        bool read_only_workspace_audit{true};
        bool independent_audit_qa{true};
        bool isolated_process_execution{false};
        bool source_patching{false};
        bool build_and_test_execution{false};
    };

    DeveloperAgent(Config config, ResourceTelemetryProvider& telemetry,
                   ResourceMonitor& monitor);

    [[nodiscard]] bool register_step_handler(std::string domain, std::string step_id,
                                             StepHandler handler, StepVerifier verifier);
    [[nodiscard]] bool restore(std::string& error);
    [[nodiscard]] bool submit(apsds::Proposal proposal, std::string& error);
    [[nodiscard]] ExecutionResult execute_next(bool interactive_active,
                                               const CancellationProbe& cancelled,
                                               const PauseCheckpoint& pause_checkpoint,
                                               std::string& error);
    [[nodiscard]] bool authorize(const std::string& goal_id,
                                 const std::string& step_id,
                                 std::string& error);
    [[nodiscard]] std::vector<apsds::Goal> goals() const;
    [[nodiscard]] static Capabilities capabilities() noexcept;

private:
    struct RegisteredHandler { StepHandler execute; StepVerifier verify; };
    [[nodiscard]] static std::string handler_key(const std::string& domain,
                                                const std::string& step_id);
    [[nodiscard]] bool has_handler(const std::string& domain,
                                   const std::string& step_id) const;

    mutable std::mutex mutex_;
    apsds::ApsdsRuntime planning_;
    std::unordered_map<std::string, RegisteredHandler> handlers_;
    bool ready_{false};
};

} // namespace automindai
