#include "learning/apsds_job_bridge.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <algorithm>
#include <string>
#include <utility>

#include "test_temp_directory.hpp"
using namespace automind::learning;

namespace automind::learning {
struct BackgroundJobServiceTestAccess {
    static BackgroundWorkDecision apply_runtime_context(
        BackgroundJobService& service, const BackgroundWorkContext& context) noexcept {
        return service.apply_runtime_context(context);
    }
};
} // namespace automind::learning
using namespace automind::learning::apsds;
using namespace automind::runtime;
using namespace std::chrono_literals;

namespace {
Proposal make_proposal(std::string id, Risk risk = Risk::InternalReversible) {
    Proposal value;
    value.id = std::move(id);
    value.title = "Reconcile a local knowledge index";
    value.domain = "internal-maintenance";
    value.priority = 50;
    value.resource_units = 1U;
    value.risk = risk;
    value.evidence.push_back({"contract-test", "Index consistency check is reproducible"});
    value.steps.push_back({"inspect", "Inspect index metadata"});
    value.steps.push_back({"rebuild", "Rebuild the local index"});
    return value;
}
}

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-apsds-job-bridge-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);

    // Windows does not permit deleting files while the store/planner objects
    // still hold their file handles. Keep all file-owning objects in this scope.
    {
    BackgroundJobStore store(root / "jobs.state");
    std::string error;
    assert(store.load(&error));

    ResourceTaskScheduler scheduler;
    AiTaskPolicy resource_policy;
    resource_policy.max_parallel_tasks = 1U;
    resource_policy.allow_background_heavy_tasks = true;
    resource_policy.memory_budget_known = true;
    resource_policy.available_task_memory_mb = 1024U;
    scheduler.update_policy(resource_policy);

    BackgroundJobService service(store, scheduler);
    Policy policy{{"internal-maintenance", "engineering"}, 4U, 8U};
    PlanningEngine planner(policy, root / "goals.state");
    assert(planner.restore(error));
    assert(planner.submit(make_proposal("index-goal"), error));

    unsigned int executions = 0U;
    unsigned int qa_attempts = 0U;
    JobBridge bridge(planner, store, service, 128U,
        [&](const Goal& goal, const Step& step,
            LearningJobExecution& execution, std::stop_token token) {
            assert(!token.stop_requested());
            assert(goal.proposal.id == "index-goal" || goal.proposal.id == "qa-fail");
            ++executions;
            assert(execution.checkpoint(50U, "step=" + step.id));
            return BackgroundJobOutcome::completed();
        },
        [&](const Goal& goal, const Step& step, const LearningJob&,
            std::stop_token token, std::string& verification_error) {
            assert(!token.stop_requested());
            assert(goal.proposal.id == "index-goal" ||
                   goal.proposal.id == "external-goal" ||
                   goal.proposal.id == "qa-fail");
            if (goal.proposal.id == "qa-fail") {
                ++qa_attempts;
                if (qa_attempts == 1U) {
                    verification_error = "Independent QA rejected APSDS step";
                    return false;
                }
            }
            return !step.id.empty();
        }, LearningJobKind::KnowledgeIndex);
    assert(bridge.register_handler(&error));
    const auto first_queued = bridge.enqueue_ready_steps(&error);
    assert(first_queued && *first_queued == 1U);
    const auto duplicate_queued = bridge.enqueue_ready_steps(&error);
    assert(duplicate_queued && *duplicate_queued == 0U);

    BackgroundWorkContext runtime_context;
    runtime_context.runtime_context_validated = true;
    runtime_context.enabled = true;
    runtime_context.heavy_tasks_allowed = true;
    assert(BackgroundJobServiceTestAccess::apply_runtime_context(service, runtime_context).may_run);
    assert(service.run_one(100ms, &error));
    auto goals = planner.goals();
    assert(goals.size() == 1U);
    assert(goals.front().proposal.steps.front().completed);
    assert(!goals.front().proposal.steps.back().completed);
    assert(executions == 1U);

    // The bridge automatically queued the next step after durable planner commit.
    assert(service.run_one(100ms, &error));
    goals = planner.goals();
    assert(goals.front().status == GoalStatus::Completed);
    assert(executions == 2U);
    assert(scheduler.active_tasks() == 0U);
    assert(scheduler.reserved_memory_mb() == 0U);

    // Protected goals never become runnable jobs, even if a caller asks to enqueue.
    assert(planner.submit(make_proposal("external-goal", Risk::External), error));
    const auto protected_queued = bridge.enqueue_ready_steps(&error);
    assert(protected_queued && *protected_queued == 0U);

    // Every non-reversible risk class remains blocked, not just External.
    assert(planner.submit(make_proposal("irreversible-goal", Risk::Irreversible), error));
    assert(planner.submit(make_proposal("safety-critical-goal", Risk::SafetyCritical), error));
    const auto all_protected_queued = bridge.enqueue_ready_steps(&error);
    assert(all_protected_queued && *all_protected_queued == 0U);

    // Independent QA must succeed before the planner journal records completion.
    assert(planner.submit(make_proposal("qa-fail"), error));
    const auto qa_queued = bridge.enqueue_ready_steps(&error);
    assert(qa_queued && *qa_queued == 1U);
    assert(service.run_one(100ms, &error));
    const auto qa_job = store.all().back();
    assert(qa_job.state == LearningJobState::Failed);
    assert(qa_job.last_error == "Independent QA rejected APSDS step");
    goals = planner.goals();
    const auto qa_goal = std::find_if(goals.begin(), goals.end(), [](const Goal& goal) {
        return goal.proposal.id == "qa-fail";
    });
    assert(qa_goal != goals.end());
    assert(!qa_goal->proposal.steps.front().completed);

    // A failed verification can be retried through the durable Failed -> Queued transition.
    const auto retry_queued = bridge.enqueue_ready_steps(&error);
    assert(retry_queued && *retry_queued == 1U);
    assert(service.run_one(100ms, &error));
    goals = planner.goals();
    const auto retried_goal = std::find_if(goals.begin(), goals.end(), [](const Goal& goal) {
        return goal.proposal.id == "qa-fail";
    });
    assert(retried_goal != goals.end());
    assert(retried_goal->proposal.steps.front().completed);
    assert(!retried_goal->proposal.steps.back().completed);
    assert(qa_attempts == 2U);

    for (const auto& job : store.all()) {
        assert(job.kind == LearningJobKind::KnowledgeIndex);
        assert(job.workspace_relative.rfind("apsds/", 0U) == 0U);
        assert(job.workspace_relative.size() <= 512U);
    }

    // Remote delegation is allow-listed and remains separate from local jobs.
    auto not_allowlisted = make_proposal("remote-two-step");
    not_allowlisted.domain = "engineering";
    assert(planner.submit(std::move(not_allowlisted), error));
    const DevAgentApsdsClient unavailable_client(root / "missing-devagent.sock");
    const auto rejected_delegation =
        bridge.delegate_workspace_audit("remote-two-step", unavailable_client);
    assert(rejected_delegation.status == DevAgentIpcStatus::Rejected);
    const auto rejected_authorization =
        bridge.authorize_remote_workspace_audit(
            "remote-two-step", "inspect", unavailable_client);
    assert(rejected_authorization.status == DevAgentIpcStatus::Rejected);

    auto allowlisted = make_proposal("remote-workspace-audit");
    allowlisted.domain = "engineering";
    allowlisted.steps = {{"workspace-audit", "Run bounded read-only workspace audit"}};
    assert(planner.submit(std::move(allowlisted), error));
    const auto unavailable_submit =
        bridge.delegate_workspace_audit("remote-workspace-audit", unavailable_client);
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    // Unix-domain IPC is supported on these platforms; the missing socket is
    // therefore a transport failure rather than an unsupported operation.
    constexpr auto unavailable_transport_status = DevAgentIpcStatus::TransportError;
#else
    // The client explicitly reports Unsupported where its Unix-domain IPC
    // transport is not implemented (for example, Windows).
    constexpr auto unavailable_transport_status = DevAgentIpcStatus::Unsupported;
#endif
    assert(unavailable_submit.status == unavailable_transport_status);
    const auto unavailable_authorization =
        bridge.authorize_remote_workspace_audit(
            "remote-workspace-audit", "workspace-audit", unavailable_client);
    assert(unavailable_authorization.status == unavailable_transport_status);

    service.stop();
    }
    std::filesystem::remove_all(root, ec);
    assert(!ec);
    return 0;
}
