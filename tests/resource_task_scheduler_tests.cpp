#include "runtime/resource_task_scheduler.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <string>
#include <thread>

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
    auto background_wait = scheduler.acquire(background, 10ms, &error);
    assert(!background_wait.has_value());

    policy.allow_background_heavy_tasks = true;
    scheduler.update_policy(policy);
    auto allowed_background = scheduler.acquire(background, 100ms);
    assert(allowed_background.has_value());
    allowed_background.reset();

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

    // Lease ownership is move-only and releases exactly once.
    auto lease = scheduler.acquire(background, 100ms);
    assert(lease.has_value());
    ResourceTaskScheduler::Lease moved = std::move(*lease);
    lease.reset();
    assert(scheduler.active_tasks() == 1U);
    moved = {};
    assert(scheduler.active_tasks() == 0U);

    return 0;
}
