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
