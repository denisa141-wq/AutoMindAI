#include "runtime/resource_task_scheduler.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace automind::runtime {

ResourceTaskScheduler::Lease::Lease(
    ResourceTaskScheduler* owner, std::uint64_t reserved_memory_mb) noexcept
    : owner_(owner), reserved_memory_mb_(reserved_memory_mb) {}

ResourceTaskScheduler::Lease::~Lease() { release(); }

ResourceTaskScheduler::Lease::Lease(Lease&& other) noexcept
    : owner_(std::exchange(other.owner_, nullptr)),
      reserved_memory_mb_(std::exchange(other.reserved_memory_mb_, 0U)) {}

ResourceTaskScheduler::Lease& ResourceTaskScheduler::Lease::operator=(Lease&& other) noexcept {
    if (this != &other) {
        release();
        owner_ = std::exchange(other.owner_, nullptr);
        reserved_memory_mb_ = std::exchange(other.reserved_memory_mb_, 0U);
    }
    return *this;
}

ResourceTaskScheduler::Lease::operator bool() const noexcept {
    return owner_ != nullptr;
}

void ResourceTaskScheduler::Lease::release() noexcept {
    if (owner_) {
        owner_->release(reserved_memory_mb_);
        owner_ = nullptr;
        reserved_memory_mb_ = 0U;
    }
}

ResourceTaskScheduler::ResourceTaskScheduler(std::size_t max_waiting_tasks)
    : max_waiting_tasks_(max_waiting_tasks) {}

void ResourceTaskScheduler::update_policy(AiTaskPolicy policy) {
    policy.max_parallel_tasks = std::clamp(policy.max_parallel_tasks, 1U, 64U);
    {
        std::lock_guard lock(mutex_);
        policy_ = policy;
    }
    changed_.notify_all();
}

bool ResourceTaskScheduler::can_start_locked(
    const AiTaskRequest& request, std::uint64_t ticket) const noexcept {
    if (active_tasks_ >= policy_.max_parallel_tasks) return false;

    // Select the first currently eligible waiter. A paused background job or
    // a large-memory request must not block smaller foreground inference.
    for (const auto& waiter : waiters_) {
        const auto& candidate = waiter.request;
        if (candidate.task_class == AiTaskClass::BackgroundHeavy &&
            !policy_.allow_background_heavy_tasks) {
            continue;
        }
        const bool needs_memory_budget =
            candidate.requires_memory_budget ||
            candidate.task_class == AiTaskClass::BackgroundHeavy;
        if (needs_memory_budget) {
            if (!policy_.memory_budget_known ||
                candidate.estimated_memory_mb == 0U ||
                candidate.estimated_memory_mb > policy_.available_task_memory_mb ||
                reserved_memory_mb_ > policy_.available_task_memory_mb -
                    candidate.estimated_memory_mb) {
                continue;
            }
        }
        return waiter.ticket == ticket;
    }
    (void)request;
    return false;
}

std::optional<ResourceTaskScheduler::Lease> ResourceTaskScheduler::acquire(
    const AiTaskRequest& request, std::chrono::milliseconds timeout,
    std::string* error, std::stop_token stop) {
    std::unique_lock lock(mutex_);
    if (stop.stop_requested()) {
        if (error) *error = "AI task admission cancelled";
        return std::nullopt;
    }
    const bool needs_memory_budget =
        request.requires_memory_budget ||
        request.task_class == AiTaskClass::BackgroundHeavy;
    if (needs_memory_budget &&
        (!policy_.memory_budget_known || request.estimated_memory_mb == 0U ||
         request.estimated_memory_mb > policy_.available_task_memory_mb)) {
        if (error) *error = "Task memory requirement exceeds the verified resource budget";
        return std::nullopt;
    }
    if (waiters_.size() >= max_waiting_tasks_) {
        if (error) *error = "AI task queue is full";
        return std::nullopt;
    }

    const std::uint64_t ticket = next_ticket_++;
    waiters_.push_back({ticket, request});
    const bool ready = changed_.wait_for(lock, stop, timeout, [&] {
        return can_start_locked(request, ticket);
    });
    if (!ready || stop.stop_requested()) {
        const auto it = std::find_if(waiters_.begin(), waiters_.end(),
            [ticket](const Waiter& waiter) { return waiter.ticket == ticket; });
        if (it != waiters_.end()) waiters_.erase(it);
        lock.unlock();
        changed_.notify_all();
        if (error) *error = stop.stop_requested()
            ? "AI task admission cancelled"
            : "Timed out waiting for an available AI resource slot";
        return std::nullopt;
    }

    const auto selected = std::find_if(waiters_.begin(), waiters_.end(),
        [ticket](const Waiter& waiter) { return waiter.ticket == ticket; });
    if (selected != waiters_.end()) waiters_.erase(selected);
    ++active_tasks_;
    if (needs_memory_budget) {
        reserved_memory_mb_ += request.estimated_memory_mb;
    }
    const auto reserved = needs_memory_budget
        ? request.estimated_memory_mb : 0U;
    lock.unlock();
    changed_.notify_all();
    return Lease(this, reserved);
}

void ResourceTaskScheduler::release(std::uint64_t reserved_memory_mb) noexcept {
    {
        std::lock_guard lock(mutex_);
        if (active_tasks_ > 0U) --active_tasks_;
        reserved_memory_mb_ = reserved_memory_mb_ >= reserved_memory_mb
            ? reserved_memory_mb_ - reserved_memory_mb : 0U;
    }
    changed_.notify_all();
}

std::uint32_t ResourceTaskScheduler::active_tasks() const noexcept {
    std::lock_guard lock(mutex_);
    return active_tasks_;
}

std::size_t ResourceTaskScheduler::waiting_tasks() const noexcept {
    std::lock_guard lock(mutex_);
    return waiters_.size();
}

std::uint64_t ResourceTaskScheduler::reserved_memory_mb() const noexcept {
    std::lock_guard lock(mutex_);
    return reserved_memory_mb_;
}

} // namespace automind::runtime
