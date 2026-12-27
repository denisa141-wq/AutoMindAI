#include "automindai/runtime_worker_pool.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace automindai {

namespace {

void validate_config(const RuntimeWorkerPool::Config& config) {
    constexpr std::size_t kMaxWorkers = 32;
    if (config.worker_count == 0 || config.worker_count > kMaxWorkers) {
        throw std::invalid_argument("RuntimeWorkerPool worker_count must be in [1, 32]");
    }
    if (config.reserved_interactive_workers > config.worker_count) {
        throw std::invalid_argument(
            "RuntimeWorkerPool reserved_interactive_workers cannot exceed worker_count");
    }
}

} // namespace

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::TaskExecutor executor)
    : RuntimeWorkerPool(scheduler, dispatcher, std::move(executor), Config{}, RuntimeService::Config{}) {}

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::TaskExecutor executor,
    Config config)
    : RuntimeWorkerPool(scheduler, dispatcher, std::move(executor), config, RuntimeService::Config{}) {}

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::CooperativeTaskExecutor executor)
    : RuntimeWorkerPool(scheduler, dispatcher, std::move(executor), Config{}, RuntimeService::Config{}) {}

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::CooperativeTaskExecutor executor,
    Config config)
    : RuntimeWorkerPool(scheduler, dispatcher, std::move(executor), config, RuntimeService::Config{}) {}

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::TaskExecutor executor,
    Config config,
    RuntimeService::Config service_config)
    : scheduler_(scheduler),
      dispatcher_(dispatcher),
      executor_(std::move(executor)),
      config_(config),
      service_config_(std::move(service_config)) {
    validate_config(config_);
    if (!executor_) {
        throw std::invalid_argument("RuntimeWorkerPool requires a task executor");
    }
}

RuntimeWorkerPool::RuntimeWorkerPool(
    Scheduler& scheduler,
    ResourceAwareScheduler& dispatcher,
    RuntimeService::CooperativeTaskExecutor executor,
    Config config,
    RuntimeService::Config service_config)
    : scheduler_(scheduler),
      dispatcher_(dispatcher),
      cooperative_executor_(std::move(executor)),
      config_(config),
      service_config_(std::move(service_config)) {
    validate_config(config_);
    if (!cooperative_executor_) {
        throw std::invalid_argument("RuntimeWorkerPool requires a cooperative task executor");
    }
}

RuntimeWorkerPool::~RuntimeWorkerPool() {
    try {
        stop();
    } catch (...) {
        // Destructors must not terminate the host process. The supervisor
        // exposes worker failures and shutdown errors through its status path.
    }
}

bool RuntimeWorkerPool::start() {
    std::unique_lock lock(mutex_);
    if (running_) {
        return false;
    }

    workers_.clear();
    services_.clear();
    worker_failures_.store(0, std::memory_order_relaxed);
    active_workers_.store(0, std::memory_order_relaxed);
    pool_stop_source_ = std::stop_source{};
    const auto pool_stop_token = pool_stop_source_.get_token();
    running_ = true;
    try {
        for (std::size_t index = 0; index < config_.worker_count; ++index) {
            auto worker_config = service_config_;
            worker_config.interactive_only_worker =
                worker_config.interactive_only_worker ||
                index < config_.reserved_interactive_workers;

            std::unique_ptr<RuntimeService> service;
            if (cooperative_executor_) {
                service = std::make_unique<RuntimeService>(
                    scheduler_, dispatcher_, cooperative_executor_, worker_config);
            } else {
                service = std::make_unique<RuntimeService>(
                    scheduler_, dispatcher_, executor_, worker_config);
            }

            auto* service_ptr = service.get();
            services_.push_back(std::move(service));
            workers_.emplace_back([this, service_ptr, pool_stop_token](const std::stop_token) {
                active_workers_.fetch_add(1, std::memory_order_relaxed);
                try {
                    service_ptr->run(pool_stop_token);
                    if (!pool_stop_token.stop_requested()) {
                        worker_failures_.fetch_add(1, std::memory_order_relaxed);
                    }
                } catch (...) {
                    worker_failures_.fetch_add(1, std::memory_order_relaxed);
                }
                active_workers_.fetch_sub(1, std::memory_order_relaxed);
            });
        }
    } catch (...) {
        pool_stop_source_.request_stop();
        for (auto& worker : workers_) {
            worker.request_stop();
        }
        std::vector<std::jthread> workers;
        workers.swap(workers_);
        lock.unlock();
        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        lock.lock();
        services_.clear();
        running_ = false;
        throw;
    }

    return true;
}

void RuntimeWorkerPool::request_stop() noexcept {
    std::lock_guard lock(mutex_);
    // Signal independently of workers_: join() may already own the thread vector.
    pool_stop_source_.request_stop();
    for (auto& worker : workers_) {
        worker.request_stop();
    }
}

void RuntimeWorkerPool::join() {
    // Only one caller may take ownership of workers_ and publish running_=false.
    std::lock_guard join_lock(join_mutex_);
    std::vector<std::jthread> workers;
    {
        std::lock_guard lock(mutex_);
        workers.swap(workers_);
    }

    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }

    {
        std::lock_guard lock(mutex_);
        running_ = false;
    }
}

void RuntimeWorkerPool::stop() {
    request_stop();
    join();
}

bool RuntimeWorkerPool::running() const noexcept {
    std::lock_guard lock(mutex_);
    return running_;
}

bool RuntimeWorkerPool::healthy() const noexcept {
    std::lock_guard lock(mutex_);
    return running_ &&
        worker_failures_.load(std::memory_order_relaxed) == 0 &&
        active_workers_.load(std::memory_order_relaxed) == config_.worker_count;
}

RuntimeWorkerPool::Stats RuntimeWorkerPool::stats() const noexcept {
    std::lock_guard lock(mutex_);
    Stats aggregate;
    for (const auto& service : services_) {
        const auto current = service->stats();
        aggregate.started += current.started;
        aggregate.completed += current.completed;
        aggregate.failed += current.failed;
        aggregate.cancelled += current.cancelled;
        aggregate.retried += current.retried;
        aggregate.persistence_failures += current.persistence_failures;
        aggregate.audit_failures += current.audit_failures;
        if (current.task_active) {
            aggregate.task_active = true;
            aggregate.longest_task_idle_ms = std::max(
                aggregate.longest_task_idle_ms, current.task_idle_ms);
        }
    }
    aggregate.worker_failures = worker_failures_.load(std::memory_order_relaxed);
    aggregate.active_workers = active_workers_.load(std::memory_order_relaxed);
    return aggregate;
}

RuntimeWorkerPool::Config RuntimeWorkerPool::config() const noexcept {
    return config_;
}

} // namespace automindai
