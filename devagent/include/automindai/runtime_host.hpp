#pragma once

#include "automindai/audit_log.hpp"
#include "automindai/developer_agent.hpp"
#include "automindai/resource_aware_scheduler.hpp"
#include "automindai/resource_monitor.hpp"
#include "automindai/runtime_supervisor.hpp"
#include "automindai/runtime_worker_pool.hpp"
#include "automindai/system_resource_sampler.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace automindai {

struct RuntimeHostConfig {
    std::filesystem::path data_directory{"data"};
    SystemResourceSamplerConfig telemetry{};
    ResourceMonitorConfig resource_monitor{};
    ResourcePolicyConfig resource_policy{};
    RuntimeWorkerPool::Config worker_pool{};
    RuntimeService::Config service{};
    RuntimeSupervisor::Config supervisor{};
    apsds::Policy apsds_policy{};
};

// Owns the long-lived telemetry, monitor and audit services, and supplies a
// fresh scheduler/dispatcher/worker graph to RuntimeSupervisor on every start.
class RuntimeHost final {
public:
    using TaskExecutor = RuntimeService::CooperativeTaskExecutor;

    RuntimeHost(RuntimeHostConfig config, TaskExecutor executor);
    RuntimeHost(const RuntimeHost&) = delete;
    RuntimeHost& operator=(const RuntimeHost&) = delete;
    RuntimeHost(RuntimeHost&&) = delete;
    RuntimeHost& operator=(RuntimeHost&&) = delete;
    // The owner must join the thread executing run() before destroying the host.
    ~RuntimeHost();

    [[nodiscard]] bool run(std::stop_token stop_token = {});
    void request_restart() noexcept;
    void request_stop() noexcept;

    [[nodiscard]] bool enqueue(ScheduledTask task);
    [[nodiscard]] std::optional<ScheduledTask> find(const std::string& id) const;
    [[nodiscard]] std::vector<ScheduledTask> quarantined_tasks() const;
    [[nodiscard]] bool cancel_task(const std::string& id);

    // APSDS steps are accepted only when a trusted handler and independent
    // verifier have been registered before the runtime starts.
    [[nodiscard]] bool register_apsds_step_handler(
        std::string domain, std::string step_id,
        DeveloperAgent::StepHandler handler, DeveloperAgent::StepVerifier verifier);
    [[nodiscard]] bool submit_goal(apsds::Proposal proposal, std::string& error);
    [[nodiscard]] bool authorize_goal_step(
        const std::string& goal_id, const std::string& step_id, std::string& error);
    [[nodiscard]] DeveloperAgent::ExecutionResult execute_goal_step(
        bool interactive_active, const DeveloperAgent::CancellationProbe& cancelled,
        const DeveloperAgent::PauseCheckpoint& pause_checkpoint, std::string& error);
    [[nodiscard]] std::vector<apsds::Goal> goals() const;
    [[nodiscard]] bool healthy() const noexcept;
    [[nodiscard]] bool watchdog_healthy() const noexcept;
    [[nodiscard]] RuntimeSupervisor::Status status() const;
    [[nodiscard]] const std::filesystem::path& data_directory() const noexcept;

private:
    [[nodiscard]] static RuntimeHostConfig prepare_config(RuntimeHostConfig config);
    [[nodiscard]] RuntimeInstance create_instance();

    RuntimeHostConfig config_;
    SystemResourceSampler telemetry_;
    ResourceMonitor monitor_;
    AuditLog audit_log_;
    std::unique_ptr<DeveloperAgent> developer_agent_;
    TaskExecutor executor_;
    std::unique_ptr<RuntimeSupervisor> supervisor_;
};

} // namespace automindai
