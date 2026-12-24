#include "runtime/resource_task_scheduler.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <string>
#include <stop_token>
#include <optional>
#include <thread>
#include <utility>

using namespace automind::runtime;
using namespace std::chrono_literals;

int main() {
    ResourceTaskScheduler scheduler;
    AiTaskPolicy policy;
    policy.max_parallel_tasks = 2U;
    policy.allow_background_heavy_tasks = false;
    policy.memory_budget_known = true;
    policy.available_task_memory_mb = 2048U;
    scheduler.update_policy(policy);

    AiTaskRequest foreground;
    foreground.task_class = AiTaskClass::ForegroundInference;
    foreground.requires_memory_budget = true;
    foreground.estimated_memory_mb = 1024U;

    auto first = scheduler.acquire(foreground, 100ms);
    assert(first.has_value());
    auto second = scheduler.acquire(foreground, 100ms);
    assert(second.has_value());
    assert(scheduler.active_tasks() == 2U);
    assert(scheduler.reserved_memory_mb() == 2048U);

    auto blocked = scheduler.acquire(foreground, 10ms);
    assert(!blocked.has_value());

    second.reset();
    assert(scheduler.active_tasks() == 1U);
    auto third = scheduler.acquire(foreground, 100ms);
    assert(third.has_value());
    third.reset();
    first.reset();
    assert(scheduler.active_tasks() == 0U);
    assert(scheduler.reserved_memory_mb() == 0U);

    AiTaskRequest too_large = foreground;
    too_large.estimated_memory_mb = 4096U;
    std::string error;
    auto rejected = scheduler.acquire(too_large, 100ms, &error);
    assert(!rejected.has_value());
    assert(error.find("budget") != std::string::npos);

    AiTaskRequest background;
    background.task_class = AiTaskClass::BackgroundHeavy;
    background.estimated_memory_mb = 256U;
    // BackgroundHeavy must reserve memory even if a caller forgets to set
    // requires_memory_budget explicitly.
    auto background_wait = scheduler.acquire(background, 10ms, &error);
    assert(!background_wait.has_value());

    policy.allow_background_heavy_tasks = true;
    scheduler.update_policy(policy);

    // BackgroundHeavy cannot bypass resource telemetry by leaving the
    // optional requires_memory_budget flag false.
    AiTaskRequest zero_memory_background = background;
    zero_memory_background.estimated_memory_mb = 0U;
    auto zero_memory_rejected = scheduler.acquire(zero_memory_background, 100ms, &error);
    assert(!zero_memory_rejected.has_value());
    assert(error.find("budget") != std::string::npos);

    auto allowed_background = scheduler.acquire(background, 100ms);
    assert(allowed_background.has_value());
    assert(scheduler.reserved_memory_mb() == 256U);
    allowed_background.reset();
    assert(scheduler.reserved_memory_mb() == 0U);

    // A policy reduction never revokes active work but prevents another start.
    auto active = scheduler.acquire(foreground, 100ms);
    assert(active.has_value());
    policy.max_parallel_tasks = 1U;
    scheduler.update_policy(policy);
    auto timeout = scheduler.acquire(foreground, 10ms, &error);
    assert(!timeout.has_value());
    active.reset();

    // Unknown memory telemetry fails closed for tasks requiring a memory estimate.
    policy.memory_budget_known = false;
    scheduler.update_policy(policy);
    auto unknown_budget = scheduler.acquire(foreground, 100ms, &error);
    assert(!unknown_budget.has_value());

    // Restore valid telemetry for the lease ownership check.
    policy.memory_budget_known = true;
    scheduler.update_policy(policy);

    // Cancellation must wake a task waiting for an occupied scheduler slot.
    ResourceTaskScheduler cancel_scheduler;
    AiTaskPolicy cancel_policy;
    cancel_policy.max_parallel_tasks = 1U;
    cancel_policy.memory_budget_known = true;
    cancel_policy.available_task_memory_mb = 2048U;
    cancel_scheduler.update_policy(cancel_policy);
    auto occupied_slot = cancel_scheduler.acquire(
        AiTaskRequest{AiTaskClass::ForegroundInference, 0U, false}, 100ms);
    assert(occupied_slot.has_value());
    std::stop_source cancellation;
    std::optional<ResourceTaskScheduler::Lease> cancelled_lease;
    std::string cancellation_error;
    std::thread cancelled_waiter([&] {
        cancelled_lease = cancel_scheduler.acquire(
            AiTaskRequest{AiTaskClass::ForegroundInference, 0U, false},
            5s, &cancellation_error, cancellation.get_token());
    });
    for (int attempt = 0; attempt < 1000 && cancel_scheduler.waiting_tasks() == 0U; ++attempt) {
        std::this_thread::sleep_for(1ms);
    }
    assert(cancel_scheduler.waiting_tasks() == 1U);
    cancellation.request_stop();
    cancelled_waiter.join();
    assert(!cancelled_lease.has_value());
    assert(cancellation_error.find("cancelled") != std::string::npos);
    assert(cancel_scheduler.waiting_tasks() == 0U);
    occupied_slot.reset();
    assert(cancel_scheduler.active_tasks() == 0U);

    // Lease ownership is move-only and releases exactly once.
    auto lease = scheduler.acquire(background, 100ms);
    assert(lease.has_value());
    ResourceTaskScheduler::Lease moved = std::move(*lease);
    lease.reset();
    assert(scheduler.active_tasks() == 1U);
    moved = {};
    assert(scheduler.active_tasks() == 0U);

    // A paused heavy job must not head-of-line block foreground inference.
    ResourceTaskScheduler fair_scheduler;
    AiTaskPolicy fair_policy;
    fair_policy.max_parallel_tasks = 1U;
    fair_policy.allow_background_heavy_tasks = false;
    fair_policy.memory_budget_known = true;
    fair_policy.available_task_memory_mb = 2048U;
    fair_scheduler.update_policy(fair_policy);
    std::atomic<bool> background_timed_out{false};
    std::thread background_thread([&] {
        std::string background_error;
        auto waiting = fair_scheduler.acquire(background, 2s, &background_error);
        background_timed_out.store(!waiting.has_value());
    });
    for (int attempt = 0; attempt < 1000 && fair_scheduler.waiting_tasks() == 0U; ++attempt) {
        std::this_thread::sleep_for(1ms);
    }
    assert(fair_scheduler.waiting_tasks() == 1U);
    auto foreground_while_background_paused = fair_scheduler.acquire(
        AiTaskRequest{AiTaskClass::ForegroundInference, 0U, false}, 50ms);
    assert(foreground_while_background_paused.has_value());
    foreground_while_background_paused.reset();
    background_thread.join();
    assert(background_timed_out.load());

    return 0;
}
