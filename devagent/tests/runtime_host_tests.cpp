#include "automindai/runtime_host.hpp"
#include "automindai/task_handler_registry.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

void verify_runtime_host_wires_scheduler_audit_and_supervisor() {
    const auto directory = std::filesystem::temp_directory_path() /
                           "automindai_runtime_host_tests";
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory;
    config.worker_pool.worker_count = 1;
    config.worker_pool.reserved_interactive_workers = 1;
    config.service.idle_poll_interval = std::chrono::milliseconds(5);
    config.supervisor.health_check_interval = std::chrono::milliseconds(5);
    config.supervisor.startup_grace_period = std::chrono::milliseconds(500);
    config.supervisor.restart_base_delay = std::chrono::milliseconds(5);
    config.supervisor.restart_max_delay = std::chrono::milliseconds(20);
    config.apsds_policy.allowed_domains = {"maintenance"};
    // Keep this deterministic integration test independent of transient host load.
    config.resource_monitor.cpu_resume_percent = 99.0;
    config.resource_monitor.cpu_throttle_percent = 99.5;
    config.resource_monitor.cpu_critical_percent = 100.0;
    config.resource_monitor.memory_resume_percent = 99.0;
    config.resource_monitor.memory_throttle_percent = 99.5;
    config.resource_monitor.memory_critical_percent = 100.0;
    config.resource_monitor.disk_low_free_percent = 1.0;
    config.resource_monitor.disk_critical_free_percent = 0.0;
    config.resource_monitor.gpu_throttle_percent = 100.0;

    std::atomic_uint32_t executed{0};
    {
        automindai::TaskHandlerRegistry registry(
            [](const automindai::ScheduledTask& task) -> std::optional<std::string> {
                const auto separator = task.id.find('/');
                if (separator == std::string::npos) {
                    return std::nullopt;
                }
                return task.id.substr(0, separator);
            });
        assert(registry.register_handler(
            "host.smoke",
            [&executed](const automindai::ScheduledTask& task,
                        const automindai::RuntimeService::CancellationProbe& cancelled,
                        const automindai::RuntimeService::PauseCheckpoint&) {
                assert(task.priority == automindai::TaskPriority::High ||
                       task.priority == automindai::TaskPriority::Critical);
                if (cancelled() || task.payload != "host-smoke-payload") {
                    return false;
                }
                executed.fetch_add(1, std::memory_order_relaxed);
                return true;
            }));
        automindai::RuntimeHost host(config, registry.executor());
        assert(host.register_apsds_step_handler(
            "maintenance", "inspect",
            [](const automindai::DeveloperAgent::StepContext&,
               const automindai::DeveloperAgent::CancellationProbe&,
               const automindai::DeveloperAgent::PauseCheckpoint&,
               std::string& artifact, std::string&) {
                artifact = "host-inspection-artifact";
                return true;
            },
            [](const automindai::DeveloperAgent::StepContext&, const std::string& artifact,
               const automindai::DeveloperAgent::CancellationProbe&,
               const automindai::DeveloperAgent::PauseCheckpoint&, std::string& error) {
                if (artifact != "host-inspection-artifact") {
                    error = "host QA rejected artifact";
                    return false;
                }
                return true;
            }));

        std::atomic_bool run_result{false};
        std::jthread runner([&host, &run_result]() {
            run_result.store(host.run(), std::memory_order_release);
        });

        bool started = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (host.status().state == automindai::RuntimeSupervisor::State::Running &&
                host.healthy()) {
                started = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (!started) {
            const auto startup_status = host.status();
            std::cerr << "RuntimeHost startup did not become healthy; state="
                      << static_cast<int>(startup_status.state)
                      << " restart_attempts=" << startup_status.restart_attempts
                      << " active_workers=" << startup_status.active_workers
                      << " worker_failures=" << startup_status.worker_failures
                      << " last_error=" << startup_status.last_error << '\n';
        }
        assert(started);

        automindai::ScheduledTask task;
        task.id = "host.smoke/1";
        task.payload = "host-smoke-payload";
        task.priority = automindai::TaskPriority::High;
        assert(host.enqueue(task));

        bool completed = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto current = host.find(task.id);
            if (current && current->state == automindai::TaskState::Completed) {
                completed = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(completed);
        assert(executed.load(std::memory_order_relaxed) == 1);
        assert(registry.stats().handler_invocations == 1);

        host.request_restart();
        bool restarted = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto state = host.status();
            if (state.restart_attempts == 1 &&
                state.state == automindai::RuntimeSupervisor::State::Running &&
                state.healthy) {
                restarted = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(restarted);
        const auto recovered = host.find(task.id);
        assert(recovered && recovered->state == automindai::TaskState::Completed);

        automindai::apsds::Proposal goal;
        goal.id = "host-goal";
        goal.title = "RuntimeHost APSDS lifecycle";
        goal.domain = "maintenance";
        goal.priority = 50;
        goal.evidence.push_back({"runtime-host-test", "explicit handler and QA gate"});
        goal.steps.push_back({"inspect", "A typed, externally verified step", false, false, false});
        std::string apsds_error;
        assert(host.submit_goal(goal, apsds_error));
        const auto goals = host.goals();
        assert(goals.size() == 1);
        assert(goals.front().proposal.id == "host-goal");
        assert(goals.front().status == automindai::apsds::GoalStatus::Active);
        const auto continue_execution = [] { return true; };
        auto execution = automindai::DeveloperAgent::ExecutionResult::NoTask;
        for (int attempt = 0; attempt < 1000; ++attempt) {
            execution = host.execute_goal_step(false, {}, continue_execution, apsds_error);
            if (execution != automindai::DeveloperAgent::ExecutionResult::NoTask) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (execution != automindai::DeveloperAgent::ExecutionResult::Completed) {
            std::cerr << "APSDS execution result=" << static_cast<int>(execution)
                      << " error=" << apsds_error << '\n';
        }
        assert(execution == automindai::DeveloperAgent::ExecutionResult::Completed);
        assert(host.goals().front().status == automindai::apsds::GoalStatus::Completed);

        host.request_stop();
        runner.join();
        assert(run_result.load(std::memory_order_acquire));
        assert(host.status().state == automindai::RuntimeSupervisor::State::Stopped);
        assert(std::filesystem::exists(directory / "scheduler.sqlite"));
        assert(std::filesystem::exists(directory / "audit.sqlite"));
        assert(std::filesystem::file_size(directory / "audit.sqlite") > 0);
    }

    std::filesystem::remove_all(directory);
}

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
void verify_runtime_host_secures_existing_data_directory() {
    const auto directory = std::filesystem::temp_directory_path() /
                           "automindai_runtime_host_private_directory";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::filesystem::permissions(
        directory,
        std::filesystem::perms::owner_all | std::filesystem::perms::group_all,
        std::filesystem::perm_options::replace);

    {
        automindai::RuntimeHostConfig config;
        config.data_directory = directory;
        automindai::RuntimeHost host(
            config,
            [](const automindai::ScheduledTask&,
               const automindai::RuntimeService::CancellationProbe&,
               const automindai::RuntimeService::PauseCheckpoint&) { return true; });

        struct stat status {};
        assert(::stat(directory.c_str(), &status) == 0);
        assert(status.st_uid == ::geteuid());
        assert((status.st_mode & 0777) == S_IRWXU);
    }
    std::filesystem::remove_all(directory);
}
#endif

void verify_runtime_host_rejects_invalid_worker_configuration() {
    const auto directory = std::filesystem::temp_directory_path() /
                           "automindai_runtime_host_invalid_tests";
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory;
    config.worker_pool.worker_count = 0;
    bool rejected = false;
    try {
        automindai::RuntimeHost host(
            config,
            [](const automindai::ScheduledTask&,
               const automindai::RuntimeService::CancellationProbe&,
               const automindai::RuntimeService::PauseCheckpoint&) { return true; });
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
    std::filesystem::remove_all(directory);
}

} // namespace

int main() {
    verify_runtime_host_wires_scheduler_audit_and_supervisor();
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    verify_runtime_host_secures_existing_data_directory();
#endif
    verify_runtime_host_rejects_invalid_worker_configuration();
    return 0;
}
