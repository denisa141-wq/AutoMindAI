#pragma once

#include "learning/background_job_scheduler.hpp"
#include "learning/learning_control.hpp"

class ChatController;

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <thread>
#include <mutex>
#include <stop_token>
#include <string>
#include <unordered_map>

namespace automind::learning {

enum class BackgroundJobOutcomeKind : std::uint8_t {
    Completed,
    Paused,
    Failed
};

struct BackgroundJobOutcome {
    BackgroundJobOutcomeKind kind{BackgroundJobOutcomeKind::Paused};
    std::string message;

    [[nodiscard]] static BackgroundJobOutcome completed();
    [[nodiscard]] static BackgroundJobOutcome paused(std::string reason = {});
    [[nodiscard]] static BackgroundJobOutcome failed(std::string reason);
};

// Executes only handlers explicitly registered by trusted, built-in application
// code. It never loads plugins, scripts, downloaded code, or user-supplied binaries.
class BackgroundJobService final {
public:
    using Handler = std::function<BackgroundJobOutcome(
        const LearningJob&, LearningJobExecution&, std::stop_token)>;

    BackgroundJobService(BackgroundJobStore& store,
                         automind::runtime::ResourceTaskScheduler& scheduler);
    ~BackgroundJobService();

    BackgroundJobService(const BackgroundJobService&) = delete;
    BackgroundJobService& operator=(const BackgroundJobService&) = delete;

    [[nodiscard]] bool register_handler(LearningJobKind kind,
                                         std::uint64_t estimated_memory_mb,
                                         Handler handler,
                                         std::string* error = nullptr);
    void set_enabled(bool enabled) noexcept;
    void pause() noexcept;
    void resume() noexcept;
    [[nodiscard]] bool enabled() const noexcept;
    [[nodiscard]] bool start(std::string* error = nullptr);
    void stop() noexcept;
    [[nodiscard]] bool running() const noexcept;

    // Runs at most one durable job with a registered handler. Unsupported job
    // kinds remain queued and do not block later supported jobs. Exposed for
    // deterministic integration tests and foreground-controlled execution;
    // production normally uses start().
    [[nodiscard]] bool run_one(std::chrono::milliseconds timeout,
                               std::string* error = nullptr);

private:
    // Only ChatController may submit a runtime snapshot after sampling the
    // in-process ResourceGovernor. Public callers cannot forge admission by
    // setting BackgroundWorkContext::runtime_context_validated.
    friend class ::ChatController;
    friend struct BackgroundJobServiceTestAccess;
    [[nodiscard]] BackgroundWorkDecision apply_runtime_context(
        const BackgroundWorkContext& context) noexcept;

    struct RegisteredHandler {
        std::uint64_t estimated_memory_mb{0U};
        Handler callback;
    };

    void worker_loop(std::stop_token stop_token) noexcept;
    [[nodiscard]] static bool valid_kind(LearningJobKind kind) noexcept;

    BackgroundJobStore& store_;
    LearningJobScheduler scheduler_bridge_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::mutex execution_mutex_;
    std::unordered_map<unsigned int, RegisteredHandler> handlers_;
    std::stop_source current_job_stop_;
    std::jthread worker_;
    bool enabled_{false};
    bool runtime_context_validated_{false};
    bool runtime_context_allows_background_{false};
    bool started_{false};
};

} // namespace automind::learning
