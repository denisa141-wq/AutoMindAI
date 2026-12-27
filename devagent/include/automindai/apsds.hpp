#pragma once
#include "automindai/resource_aware_scheduler.hpp"
#include "automindai/scheduler.hpp"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace automindai::apsds {
enum class Risk { InternalReversible, External, Irreversible, SafetyCritical };
enum class GoalStatus { Active, Blocked, Completed, Rejected };
struct Evidence { std::string source; std::string observation; };
struct Step { std::string id; std::string description; bool requires_approval{false}; bool approved{false}; bool completed{false}; };
struct Proposal {
    std::string id, title, domain;
    int priority{0};
    unsigned resource_units{1};
    Risk risk{Risk::InternalReversible};
    std::vector<Evidence> evidence;
    std::vector<Step> steps;
};
struct Goal { Proposal proposal; GoalStatus status{GoalStatus::Active}; };
struct Policy { std::vector<std::string> allowed_domains; unsigned max_resource_units_per_goal{10}; std::size_t max_active_goals{3}; };
class PlanningEngine final {
public:
    PlanningEngine(Policy policy, std::filesystem::path journal);
    bool restore(std::string& error);
    bool submit(Proposal proposal, std::string& error);
    bool authorize(const std::string& goal_id, const std::string& step_id, std::string& error);
    bool block(const std::string& goal_id, std::string& error);
    bool mark_completed(const std::string& goal_id, const std::string& step_id, std::string& error);
    [[nodiscard]] std::vector<Goal> goals() const;
private:
    bool persist(const Goal& goal, std::string& error) const;
    [[nodiscard]] bool domain_allowed(const std::string& domain) const;
    Policy policy_;
    std::filesystem::path journal_;
    std::vector<Goal> goals_;
};
class ApsdsRuntime final {
public:
    ApsdsRuntime(std::filesystem::path data_directory, ResourceTelemetryProvider& telemetry,
                 ResourceMonitor& monitor, Policy policy = {});
    // Shares the host scheduler and dispatcher; APSDS tasks then enter the same
    // durable queue and resource-admission path as every other runtime task.
    ApsdsRuntime(std::filesystem::path data_directory, Scheduler& scheduler,
                 ResourceAwareScheduler& dispatcher, Policy policy = {});
    bool restore(std::string& error);
    // Read under the same caller-side serialization used for the runtime API.
    [[nodiscard]] bool is_restored() const noexcept { return restored_; }
    bool submit(Proposal proposal, std::string& error);
    [[nodiscard]] std::optional<ScheduledTask> dispatch(bool interactive_active);
    // The host must call this only after the agent handler AND independent QA succeed.
    bool complete(const std::string& task_id, std::string& error);
    // Finalize a dispatched task after a typed handler/independent QA decision.
    // Retry is durable and bounded by the caller's attempt policy.
    bool retry(const std::string& task_id, std::chrono::milliseconds delay,
               std::string& error);
    bool fail(const std::string& task_id, std::string& error);
    bool block_goal(const std::string& goal_id, std::string& error);
    bool authorize(const std::string& goal_id, const std::string& step_id, std::string& error);
    [[nodiscard]] const PlanningEngine& planning() const noexcept { return planning_; }
private:
    static std::string task_id(const std::string& goal, const std::string& step);
    static std::string payload(const std::string& goal, const std::string& step);
    bool enqueue_next(const Goal& goal, std::string& error);
    std::unique_ptr<Scheduler> owned_scheduler_;
    Scheduler& scheduler_;
    std::unique_ptr<ResourceAwareScheduler> owned_dispatcher_;
    ResourceAwareScheduler& dispatcher_;
    PlanningEngine planning_;
    bool load_scheduler_on_restore_{true};
    // A planning completion may be durable while scheduler finalization fails.
    // In that case restore must reconcile the in-memory Running row without
    // reloading it (which is intentionally forbidden while handlers are active).
    bool scheduler_reconciliation_pending_{false};
    bool restored_{false};
};
} // namespace automindai::apsds