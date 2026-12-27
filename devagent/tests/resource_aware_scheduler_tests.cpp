#include "automindai/resource_aware_scheduler.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

class FakeTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    explicit FakeTelemetryProvider(
        std::vector<std::optional<automindai::ResourceTelemetry>> samples)
        : samples_(std::move(samples)) {}

    std::optional<automindai::ResourceTelemetry> sample(
        const bool interactive_workload_active) override {
        if (next_ >= samples_.size()) {
            return std::nullopt;
        }
        auto result = samples_[next_++];
        if (result) {
            result->interactive_workload_active = interactive_workload_active;
        }
        return result;
    }

private:
    std::vector<std::optional<automindai::ResourceTelemetry>> samples_;
    std::size_t next_{0};
};

} // namespace

class IntermittentTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(bool) override {
        ++calls_;
        if (calls_ == 1) {
            return automindai::ResourceTelemetry{20.0, 30.0, 70.0, std::nullopt, false};
        }
        if (calls_ == 2) {
            throw std::runtime_error("temporary telemetry failure");
        }
        return automindai::ResourceTelemetry{60.0, 30.0, 70.0, std::nullopt, false};
    }
private:
    int calls_{0};
};

void verify_telemetry_failure_requires_resume_thresholds() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_resource_aware_telemetry_hysteresis.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    IntermittentTelemetryProvider provider;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, provider, monitor);

    dispatcher.refresh_state(false);
    assert(dispatcher.current_assessment());
    assert(dispatcher.current_assessment()->status == automindai::ResourceStatus::Normal);

    dispatcher.refresh_state(false);
    assert(scheduler.background_paused());
    assert(dispatcher.current_assessment());
    assert(dispatcher.current_assessment()->status == automindai::ResourceStatus::Invalid);

    dispatcher.refresh_state(false);
    assert(dispatcher.current_assessment());
    assert(dispatcher.current_assessment()->status == automindai::ResourceStatus::Throttled);
    assert(!scheduler.background_paused());

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

class ThrowingTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(bool) override {
        throw std::runtime_error("telemetry unavailable");
    }
};

void verify_telemetry_exceptions_fail_closed() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_resource_aware_telemetry_exception.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"background", "must remain pending", automindai::TaskPriority::Normal}));
    assert(scheduler.enqueue(
        {"critical", "interactive work remains eligible", automindai::TaskPriority::Critical}));

    ThrowingTelemetryProvider provider;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, provider, monitor);
    const auto task = dispatcher.take_next(false);
    assert(task && task->id == "critical");
    assert(scheduler.background_paused());
    assert(dispatcher.current_assessment());
    assert(dispatcher.current_assessment()->status == automindai::ResourceStatus::Invalid);
    const auto background = scheduler.find("background");
    assert(background && background->state == automindai::TaskState::Pending);

    dispatcher.refresh_state(false);
    assert(scheduler.background_paused());
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_operator_pause_survives_resource_refresh() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_operator_pause_resource_refresh.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FakeTelemetryProvider provider({
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        std::nullopt,
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false}
    });
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, provider, monitor);

    scheduler.set_background_paused(true);
    dispatcher.refresh_state(false);
    assert(scheduler.background_paused());

    scheduler.set_background_paused(false);
    assert(!scheduler.background_paused());

    dispatcher.refresh_state(false);
    assert(scheduler.background_paused());
    scheduler.set_background_paused(true);
    dispatcher.refresh_state(false);
    assert(scheduler.background_paused());
    scheduler.set_background_paused(false);
    assert(!scheduler.background_paused());

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

int main() {
    verify_telemetry_failure_requires_resume_thresholds();
    verify_operator_pause_survives_resource_refresh();
    verify_telemetry_exceptions_fail_closed();
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_resource_aware_scheduler.state";
    std::filesystem::remove(path);

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue({"background-1", "index", automindai::TaskPriority::Normal}));
    assert(scheduler.enqueue({"background-2", "optimize", automindai::TaskPriority::Low}));
    assert(scheduler.enqueue({"background-3", "compress", automindai::TaskPriority::Normal}));
    assert(scheduler.enqueue({"interactive", "respond", automindai::TaskPriority::Critical}));
    assert(scheduler.enqueue({"interactive-2", "alert", automindai::TaskPriority::High}));

    FakeTelemetryProvider provider({
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        automindai::ResourceTelemetry{10.0, 30.0, 70.0, std::nullopt, false},
        std::nullopt
    });
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(
        scheduler, provider, monitor, {100.0, 100.0, 2});

    auto task = dispatcher.take_next(true);
    assert(task && task->id == "interactive");
    assert(scheduler.background_paused());
    assert(scheduler.queued_background_jobs() == 3);
    assert(scheduler.complete(task->id));

    task = dispatcher.take_next(false);
    assert(task && task->id == "interactive-2");
    assert(dispatcher.current_assessment());
    assert(dispatcher.current_assessment()->status == automindai::ResourceStatus::Normal);

    assert(scheduler.complete(task->id));

    task = dispatcher.take_next(false);
    assert(task && task->id == "background-1");
    assert(scheduler.active_background_jobs() == 1);

    auto second_background = dispatcher.take_next(false);
    assert(second_background && second_background->id == "background-3");
    assert(scheduler.active_background_jobs() == 2);

    assert(!dispatcher.take_next(false));
    assert(!scheduler.background_paused());
    assert(scheduler.active_background_jobs() == 2);
    assert(scheduler.queued_background_jobs() == 1);

    assert(scheduler.complete("background-1"));
    assert(scheduler.complete("background-3"));
    assert(scheduler.enqueue({"interactive-3", "urgent alert", automindai::TaskPriority::High}));
    task = dispatcher.take_next(false);
    assert(task && task->id == "interactive-3");
    assert(scheduler.background_paused());

    std::filesystem::remove(path);
    return 0;
}
