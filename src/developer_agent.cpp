#include "automindai/developer_agent.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <utility>

namespace automindai {
namespace {
constexpr std::uint32_t kMaxHandlerAttempts = 3;
constexpr std::size_t kMaxIdentifierBytes = 128;

bool valid_handler_identifier(const std::string& value) {
    if (value.empty() || value.size() > kMaxIdentifierBytes) return false;
    return std::all_of(value.begin(), value.end(), [](const unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
               ch == '.' || ch == '_' || ch == '-';
    });
}

bool read_length_field(const std::string& payload, std::size_t& offset,
                       std::string& output) {
    const auto colon = payload.find(':', offset);
    if (colon == std::string::npos) return false;
    std::size_t length = 0;
    const auto parsed = std::from_chars(payload.data() + offset,
                                        payload.data() + colon, length);
    if (parsed.ec != std::errc{} || parsed.ptr != payload.data() + colon ||
        length > payload.size() - colon - 1) return false;
    offset = colon + 1;
    output.assign(payload, offset, length);
    offset += length;
    return true;
}

bool decode_task(const ScheduledTask& task, std::string& goal_id,
                 std::string& step_id) {
    if (!task.id.starts_with("apsds/") || !task.payload.starts_with("APSDS1"))
        return false;
    std::size_t offset = 6;
    if (!read_length_field(task.payload, offset, goal_id) ||
        !read_length_field(task.payload, offset, step_id) ||
        offset != task.payload.size() || goal_id.empty() || step_id.empty())
        return false;
    const auto expected_id = "apsds/" + std::to_string(goal_id.size()) + "/" +
        goal_id + "/" + std::to_string(step_id.size()) + "/" + step_id;
    return task.id == expected_id;
}

bool checkpoint(const std::function<bool()>& cancelled,
                const std::function<bool()>& pause,
                std::string& error) {
    try {
        if (cancelled && cancelled()) {
            error = "APSDS step was cancelled";
            return false;
        }
        if (pause && !pause()) {
            error = "APSDS step was paused or cancelled";
            return false;
        }
    } catch (...) {
        error = "APSDS cancellation or pause callback failed";
        return false;
    }
    return true;
}
} // namespace

DeveloperAgent::DeveloperAgent(Config config,
                               ResourceTelemetryProvider& telemetry,
                               ResourceMonitor& monitor)
    : planning_(std::move(config.data_directory), telemetry, monitor,
                std::move(config.planning_policy)) {}

std::string DeveloperAgent::handler_key(const std::string& domain,
                                        const std::string& step_id) {
    return domain + "/" + step_id;
}

bool DeveloperAgent::has_handler(const std::string& domain,
                                 const std::string& step_id) const {
    return handlers_.contains(handler_key(domain, step_id));
}

bool DeveloperAgent::register_step_handler(std::string domain, std::string step_id,
                                           StepHandler handler, StepVerifier verifier) {
    std::lock_guard lock(mutex_);
    if (ready_ || !valid_handler_identifier(domain) ||
        !valid_handler_identifier(step_id) || !handler || !verifier) return false;
    const auto key = handler_key(domain, step_id);
    return handlers_.emplace(key, RegisteredHandler{
        std::move(handler), std::move(verifier)}).second;
}

bool DeveloperAgent::restore(std::string& error) {
    std::lock_guard lock(mutex_);
    ready_ = false;
    if (!planning_.restore(error)) return false;
    for (const auto& goal : planning_.planning().goals()) {
        // Blocked goals are deliberately non-executable. Their queued tasks
        // are reconciled as Cancelled by ApsdsRuntime::restore(), so they do
        // not need handlers merely to keep the host available.
        if (goal.status != apsds::GoalStatus::Active) continue;
        for (const auto& step : goal.proposal.steps) {
            if (!step.completed && !has_handler(goal.proposal.domain, step.id)) {
                error = "Recovered APSDS goal has an unregistered domain/step handler: " +
                    goal.proposal.domain + "/" + step.id;
                return false;
            }
        }
    }
    ready_ = true;
    error.clear();
    return true;
}

bool DeveloperAgent::submit(apsds::Proposal proposal, std::string& error) {
    std::lock_guard lock(mutex_);
    if (!ready_) {
        error = "DeveloperAgent must restore with all required handlers before accepting goals";
        return false;
    }
    for (const auto& step : proposal.steps) {
        if (!has_handler(proposal.domain, step.id)) {
            error = "No trusted handler and independent verifier registered for " +
                proposal.domain + "/" + step.id;
            return false;
        }
    }
    const bool submitted = planning_.submit(std::move(proposal), error);
    if (!submitted && !planning_.is_restored()) ready_ = false;
    return submitted;
}

DeveloperAgent::ExecutionResult DeveloperAgent::execute_next(
    const bool interactive_active, const CancellationProbe& cancelled,
    const PauseCheckpoint& pause_checkpoint, std::string& error) {
    std::lock_guard lock(mutex_);
    if (!ready_) {
        error = "DeveloperAgent is not ready; restore and handler validation are required";
        return ExecutionResult::Rejected;
    }
    error.clear();
    const auto task = planning_.dispatch(interactive_active);
    if (!task) {
        error.clear();
        return ExecutionResult::NoTask;
    }

    std::string goal_id;
    std::string step_id;
    if (!decode_task(*task, goal_id, step_id)) {
        error = "Dispatched APSDS task has a malformed or mismatched identity";
        if (!planning_.fail(task->id, error)) {
            ready_ = false;
            return ExecutionResult::Rejected;
        }
        return ExecutionResult::Failed;
    }

    const auto goals = planning_.planning().goals();
    const auto goal = std::find_if(goals.begin(), goals.end(), [&](const apsds::Goal& item) {
        return item.proposal.id == goal_id;
    });
    if (goal == goals.end() || goal->status != apsds::GoalStatus::Active) {
        error = "Dispatched APSDS task has no active planning goal";
        std::string finalization_error;
        if (!planning_.fail(task->id, finalization_error)) {
            ready_ = false;
            error += "; failed to persist task rejection: " + finalization_error;
        }
        return ExecutionResult::Rejected;
    }
    const auto step = std::find_if(goal->proposal.steps.begin(), goal->proposal.steps.end(),
        [&](const apsds::Step& item) { return item.id == step_id; });
    const auto next = std::find_if(goal->proposal.steps.begin(), goal->proposal.steps.end(),
        [](const apsds::Step& item) { return !item.completed; });
    if (step == goal->proposal.steps.end() || step != next ||
        (step->requires_approval && !step->approved)) {
        error = "Dispatched APSDS step is not the next authorized step";
        std::string finalization_error;
        if (!planning_.fail(task->id, finalization_error)) {
            ready_ = false;
            error += "; failed to persist task rejection: " + finalization_error;
        }
        return ExecutionResult::Rejected;
    }

    const auto handler = handlers_.find(handler_key(goal->proposal.domain, step->id));
    if (handler == handlers_.end()) {
        error = "No trusted handler is registered for dispatched APSDS step";
        std::string finalization_error;
        if (!planning_.fail(task->id, finalization_error)) {
            ready_ = false;
            error += "; failed to persist task rejection: " + finalization_error;
        }
        return ExecutionResult::Rejected;
    }

    StepContext context{*goal, *step, *task};
    std::string artifact_id;
    bool succeeded = checkpoint(cancelled, pause_checkpoint, error);
    if (succeeded) {
        try {
            succeeded = handler->second.execute(context, cancelled, pause_checkpoint,
                                                artifact_id, error);
        } catch (const std::exception& exception) {
            error = std::string("APSDS handler threw: ") + exception.what();
            succeeded = false;
        } catch (...) {
            error = "APSDS handler threw an unknown exception";
            succeeded = false;
        }
    }
    if (succeeded) succeeded = checkpoint(cancelled, pause_checkpoint, error);
    if (succeeded) {
        try {
            succeeded = handler->second.verify(context, artifact_id, cancelled,
                                               pause_checkpoint, error);
        } catch (const std::exception& exception) {
            error = std::string("Independent APSDS verifier threw: ") + exception.what();
            succeeded = false;
        } catch (...) {
            error = "Independent APSDS verifier threw an unknown exception";
            succeeded = false;
        }
    }
    if (succeeded) succeeded = checkpoint(cancelled, pause_checkpoint, error);

    if (!succeeded) {
        if (error.empty()) error = "APSDS handler or independent verifier rejected the result";
        if (task->attempts < kMaxHandlerAttempts) {
            const auto delay = std::chrono::milliseconds(250 * (1U << (task->attempts - 1U)));
            std::string retry_error;
            if (planning_.retry(task->id, delay, retry_error))
                return ExecutionResult::Retried;
            error += "; retry persistence failed: " + retry_error;
            ready_ = false;
            return ExecutionResult::Rejected;
        }
        std::string failure_error;
        if (!planning_.fail(task->id, failure_error)) {
            error += "; failed to persist terminal failure: " + failure_error;
            ready_ = false;
            return ExecutionResult::Rejected;
        }
        if (!planning_.block_goal(goal_id, failure_error)) {
            error += "; failed to block APSDS goal after terminal failure: " + failure_error;
            ready_ = false;
            return ExecutionResult::Rejected;
        }
        return ExecutionResult::Failed;
    }

    if (!planning_.complete(task->id, error)) {
        // A durable journal completion may have outlived scheduler finalization.
        // Require restore before accepting or dispatching further work.
        ready_ = false;
        return ExecutionResult::Rejected;
    }
    error.clear();
    return ExecutionResult::Completed;
}

bool DeveloperAgent::authorize(const std::string& goal_id,
                               const std::string& step_id,
                               std::string& error) {
    std::lock_guard lock(mutex_);
    if (!ready_) {
        error = "DeveloperAgent is not ready";
        return false;
    }
    const bool authorized = planning_.authorize(goal_id, step_id, error);
    if (!authorized && !planning_.is_restored()) ready_ = false;
    return authorized;
}

std::vector<apsds::Goal> DeveloperAgent::goals() const {
    std::lock_guard lock(mutex_);
    return planning_.planning().goals();
}

DeveloperAgent::Capabilities DeveloperAgent::capabilities() noexcept {
    Capabilities result;
    result.typed_task_dispatch = true;
#if defined(__linux__)
    result.isolated_process_execution = true;
#endif
    return result;
}

} // namespace automindai