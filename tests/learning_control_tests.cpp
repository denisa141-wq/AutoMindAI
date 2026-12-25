#include "learning/learning_control.hpp"

#include <cassert>
#include <string>

using namespace automind::learning;

int main() {
    CreatorApprovalQueue approvals;
    assert(!approvals.submit(ChangeKind::ProductionCode, ""));
    const auto proposal = approvals.submit(
        ChangeKind::ModelOrWeights, "Promote candidate model after benchmark");
    assert(proposal.has_value());
    assert(approvals.pending().size() == 1U);
    assert(!approvals.resolve(*proposal, ApprovalState::Pending));
    assert(!approvals.resolve("unknown", ApprovalState::Approved));
    assert(approvals.resolve(*proposal, ApprovalState::Approved));
    assert(!approvals.resolve(*proposal, ApprovalState::Rejected));
    const auto approved = approvals.find(*proposal);
    assert(approved && approved->state == ApprovalState::Approved);
    assert(approvals.pending().empty());

    CreatorApprovalQueue restoredQueue;
    assert(restoredQueue.restore(approvals.all()));
    const auto nextProposal = restoredQueue.submit(
        ChangeKind::PromptOrPolicy, "Persisted queue sequence continues");
    assert(nextProposal && *nextProposal == "learning-2");
    const std::vector<ApprovalProposal> invalidRestore{
        {"learning-3", ChangeKind::ProductionCode, "valid", ApprovalState::Pending},
        {"learning-3", ChangeKind::ProductionCode, "duplicate", ApprovalState::Pending}
    };
    assert(!restoredQueue.restore(invalidRestore));
    assert(restoredQueue.find(*nextProposal).has_value());
    assert(!restoredQueue.submit(ChangeKind::ProductionCode, std::string(4097U, 'x')));

    SandboxQuotaPolicy quota;
    assert(quota.config().initial_mib == 2048U);
    assert(quota.allowed_mib(0U, 10000U) == 2048U);
    assert(quota.allowed_mib(2048U, 10000U) == 2048U);
    assert(quota.can_grow_to(4096U, 8192U));
    assert(!quota.can_grow_to(4096U, 5000U));
    assert(!quota.can_grow_to(20000U, 100000U));
    assert(quota.allowed_mib(2048U, 1024U) == 2048U);

    BackgroundWorkContext context;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::RuntimeContextUnvalidated);
    context.enabled = true;
    assert(!evaluate_background_work(context).may_run);
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::RuntimeContextUnvalidated);
    context.runtime_context_validated = true;
    context.enabled = false;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::DisabledByCreator);
    context.enabled = true;
    context.foreground_busy = true;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::ForegroundBusy);
    context.foreground_busy = false;
    context.vehicle_diagnostics_active = true;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::VehicleDiagnosticsActive);
    context.vehicle_diagnostics_active = false;
    context.resource_pressure = automind::runtime::ResourcePressure::Critical;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::ResourcePressure);
    context.resource_pressure = automind::runtime::ResourcePressure::Normal;
    context.heavy_task = true;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::HeavyTaskNotAllowed);
    context.heavy_tasks_allowed = true;
    assert(evaluate_background_work(context).may_run);
    context.resource_pressure = automind::runtime::ResourcePressure::Moderate;
    assert(evaluate_background_work(context).reason ==
        BackgroundPauseReason::HeavyTaskNotAllowed);
    context.heavy_task = false;
    assert(evaluate_background_work(context).may_run);

    return 0;
}
