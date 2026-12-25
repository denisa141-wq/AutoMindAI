#include "learning/apsds_job_bridge.hpp"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace automind::learning::apsds {
namespace {
constexpr char kHex[] = "0123456789abcdef";

bool protected_risk(Risk risk) {
    return risk != Risk::InternalReversible;
}

std::string encode_hex(const std::string& value) {
    std::string encoded;
    encoded.reserve(value.size() * 2U);
    for (const unsigned char ch : value) {
        encoded.push_back(kHex[ch >> 4U]);
        encoded.push_back(kHex[ch & 0x0fU]);
    }
    return encoded;
}

int hex_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

std::optional<std::string> decode_hex(const std::string& value) {
    if (value.empty() || (value.size() % 2U) != 0U || value.size() > 2048U) {
        return std::nullopt;
    }
    std::string decoded;
    decoded.reserve(value.size() / 2U);
    for (std::size_t i = 0; i < value.size(); i += 2U) {
        const int high = hex_value(value[i]);
        const int low = hex_value(value[i + 1U]);
        if (high < 0 || low < 0) return std::nullopt;
        decoded.push_back(static_cast<char>((high << 4) | low));
    }
    if (decoded.empty() || std::any_of(decoded.begin(), decoded.end(),
        [](unsigned char ch) { return ch < 0x20U || ch == 0x7fU; })) {
        return std::nullopt;
    }
    return decoded;
}
} // namespace

JobBridge::JobBridge(PlanningEngine& planner, BackgroundJobStore& store,
                     BackgroundJobService& service,
                     std::uint64_t estimated_memory_mb, StepHandler handler,
                     StepVerifier verifier)
    : planner_(planner), store_(store), service_(service),
      estimated_memory_mb_(estimated_memory_mb), handler_(std::move(handler)),
      verifier_(std::move(verifier)) {}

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
        LearningJobKind::CodeAnalysis, estimated_memory_mb_,
        [this](const LearningJob& job, LearningJobExecution& execution,
               std::stop_token token) {
            return execute(job, execution, token);
        }, error);
    registered_ = registered;
    return registered;
}

std::string JobBridge::workspace_for(const std::string& goal_id,
                                     const std::string& step_id) {
    return "apsds/" + encode_hex(goal_id) + "/" + encode_hex(step_id);
}

std::optional<std::pair<std::string, std::string>> JobBridge::decode_workspace(
    const std::string& workspace) {
    constexpr std::string_view prefix = "apsds/";
    if (workspace.rfind(prefix.data(), 0U) != 0U) return std::nullopt;
    const auto separator = workspace.find('/', prefix.size());
    if (separator == std::string::npos ||
        workspace.find('/', separator + 1U) != std::string::npos) return std::nullopt;
    auto goal = decode_hex(workspace.substr(prefix.size(), separator - prefix.size()));
    auto step = decode_hex(workspace.substr(separator + 1U));
    if (!goal || !step) return std::nullopt;
    return std::pair<std::string, std::string>{std::move(*goal), std::move(*step)};
}

std::optional<std::size_t> JobBridge::enqueue_ready_steps(std::string* error) {
    if (!registered_) {
        if (error) *error = "Register the APSDS job handler before enqueueing steps";
        return std::nullopt;
    }
    const auto goals = planner_.goals();
    const auto existing_jobs = store_.all();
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
        const bool already_present = std::any_of(
            existing_jobs.begin(), existing_jobs.end(),
            [&](const LearningJob& job) {
                return job.kind == LearningJobKind::CodeAnalysis &&
                       job.workspace_relative == workspace;
            });
        if (already_present) continue;
        auto id = store_.enqueue(LearningJobKind::CodeAnalysis, workspace, error);
        if (!id) return std::nullopt;
        ++queued;
    }
    if (error) error->clear();
    return queued;
}

BackgroundJobOutcome JobBridge::execute(
    const LearningJob& job, LearningJobExecution& execution,
    std::stop_token stop_token) {
    const auto decoded = decode_workspace(job.workspace_relative);
    if (!decoded) return BackgroundJobOutcome::failed("APSDS job workspace is malformed");

    const auto goals = planner_.goals();
    const auto goal = std::find_if(goals.begin(), goals.end(), [&](const Goal& item) {
        return item.proposal.id == decoded->first;
    });
    if (goal == goals.end()) return BackgroundJobOutcome::failed("APSDS goal no longer exists");

    const auto step = std::find_if(goal->proposal.steps.begin(), goal->proposal.steps.end(),
        [&](const Step& item) { return item.id == decoded->second; });
    if (step == goal->proposal.steps.end()) {
        return BackgroundJobOutcome::failed("APSDS step no longer exists");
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
