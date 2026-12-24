#pragma once

#include <chrono>
#include <cstddef>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <stop_token>

namespace automind::runtime {

enum class AiTaskClass : std::uint8_t {
    ForegroundInference,
    InteractiveAnalysis,
    BackgroundHeavy
};

struct AiTaskRequest {
    AiTaskClass task_class{AiTaskClass::ForegroundInference};
    std::uint64_t estimated_memory_mb{0U};
    bool requires_memory_budget{false};
};

struct AiTaskPolicy {
    std::uint32_t max_parallel_tasks{1U};
    bool allow_background_heavy_tasks{false};
    std::uint64_t available_task_memory_mb{0U};
    bool memory_budget_known{false};
};

class ResourceTaskScheduler final {
public:
    class Lease final {
    public:
        Lease() = default;
        ~Lease();
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        Lease(Lease&& other) noexcept;
        Lease& operator=(Lease&& other) noexcept;
        [[nodiscard]] explicit operator bool() const noexcept;

    private:
        friend class ResourceTaskScheduler;
        Lease(ResourceTaskScheduler* owner, std::uint64_t reserved_memory_mb) noexcept;
        void release() noexcept;
        ResourceTaskScheduler* owner_{nullptr};
        std::uint64_t reserved_memory_mb_{0U};
    };

    explicit ResourceTaskScheduler(std::size_t max_waiting_tasks = 32U);
    void update_policy(AiTaskPolicy policy);
    [[nodiscard]] std::optional<Lease> acquire(
        const AiTaskRequest& request,
        std::chrono::milliseconds timeout,
        std::string* error = nullptr,
        std::stop_token stop = {});
    [[nodiscard]] std::uint32_t active_tasks() const noexcept;
    [[nodiscard]] std::size_t waiting_tasks() const noexcept;
    [[nodiscard]] std::uint64_t reserved_memory_mb() const noexcept;

private:
    void release(std::uint64_t reserved_memory_mb) noexcept;
    [[nodiscard]] bool can_start_locked(const AiTaskRequest& request,
                                        std::uint64_t ticket) const noexcept;

    const std::size_t max_waiting_tasks_;
    mutable std::mutex mutex_;
    std::condition_variable_any changed_;
    AiTaskPolicy policy_{};
    struct Waiter { std::uint64_t ticket; AiTaskRequest request; };
    std::deque<Waiter> waiters_;
    std::uint64_t next_ticket_{1U};
    std::uint32_t active_tasks_{0U};
    std::uint64_t reserved_memory_mb_{0U};
};

} // namespace automind::runtime
