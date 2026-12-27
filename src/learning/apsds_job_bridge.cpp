#include "learning/apsds_job_bridge.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace automind::learning::apsds {
namespace {
bool protected_risk(Risk risk) noexcept {
    return risk != Risk::InternalReversible;
}

std::uint64_t stable_workspace_hash(const std::string& goal_id,
                                   const std::string& step_id) noexcept {
    // This is an opaque deterministic key, not an authorization credential.
    // execute() checks uniqueness against the full planner state and fails closed
    // on a collision before dispatching any handler.
    constexpr std::uint64_t offset = 14695981039346656037ULL;
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = offset;
    const auto feed = [&](const unsigned char byte, std::uint64_t& value) {
        value ^= byte;
        value *= prime;
    };
    const auto goal_length = static_cast<std::uint64_t>(goal_id.size());
    const auto step_length = static_cast<std::uint64_t>(step_id.size());
    for (unsigned shift = 0; shift < 64U; shift += 8U) {
        feed(static_cast<unsigned char>((goal_length >> shift) & 0xffU), hash);
    }
    for (const unsigned char ch : goal_id) feed(ch, hash);
    for (unsigned shift = 0; shift < 64U; shift += 8U) {
        feed(static_cast<unsigned char>((step_length >> shift) & 0xffU), hash);
    }
    for (const unsigned char ch : step_id) feed(ch, hash);
    return hash;
}
} // namespace

JobBridge::JobBridge(PlanningEngine& planner, BackgroundJobStore& store,
                     BackgroundJobService& service,
                     std::uint64_t estimated_memory_mb, StepHandler handler,
                     StepVerifier verifier, LearningJobKind job_kind)
    : planner_(planner), store_(store), service_(service),
      estimated_memory_mb_(estimated_memory_mb), handler_(std::move(handler)),
      verifier_(std::move(verifier)), job_kind_(job_kind) {}

bool JobBridge::register_handler(std::string* error) {
    if (registered_) {
        if (error) *error = "APSDS job handler is already registered";
        return false;
    }
    if (estimated_memory_mb_ == 0U || !handler_ || !verifier_) {
        if (error) *error = "APSDS requires trusted handler and independent verifier callbacks plus a non-zero memory estimate";
        return false;
    }
    const bool registered = service_.register_handler(
        job_kind_, estimated_memory_mb_,
        [this](const LearningJob& job, LearningJobExecution& execution,
               std::stop_token token) {
            return execute(job, execution, token);
        }, error);
    registered_ = registered;
    return registered;
}

std::string JobBridge::workspace_for(const std::string& goal_id,
                                     const std::string& step_id) {
    std::ostringstream encoded;
    encoded << "apsds/" << std::hex << std::setw(16) << std::setfill('0')
            << stable_workspace_hash(goal_id, step_id);
    return encoded.str();
}

DevAgentIpcResult JobBridge::delegate_workspace_audit(
    const std::string& goal_id, const DevAgentApsdsClient& client) const {
    const auto goals = planner_.goals();
    const auto found = std::find_if(goals.begin(), goals.end(),
        [&](const Goal& goal) { return goal.proposal.id == goal_id; });
    if (found == goals.end() || found->status != GoalStatus::Active ||
        found->proposal.domain != "engineering" ||
        found->proposal.risk != Risk::InternalReversible ||
        found->proposal.resource_units != 1U ||
        found->proposal.priority < 0 || found->proposal.priority > 100 ||
        found->proposal.steps.size() != 1U ||
        found->proposal.steps.front().id != "workspace-audit" ||
        found->proposal.steps.front().requires_approval ||
        found->proposal.steps.front().approved ||
        found->proposal.steps.front().completed ||
        found->proposal.evidence.size() != 1U) {
        return {DevAgentIpcStatus::Rejected,
                "Only an active, reversible engineering/workspace-audit goal with evidence can be delegated"};
    }
    const auto& evidence = found->proposal.evidence.front();
    return client.submit_engineering_goal(
        found->proposal.id, found->proposal.title,
        static_cast<unsigned>(found->proposal.priority),
        evidence.source, evidence.observation,
        found->proposal.steps.front().id,
        found->proposal.steps.front().description);
}

