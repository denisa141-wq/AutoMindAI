#include "automindai/runtime_supervisor.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace automindai {

RuntimeSupervisor::RuntimeSupervisor(RuntimeFactory factory)
    : RuntimeSupervisor(std::move(factory), Config{}) {}

RuntimeSupervisor::RuntimeSupervisor(RuntimeFactory factory, Config config)
    : factory_(std::move(factory)), config_(config) {
    if (!factory_) {
        throw std::invalid_argument("RuntimeSupervisor requires a runtime factory");
    }
    if (config_.health_check_interval <= std::chrono::milliseconds::zero() ||
        config_.startup_grace_period <= std::chrono::milliseconds::zero() ||
        config_.restart_base_delay <= std::chrono::milliseconds::zero() ||
        config_.restart_max_delay < config_.restart_base_delay ||
        config_.task_stall_timeout <= std::chrono::milliseconds::zero() ||
        config_.max_restart_attempts > 100) {
        throw std::invalid_argument("RuntimeSupervisor configuration is invalid");
    }
}

RuntimeSupervisor::~RuntimeSupervisor() {
    request_stop();
}

bool RuntimeSupervisor::run(const std::stop_token stop_token) {
    {
        std::lock_guard lock(mutex_);
        if (run_started_) {
            return false;
        }
        run_started_ = true;
        restart_attempts_ = 0;
        total_worker_failures_ = 0;
        last_error_.clear();
        state_ = State::Starting;
    }

    bool started = build_and_start(stop_token);
    while (!started && !stop_token.stop_requested() &&
           !stop_requested_.load(std::memory_order_relaxed)) {
        std::uint32_t attempt = 0;
        {
            std::lock_guard lock(mutex_);
            if (restart_attempts_ >= config_.max_restart_attempts) {
                break;
            }
            attempt = ++restart_attempts_;
            state_ = State::Restarting;
        }
        if (!wait_for(backoff_for(attempt), stop_token, false)) {
            break;
        }
        started = build_and_start(stop_token);
    }

    if (!started) {
        const bool stopping = stop_token.stop_requested() ||
                              stop_requested_.load(std::memory_order_relaxed);
        destroy_instance(stopping ? State::Stopped : State::Degraded);
        return stopping;
    }

    while (!stop_token.stop_requested() &&
           !stop_requested_.load(std::memory_order_relaxed)) {
        if (restart_requested_.exchange(false, std::memory_order_relaxed) || !healthy()) {
            if (!restart(stop_token)) {
                const bool stopping = stop_token.stop_requested() ||
                                      stop_requested_.load(std::memory_order_relaxed);
                destroy_instance(stopping ? State::Stopped : State::Degraded);
                return stopping;
            }
        }
        (void)wait_for(config_.health_check_interval, stop_token, true);
    }

    destroy_instance(State::Stopped);
    return true;
}

bool RuntimeSupervisor::build_and_start(const std::stop_token stop_token) {
    if (stop_token.stop_requested() ||
        stop_requested_.load(std::memory_order_relaxed)) {
        return false;
    }

    {
        std::lock_guard lock(mutex_);
        state_ = State::Starting;
    }

    RuntimeInstance candidate;
    try {
        candidate = factory_();
        if (!candidate.scheduler || !candidate.dispatcher || !candidate.worker_pool) {
            set_error("Runtime factory returned an incomplete runtime instance");
            return false;
        }

        if (!candidate.scheduler->load()) {
            set_error("Scheduler load/recovery failed");
            return false;
        }

        if (candidate.restore_after_scheduler_load) {
            std::string restore_error;
            if (!candidate.restore_after_scheduler_load(restore_error)) {
                set_error(restore_error.empty()
                    ? "Runtime subsystem recovery failed" :
                      "Runtime subsystem recovery failed: " + restore_error);
                return false;
            }
        }

        if (!candidate.worker_pool->start()) {
            set_error("Runtime worker pool refused to start");
            return false;
        }

        const auto deadline = std::chrono::steady_clock::now() +
                              config_.startup_grace_period;
        while (!candidate.worker_pool->healthy() &&
               std::chrono::steady_clock::now() < deadline &&
               !stop_token.stop_requested() &&
               !stop_requested_.load(std::memory_order_relaxed)) {
            (void)wait_for(std::chrono::milliseconds(10), stop_token, false);
        }

        if (stop_token.stop_requested() ||
            stop_requested_.load(std::memory_order_relaxed)) {
            candidate.worker_pool->stop();
            return false;
        }
        if (!candidate.worker_pool->healthy()) {
            candidate.worker_pool->stop();
            set_error("Runtime worker pool did not become healthy before startup timeout");
            return false;
        }

        {
            std::lock_guard lock(mutex_);
            instance_.emplace(std::move(candidate));
            state_ = State::Running;
            last_error_.clear();
        }
        return true;
    } catch (const std::exception& exception) {
        if (candidate.worker_pool) {
            try {
                candidate.worker_pool->stop();
            } catch (...) {
            }
        }
        set_error(std::string("Runtime startup failed: ") + exception.what());
        return false;
    } catch (...) {
        if (candidate.worker_pool) {
            try {
                candidate.worker_pool->stop();
            } catch (...) {
            }
        }
        set_error("Runtime startup failed with an unknown exception");
        return false;
    }
}

bool RuntimeSupervisor::restart(const std::stop_token stop_token) {
    destroy_instance(State::Restarting);

    while (!stop_token.stop_requested() &&
           !stop_requested_.load(std::memory_order_relaxed)) {
        std::uint32_t attempt = 0;
        {
            std::lock_guard lock(mutex_);
            if (restart_attempts_ >= config_.max_restart_attempts) {
                last_error_ = "Runtime restart budget exhausted";
                return false;
            }
            attempt = ++restart_attempts_;
            state_ = State::Restarting;
        }

        if (!wait_for(backoff_for(attempt), stop_token, false)) {
            return false;
        }
        if (build_and_start(stop_token)) {
            return true;
        }
    }
    return false;
}

