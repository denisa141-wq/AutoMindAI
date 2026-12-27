#pragma once

#include "automindai/runtime_service.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace automindai {

// Bounded host-side worker pool. Reserved workers dispatch only High/Critical
// tasks; general workers can dispatch every priority. Background handlers must
// cooperate with RuntimeService pause checkpoints and cancellation.
class RuntimeWorkerPool {
public:
    struct Config {
        std::size_t worker_count{2};
        std::size_t reserved_interactive_workers{1};
    };

    struct Stats {
        std::uint64_t started{0};
        std::uint64_t completed{0};
        std::uint64_t failed{0};
        std::uint64_t cancelled{0};
        std::uint64_t retried{0};
        std::uint64_t persistence_failures{0};
        std::uint64_t audit_failures{0};
        std::uint64_t worker_failures{0};
        std::size_t active_workers{0};
        bool task_active{false};
        std::uint64_t longest_task_idle_ms{0};
    };

    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::TaskExecutor executor);
    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::TaskExecutor executor,
                      Config config);
    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::TaskExecutor executor,
                      Config config,
                      RuntimeService::Config service_config);
    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::CooperativeTaskExecutor executor);
    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::CooperativeTaskExecutor executor,
                      Config config);
    RuntimeWorkerPool(Scheduler& scheduler,
                      ResourceAwareScheduler& dispatcher,
                      RuntimeService::CooperativeTaskExecutor executor,
                      Config config,
                      RuntimeService::Config service_config);

    RuntimeWorkerPool(const RuntimeWorkerPool&) = delete;
    RuntimeWorkerPool& operator=(const RuntimeWorkerPool&) = delete;
    ~RuntimeWorkerPool();

    // Returns false if already running. Throws if thread creation fails.
    [[nodiscard]] bool start();

    // Requests cooperative stop; join() waits for every worker to exit.
    void request_stop() noexcept;
    void join();
    void stop();

    [[nodiscard]] bool running() const noexcept;
    [[nodiscard]] bool healthy() const noexcept;
    [[nodiscard]] Stats stats() const noexcept;
    [[nodiscard]] Config config() const noexcept;

private:
    Scheduler& scheduler_;
    ResourceAwareScheduler& dispatcher_;
    RuntimeService::TaskExecutor executor_;
    RuntimeService::CooperativeTaskExecutor cooperative_executor_;
    Config config_;
    RuntimeService::Config service_config_;
    // Serializes joiners so a second stop/join cannot mark the pool stopped
    // while another caller is still joining the original worker threads.
    std::mutex join_mutex_;
    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<RuntimeService>> services_;
    std::vector<std::jthread> workers_;
    // Pool-wide cancellation remains reachable after join() moves workers_ out.
    std::stop_source pool_stop_source_;
    bool running_{false};
    std::atomic<std::uint64_t> worker_failures_{0};
    std::atomic<std::size_t> active_workers_{0};
};

} // namespace automindai