DevAgentIpcResult JobBridge::authorize_remote_workspace_audit(
    const std::string& goal_id, const std::string& step_id,
    const DevAgentApsdsClient& client) const {
    if (step_id != "workspace-audit") {
        return {DevAgentIpcStatus::Rejected,
                "Remote authorization is restricted to engineering/workspace-audit"};
    }
    const auto local_goals = planner_.goals();
    const auto local = std::find_if(local_goals.begin(), local_goals.end(),
        [&](const Goal& item) { return item.proposal.id == goal_id; });
    if (local == local_goals.end() || local->status != GoalStatus::Active ||
        local->proposal.domain != "engineering" ||
        local->proposal.risk != Risk::InternalReversible ||
        local->proposal.resource_units != 1U ||
        local->proposal.priority < 0 || local->proposal.priority > 100 ||
        local->proposal.steps.size() != 1U ||
        local->proposal.steps.front().id != step_id ||
        local->proposal.steps.front().requires_approval ||
        local->proposal.steps.front().approved ||
        local->proposal.steps.front().completed ||
        local->proposal.evidence.size() != 1U) {
        return {DevAgentIpcStatus::Rejected,
                "Authorization requires a matching eligible local engineering/workspace-audit proposal"};
    }
    const auto response = client.goals();
    if (!response.success()) return response;
    std::vector<DevAgentRemoteGoal> remote_goals;
    std::string parse_error;
    if (!DevAgentApsdsClient::parse_goals(response.message, remote_goals, parse_error)) {
        return {DevAgentIpcStatus::TransportError,
                "Cannot safely inspect remote Goals response: " + parse_error};
    }
    const auto goal = std::find_if(remote_goals.begin(), remote_goals.end(),
        [&](const DevAgentRemoteGoal& item) { return item.id == goal_id; });
    if (goal == remote_goals.end() || goal->title != local->proposal.title ||
        goal->domain != local->proposal.domain || goal->status != "active" ||
        goal->steps.size() != 1U ||
        goal->steps.front().id != step_id ||
        !goal->steps.front().requires_approval ||
        goal->steps.front().approved || goal->steps.front().completed) {
        return {DevAgentIpcStatus::Rejected,
                "Remote goal is absent, not active, already authorized, completed, or outside the allow-list"};
    }
    // This method is an explicit authorization action; it is never called by
    // enqueue_ready_steps() or by the local worker.
    return client.authorize_step(goal_id, step_id);
}

DevAgentIpcResult JobBridge::reconcile_remote_workspace_audit(
    const std::string& goal_id, const DevAgentApsdsClient& client) const {
    const auto local_goals = planner_.goals();
    const auto local = std::find_if(local_goals.begin(), local_goals.end(),
        [&](const Goal& item) { return item.proposal.id == goal_id; });
    if (local == local_goals.end() || local->status != GoalStatus::Active ||
        local->proposal.domain != "engineering" ||
        local->proposal.risk != Risk::InternalReversible ||
        local->proposal.resource_units != 1U ||
        local->proposal.priority < 0 || local->proposal.priority > 100 ||
        local->proposal.steps.size() != 1U ||
        local->proposal.steps.front().id != "workspace-audit" ||
        local->proposal.steps.front().requires_approval ||
        local->proposal.steps.front().approved ||
        local->proposal.evidence.size() != 1U) {
        return {DevAgentIpcStatus::Rejected,
                "Local goal is not an eligible engineering/workspace-audit proposal"};
    }
    const auto response = client.goals();
    if (!response.success()) return response;
    std::vector<DevAgentRemoteGoal> remote_goals;
    std::string parse_error;
    if (!DevAgentApsdsClient::parse_goals(response.message, remote_goals, parse_error)) {
        return {DevAgentIpcStatus::TransportError,
                "Cannot safely parse remote Goals during reconciliation: " + parse_error};
    }
    const auto remote = std::find_if(remote_goals.begin(), remote_goals.end(),
        [&](const DevAgentRemoteGoal& item) { return item.id == goal_id; });
    if (remote == remote_goals.end()) {
        return {DevAgentIpcStatus::Indeterminate,
                "No matching remote goal is visible, but Runtime Control v1 cannot prove whether the earlier submit was persisted; do not retry automatically"};
    }
    const bool candidate_matches =
        remote->title == local->proposal.title &&
        remote->domain == local->proposal.domain &&
        remote->steps.size() == 1U &&
        remote->steps.front().id == local->proposal.steps.front().id;
    if (!candidate_matches) {
        return {DevAgentIpcStatus::Rejected,
                "Remote goal ID exists but its visible fields conflict with the local proposal"};
    }
    return {DevAgentIpcStatus::Indeterminate,
            "A remote goal with matching ID/title/domain/step was found. Runtime Control v1 omits evidence, priority and risk, so identity is not proven; do not mark the submit confirmed or retry automatically"};
}