void RuntimeSupervisor::destroy_instance(const State next_state) {
    std::optional<RuntimeInstance> previous;
    {
        std::lock_guard lock(mutex_);
        state_ = next_state;
        if (instance_) {
            previous = std::move(instance_);
            instance_.reset();
        }
    }

    if (previous && previous->worker_pool) {
        try {
            previous->worker_pool->stop();
        } catch (const std::exception& exception) {
            set_error(std::string("Worker pool shutdown failed: ") + exception.what());
        } catch (...) {
            set_error("Worker pool shutdown failed with an unknown exception");
        }

        const auto final_stats = previous->worker_pool->stats();
        std::lock_guard lock(mutex_);
        total_worker_failures_ += final_stats.worker_failures;
    }
}

bool RuntimeSupervisor::wait_for(const std::chrono::milliseconds duration,
                                  const std::stop_token stop_token,
                                  const bool wake_on_restart) {
    std::unique_lock lock(wait_mutex_);
    (void)wake_.wait_for(lock, stop_token, duration, [this, wake_on_restart] {
        return stop_requested_.load(std::memory_order_relaxed) ||
               (wake_on_restart &&
                restart_requested_.load(std::memory_order_relaxed));
    });
    return !stop_token.stop_requested() &&
           !stop_requested_.load(std::memory_order_relaxed);
}

std::chrono::milliseconds RuntimeSupervisor::backoff_for(
    const std::uint32_t attempt) const noexcept {
    auto delay = config_.restart_base_delay;
    for (std::uint32_t index = 1; index < attempt &&
         delay < config_.restart_max_delay; ++index) {
        if (delay.count() > config_.restart_max_delay.count() / 2) {
            delay = config_.restart_max_delay;
        } else {
            delay *= 2;
        }
    }
    return std::min(delay, config_.restart_max_delay);
}

void RuntimeSupervisor::set_error(std::string message) {
    std::lock_guard lock(mutex_);
    last_error_ = std::move(message);
}

void RuntimeSupervisor::request_restart() noexcept {
    restart_requested_.store(true, std::memory_order_relaxed);
    wake_.notify_all();
}

void RuntimeSupervisor::request_stop() noexcept {
    stop_requested_.store(true, std::memory_order_relaxed);
    wake_.notify_all();
}

bool RuntimeSupervisor::enqueue(ScheduledTask task) {
    std::lock_guard lock(mutex_);
    if (state_ != State::Running || !instance_ || !instance_->scheduler) {
        return false;
    }

    // RuntimeControl clients may retry after a response is lost even though the
    // scheduler committed the original request. A replay is acknowledged only
    // when every caller-controlled submission field still matches.
    if (const auto existing = instance_->scheduler->find(task.id)) {
        return existing->payload == task.payload &&
               existing->priority == task.priority &&
               existing->not_before_unix_ms == task.not_before_unix_ms;
    }
    return instance_->scheduler->enqueue(std::move(task));
}

std::optional<ScheduledTask> RuntimeSupervisor::find(const std::string& id) const {
    std::lock_guard lock(mutex_);
    if (state_ != State::Running || !instance_ || !instance_->scheduler) {
        return std::nullopt;
    }
    return instance_->scheduler->find(id);
}

std::vector<ScheduledTask> RuntimeSupervisor::quarantined_tasks() const {
    std::lock_guard lock(mutex_);
    if (state_ != State::Running || !instance_ || !instance_->scheduler) {
        return {};
    }
    auto tasks = instance_->scheduler->snapshot();
    tasks.erase(std::remove_if(tasks.begin(), tasks.end(), [](const ScheduledTask& task) {
        return task.state != TaskState::Quarantined;
    }), tasks.end());
    std::sort(tasks.begin(), tasks.end(), [](const ScheduledTask& lhs, const ScheduledTask& rhs) {
        return lhs.sequence < rhs.sequence;
    });
    return tasks;
}

bool RuntimeSupervisor::cancel_task(const std::string& id) {
    std::lock_guard lock(mutex_);
    return state_ == State::Running && instance_ && instance_->scheduler &&
           instance_->scheduler->cancel(id);
}

bool RuntimeSupervisor::healthy() const noexcept {
    std::lock_guard lock(mutex_);
    return state_ == State::Running && instance_ && instance_->worker_pool &&
           instance_->worker_pool->healthy();
}

bool RuntimeSupervisor::watchdog_healthy() const noexcept {
    std::lock_guard lock(mutex_);
    if (state_ != State::Running || !instance_ || !instance_->worker_pool ||
        !instance_->worker_pool->healthy()) {
        return false;
    }
    const auto worker_stats = instance_->worker_pool->stats();
    return !worker_stats.task_active ||
        worker_stats.longest_task_idle_ms <
            static_cast<std::uint64_t>(config_.task_stall_timeout.count());
}

RuntimeSupervisor::Status RuntimeSupervisor::status() const {
    std::lock_guard lock(mutex_);
    Status result;
    result.state = state_;
    result.restart_attempts = restart_attempts_;
    result.last_error = last_error_;
    result.worker_failures = total_worker_failures_;
    if (instance_ && instance_->worker_pool) {
        const auto worker_stats = instance_->worker_pool->stats();
        result.worker_failures = total_worker_failures_ + worker_stats.worker_failures;
        result.active_workers = worker_stats.active_workers;
        result.healthy = instance_->worker_pool->healthy();
    }
    return result;
}

} // namespace automindai