std::optional<std::size_t> JobBridge::enqueue_ready_steps(std::string* error) {
    if (!registered_) {
        if (error) *error = "Register the APSDS job handler before enqueueing steps";
        return std::nullopt;
    }
    const auto goals = planner_.goals();
    const auto existing_jobs = store_.all();
    std::unordered_map<std::string, std::string> workspace_owners;
    for (const auto& goal : goals) {
        for (const auto& step : goal.proposal.steps) {
            const auto workspace = workspace_for(goal.proposal.id, step.id);
            const auto owner = std::to_string(goal.proposal.id.size()) + ":" + goal.proposal.id +
                std::to_string(step.id.size()) + ":" + step.id;
            const auto [it, inserted] = workspace_owners.emplace(workspace, owner);
            if (!inserted && it->second != owner) {
                if (error) *error = "APSDS workspace key collision; refusing to enqueue";
                return std::nullopt;
            }
        }
    }
    std::size_t queued = 0U;
    for (const auto& goal : goals) {
        if (goal.status != GoalStatus::Active) continue;
        const auto next = std::find_if(goal.proposal.steps.begin(), goal.proposal.steps.end(),
            [](const Step& step) { return !step.completed; });
        if (next == goal.proposal.steps.end()) continue;
        // Never translate a planner boolean into owner approval. External,
        // irreversible, and safety-critical steps remain unqueueable here.
        if (protected_risk(goal.proposal.risk) || next->requires_approval ||
            next->approved) continue;
        const auto workspace = workspace_for(goal.proposal.id, next->id);
        const LearningJob* existing = nullptr;
        for (const auto& job : existing_jobs) {
            if (job.kind != job_kind_ ||
                job.workspace_relative != workspace ||
                job.state == LearningJobState::Cancelled) continue;
            if (existing != nullptr) {
                if (error) *error = "Multiple durable jobs map to one APSDS step";
                return std::nullopt;
            }
            existing = &job;
        }
        if (existing != nullptr) {
            // Failed jobs are retryable through the store's explicit transition.
            // Queued, running, and paused jobs are resumed by the service.
            if (existing->state == LearningJobState::Failed) {
                if (!store_.transition(existing->id, LearningJobState::Queued, {}, error))
                    return std::nullopt;
                ++queued;
            } else if (existing->state == LearningJobState::Completed) {
                if (error) *error = "APSDS planner step is incomplete but its durable job is completed";
                return std::nullopt;
            }
            continue;
        }
        auto id = store_.enqueue(job_kind_, workspace, error);
        if (!id) return std::nullopt;
        ++queued;
    }
    if (error) error->clear();
    return queued;
}

BackgroundJobOutcome JobBridge::execute(
    const LearningJob& job, LearningJobExecution& execution,
    std::stop_token stop_token) {
    if (job.kind != job_kind_)
        return BackgroundJobOutcome::failed("APSDS durable job kind does not match this bridge");
    const auto goals = planner_.goals();
    const Goal* goal = nullptr;
    const Step* step = nullptr;
    for (const auto& candidate : goals) {
        for (const auto& candidate_step : candidate.proposal.steps) {
            if (workspace_for(candidate.proposal.id, candidate_step.id) ==
                job.workspace_relative) {
                if (goal != nullptr) {
                    return BackgroundJobOutcome::failed(
                        "APSDS workspace key collision; manual review required");
                }
                goal = &candidate;
                step = &candidate_step;
            }
        }
    }
    if (goal == nullptr || step == nullptr) {
        return BackgroundJobOutcome::failed("APSDS job workspace does not map to a planner step");
    }
    // A previous run may have persisted planner completion but failed before
    // the durable job-state transition. Replaying that job is idempotent.
    if (step->completed) return BackgroundJobOutcome::completed();
    if (goal->status != GoalStatus::Active) {
        return BackgroundJobOutcome::failed("APSDS goal is not active");
    }
    const auto next = std::find_if(goal->proposal.steps.begin(), goal->proposal.steps.end(),
        [](const Step& item) { return !item.completed; });
    if (next == goal->proposal.steps.end() || next->id != step->id) {
        return BackgroundJobOutcome::failed("APSDS step is out of order");
    }
    if (protected_risk(goal->proposal.risk) || step->requires_approval || step->approved) {
        return BackgroundJobOutcome::paused(
            "Protected APSDS step is blocked pending verified Ed25519 owner approval");
    }
    if (stop_token.stop_requested()) {
        return BackgroundJobOutcome::paused("APSDS step paused before execution");
    }

    auto outcome = handler_(*goal, *step, execution, stop_token);
    if (outcome.kind != BackgroundJobOutcomeKind::Completed) return outcome;
    if (stop_token.stop_requested()) {
        return BackgroundJobOutcome::paused(
            "APSDS step paused before independent QA");
    }
    std::string verification_error;
    const bool verified = verifier_(*goal, *step, job, stop_token, verification_error);
    if (stop_token.stop_requested()) {
        return BackgroundJobOutcome::paused(
            "APSDS step paused during independent QA");
    }
    if (!verified) {
        return BackgroundJobOutcome::failed(
            verification_error.empty() ? "Independent APSDS step verification failed"
                                       : std::move(verification_error));
    }

    std::string error;
    if (!planner_.mark_completed(goal->proposal.id, step->id, error)) {
        return BackgroundJobOutcome::failed(
            error.empty() ? "Could not persist APSDS step completion" : std::move(error));
    }
    // Queue the next reversible step. A queue-write failure does not roll back
    // the durable planner completion; the host can safely call this method again.
    (void)enqueue_ready_steps(&error);
    return BackgroundJobOutcome::completed();
}

} // namespace automind::learning::apsds
