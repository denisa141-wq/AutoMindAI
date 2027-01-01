#include "automindai/runtime_control.hpp"
#include "automindai/task_handler_registry.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
namespace {

void verify_local_control_status_enqueue_restart_and_stop() {
    const auto directory = automindai::test_support::unique_temp_path("automindai_runtime_control_tests");
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory;
    config.worker_pool.worker_count = 1;
    config.worker_pool.reserved_interactive_workers = 1;
    config.apsds_policy.allowed_domains = {"engineering"};
    config.service.idle_poll_interval = std::chrono::milliseconds(5);
    config.service.max_attempts = 1;
    config.supervisor.health_check_interval = std::chrono::milliseconds(5);
    config.supervisor.startup_grace_period = std::chrono::milliseconds(500);
    config.supervisor.restart_base_delay = std::chrono::milliseconds(5);
    config.supervisor.restart_max_delay = std::chrono::milliseconds(20);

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
            "diagnostics.ping",
            [&executed](const automindai::ScheduledTask& task,
                        const automindai::RuntimeService::CancellationProbe& cancelled,
                        const automindai::RuntimeService::PauseCheckpoint&) {
                if (cancelled() || task.payload != "ping") {
                    return false;
                }
                executed.fetch_add(1, std::memory_order_relaxed);
                return true;
            }));
        assert(registry.register_handler(
            "diagnostics.fail",
            [](const automindai::ScheduledTask&,
               const automindai::RuntimeService::CancellationProbe&,
               const automindai::RuntimeService::PauseCheckpoint&) {
                return false;
            }));

        automindai::RuntimeHost host(config, registry.executor());
        const auto register_control_step = [&host](const std::string& step_id) {
            return host.register_apsds_step_handler(
                "engineering", step_id,
                [](const automindai::DeveloperAgent::StepContext&,
                   const automindai::DeveloperAgent::CancellationProbe&,
                   const automindai::DeveloperAgent::PauseCheckpoint&,
                   std::string& artifact, std::string&) {
                    artifact = "ipc-test-artifact";
                    return true;
                },
                [](const automindai::DeveloperAgent::StepContext&, const std::string& artifact,
                   const automindai::DeveloperAgent::CancellationProbe&,
                   const automindai::DeveloperAgent::PauseCheckpoint&, std::string& error) {
                    if (artifact != "ipc-test-artifact") {
                        error = "IPC test QA rejected artifact";
                        return false;
                    }
                    return true;
                });
        };
        assert(register_control_step("review"));
        assert(register_control_step("inspect"));
        std::atomic_bool run_result{false};
        std::jthread runner([&host, &run_result]() {
            run_result.store(host.run(), std::memory_order_release);
        });

        bool started = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (host.healthy()) {
                started = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(started);
        const auto socket_path = directory / "control.sock";
        automindai::RuntimeControlServer server(host, socket_path, {static_cast<std::uint32_t>(::getuid())});
        std::string error;
        assert(server.start(error));
        assert(server.running());
        assert(std::filesystem::exists(socket_path));

        automindai::apsds::Proposal initial;
        initial.id = "ipc-goal-1";
        initial.title = "IPC authorization test";
        initial.domain = "engineering";
        initial.priority = 60;
        initial.resource_units = 1;
        initial.evidence.push_back({"unit-test", "validated fixture"});
        initial.steps.push_back({"review", "Review the proposed change", true, false, false});
        error.clear();
        assert(host.submit_goal(initial, error));

        automindai::RuntimeControlRequest goals_request;
        goals_request.command = automindai::RuntimeControlCommand::ApsdsGoals;
        const auto goals = automindai::RuntimeControlClient::request(socket_path, goals_request, error);
        assert(goals && goals->success);
        assert(goals->message.find("goal=ipc-goal-1|IPC authorization test|engineering|active") != std::string::npos);
        assert(goals->message.find("step=ipc-goal-1|review|approval|pending|pending") != std::string::npos);

        automindai::RuntimeControlRequest authorize_request;
        authorize_request.command = automindai::RuntimeControlCommand::ApsdsAuthorizeStep;
        authorize_request.id = "ipc-goal-1";
        authorize_request.type = "review";
        const auto authorized = automindai::RuntimeControlClient::request(socket_path, authorize_request, error);
        assert(authorized && authorized->success);
        assert(authorized->message == "APSDS step authorized");
        const auto authorized_goals = automindai::RuntimeControlClient::request(socket_path, goals_request, error);
        assert(authorized_goals && authorized_goals->success);
        assert(authorized_goals->message.find("step=ipc-goal-1|review|approval|approved|pending") != std::string::npos);

        authorize_request.id = "missing-goal";
        const auto missing_authorization = automindai::RuntimeControlClient::request(socket_path, authorize_request, error);
        assert(missing_authorization && !missing_authorization->success);

        automindai::RuntimeControlRequest submit_request;
        submit_request.command = automindai::RuntimeControlCommand::ApsdsSubmitGoal;
        submit_request.id = "ipc-goal-2";
        submit_request.type = "engineering";
        submit_request.payload =
            "v=1\n title_hex=495043207375626d69742074657374\npriority=40\nresources=1\nrisk=internal\n"
            "evidence_source_hex=756e69742d74657374\nevidence_observation_hex=76616c696461746564\n"
            "step_id_hex=696e7370656374\nstep_description_hex=496e737065637420746865206368616e6765\n"
            "requires_approval=0\n";
        // Keep the wire format canonical and reject unknown fields.
        submit_request.payload.erase(submit_request.payload.find(" title_hex"), 1);
        const auto submitted = automindai::RuntimeControlClient::request(socket_path, submit_request, error);
        assert(submitted && submitted->success);
        const auto after_submit = automindai::RuntimeControlClient::request(socket_path, goals_request, error);
        assert(after_submit && after_submit->success);
        assert(after_submit->message.find("goal=ipc-goal-2|IPC submit test|engineering|active") != std::string::npos);

        // An already persisted goal ID is a definite rejection, not an
        // indeterminate partial commit.
        const auto duplicate_submit = automindai::RuntimeControlClient::request(
            socket_path, submit_request, error);
        assert(duplicate_submit && !duplicate_submit->success);
        assert(duplicate_submit->message == "Duplicate goal id");

        // Parser rejects malformed versions, duplicate fields, disallowed domains,
        // out-of-range values and unknown keys without persisting any goal.
        auto reject_submit = [&](const std::string& id, const std::string& payload,
                                 const std::string& domain = "engineering") {
            submit_request.id = id;
            submit_request.type = domain;
            submit_request.payload = payload;
            const auto response = automindai::RuntimeControlClient::request(
                socket_path, submit_request, error);
            return response && !response->success;
        };
        const std::string valid_payload =
            "v=1\ntitle_hex=74657374\npriority=40\nresources=1\nrisk=internal\n"
            "evidence_source_hex=74657374\nevidence_observation_hex=76616c6964\n"
            "step_id_hex=73746570\nstep_description_hex=766572696679\n"
            "requires_approval=0\n";
        std::string malformed = valid_payload;
        malformed.erase(0U, 4U);
        assert(reject_submit("missing-version", malformed));
        assert(reject_submit("duplicate-version", "v=1\n" + valid_payload));
        malformed = valid_payload;
        const auto risk_pos = malformed.find("risk=internal");
        malformed.replace(risk_pos, std::string("risk=internal").size(), "risk=unsafe");
        assert(reject_submit("invalid-risk", malformed));
        malformed = valid_payload;
        const auto priority_pos = malformed.find("priority=40");
        malformed.replace(priority_pos, std::string("priority=40").size(), "priority=101");
        assert(reject_submit("invalid-priority", malformed));
        assert(reject_submit("disallowed-domain", valid_payload, "untrusted-domain"));
        malformed = valid_payload;
        const auto title_pos = malformed.find("title_hex=74657374");
        malformed.replace(title_pos, std::string("title_hex=74657374").size(), "title_hex=7c");
        assert(reject_submit("title-delimiter", malformed));
        malformed = valid_payload;
        const auto title_newline_pos = malformed.find("title_hex=74657374");
        malformed.replace(title_newline_pos, std::string("title_hex=74657374").size(), "title_hex=0a");
        assert(reject_submit("title-newline", malformed));
        malformed = valid_payload;
        const auto step_id_pos = malformed.find("step_id_hex=73746570");
        malformed.replace(step_id_pos, std::string("step_id_hex=73746570").size(), "step_id_hex=7c");
        assert(reject_submit("step-id-delimiter", malformed));
        submit_request.id = "oversized";
        submit_request.type = "engineering";
        submit_request.payload = std::string(8193U, 'x');
        const auto oversized_submit = automindai::RuntimeControlClient::request(
            socket_path, submit_request, error);
        assert(!oversized_submit);
        assert(error.find("Invalid APSDS submit fields") != std::string::npos);

        submit_request.id = "invalid|goal-id";
        submit_request.type = "engineering";
        submit_request.payload = valid_payload;
        error.clear();
        const auto delimiter_id_submit = automindai::RuntimeControlClient::request(
            socket_path, submit_request, error);
        assert(!delimiter_id_submit);
        assert(error.find("Invalid APSDS submit fields") != std::string::npos);

        submit_request.id = "ipc-goal-3";
        submit_request.type = "engineering";
        submit_request.payload = valid_payload + "unknown=field\n";
        const auto malformed_submit = automindai::RuntimeControlClient::request(socket_path, submit_request, error);
        assert(malformed_submit && !malformed_submit->success);

        automindai::RuntimeControlRequest status_request;
        status_request.command = automindai::RuntimeControlCommand::Status;
        auto status = automindai::RuntimeControlClient::request(
            socket_path, status_request, error);
        assert(status && status->success);
        assert(status->message.find("state=Running") != std::string::npos);
        assert(status->message.find("healthy=true") != std::string::npos);

        automindai::RuntimeControlRequest invalid_request;
        invalid_request.command = automindai::RuntimeControlCommand::Enqueue;
        invalid_request.id = "1";
        invalid_request.type = "Invalid.Type";
        invalid_request.payload = "ping";
        error.clear();
        const auto invalid = automindai::RuntimeControlClient::request(
            socket_path, invalid_request, error);
        assert(!invalid);
        assert(error.find("Invalid enqueue") != std::string::npos);

        automindai::RuntimeControlRequest enqueue_request;
        enqueue_request.command = automindai::RuntimeControlCommand::Enqueue;
        enqueue_request.id = "1";
        enqueue_request.type = "diagnostics.ping";
        enqueue_request.payload = "ping";
        enqueue_request.priority = automindai::TaskPriority::High;
        error.clear();
        const auto queued = automindai::RuntimeControlClient::request(
            socket_path, enqueue_request, error);
        assert(queued && queued->success);

        bool completed = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto task = host.find("diagnostics.ping/1");
            if (task && task->state == automindai::TaskState::Completed) {
                completed = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(completed);
        assert(executed.load(std::memory_order_relaxed) == 1);

        // A lost RuntimeControl response can cause the caller to replay the
        // same enqueue after the task already completed. Identical retries are
        // acknowledged without executing a duplicate task.
        error.clear();
        const auto duplicate_queued = automindai::RuntimeControlClient::request(
            socket_path, enqueue_request, error);
        assert(duplicate_queued && duplicate_queued->success);
        assert(executed.load(std::memory_order_relaxed) == 1);

        // The same id is not an idempotency key for different work.
        auto conflicting_enqueue = enqueue_request;
        conflicting_enqueue.payload = "different payload";
        error.clear();
        const auto conflicting = automindai::RuntimeControlClient::request(
            socket_path, conflicting_enqueue, error);
        assert(conflicting && !conflicting->success);
        auto conflicting_priority = enqueue_request;
        conflicting_priority.priority = automindai::TaskPriority::Critical;
        error.clear();
        const auto priority_conflict = automindai::RuntimeControlClient::request(
            socket_path, conflicting_priority, error);
        assert(priority_conflict && !priority_conflict->success);
        assert(executed.load(std::memory_order_relaxed) == 1);

        automindai::RuntimeControlRequest task_status_request;
        task_status_request.command = automindai::RuntimeControlCommand::TaskStatus;
        task_status_request.type = "diagnostics.ping";
        task_status_request.id = "1";
        error.clear();
        const auto task_status = automindai::RuntimeControlClient::request(
            socket_path, task_status_request, error);
        assert(task_status && task_status->success);
        assert(task_status->message.find("state=Completed") != std::string::npos);
        assert(task_status->message.find("\\nstate=") == std::string::npos);
        assert(task_status->message.find("\nstate=Completed") != std::string::npos);
        assert(task_status->message.find("attempts=1") != std::string::npos);

        // The failure budget is one attempt in this fixture, so the handler is
        // quarantined and discoverable through the read-only list control command.
        enqueue_request.id = "1";
        enqueue_request.type = "diagnostics.fail";
        enqueue_request.payload = "do-not-echo-this-payload";
        const auto failed_queued = automindai::RuntimeControlClient::request(
            socket_path, enqueue_request, error);
        assert(failed_queued && failed_queued->success);
        bool quarantined = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto task = host.find("diagnostics.fail/1");
            if (task && task->state == automindai::TaskState::Quarantined) {
                quarantined = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(quarantined);
        automindai::RuntimeControlRequest quarantine_request;
        quarantine_request.command = automindai::RuntimeControlCommand::QuarantinedTasks;
        const auto quarantine_list = automindai::RuntimeControlClient::request(
            socket_path, quarantine_request, error);
        assert(quarantine_list && quarantine_list->success);
        assert(quarantine_list->message.find("quarantined=1") != std::string::npos);
        assert(quarantine_list->message.find("task_id=diagnostics.fail/1") != std::string::npos);
        assert(quarantine_list->message.find("attempts=1") != std::string::npos);
        assert(quarantine_list->message.find("do-not-echo-this-payload") == std::string::npos);
        task_status_request.type = "diagnostics.fail";
        task_status_request.id = "1";
        const auto quarantined_status = automindai::RuntimeControlClient::request(
            socket_path, task_status_request, error);
        assert(quarantined_status && quarantined_status->success);
        assert(quarantined_status->message.find("state=Quarantined") != std::string::npos);

        task_status_request.type = "diagnostics.ping";
        task_status_request.id = "missing";
        error.clear();
        const auto missing_task = automindai::RuntimeControlClient::request(
            socket_path, task_status_request, error);
        assert(missing_task && !missing_task->success);
        assert(missing_task->message == "task not found");

        automindai::RuntimeControlRequest restart_request;
        restart_request.command = automindai::RuntimeControlCommand::Restart;
        error.clear();
        const auto restarted = automindai::RuntimeControlClient::request(
            socket_path, restart_request, error);
        assert(restarted && restarted->success);

        bool recovered = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto current = host.status();
            const auto task = host.find("diagnostics.ping/1");
            if (current.restart_attempts == 1 && current.healthy &&
                task && task->state == automindai::TaskState::Completed) {
                recovered = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(recovered);

        automindai::RuntimeControlRequest stop_request;
        stop_request.command = automindai::RuntimeControlCommand::Stop;
        error.clear();
        const auto stopped = automindai::RuntimeControlClient::request(
            socket_path, stop_request, error);
        assert(stopped && stopped->success);

        runner.join();
        assert(run_result.load(std::memory_order_acquire));
        assert(host.status().state == automindai::RuntimeSupervisor::State::Stopped);
        server.stop();
        assert(!server.running());
        assert(!std::filesystem::exists(socket_path));
        assert(registry.stats().handler_invocations == 2);
        assert(std::filesystem::file_size(directory / "audit.sqlite") > 0);
    }

    std::filesystem::remove_all(directory);
}

void verify_control_cancel_requests_cooperative_handler_cancellation() {
    const auto directory = automindai::test_support::unique_temp_path("automindai_runtime_control_cancel_task");
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory;
    config.worker_pool.worker_count = 1;
    config.worker_pool.reserved_interactive_workers = 1;
    config.service.idle_poll_interval = std::chrono::milliseconds(2);
    config.supervisor.health_check_interval = std::chrono::milliseconds(5);
    config.supervisor.startup_grace_period = std::chrono::milliseconds(500);

    std::atomic_bool handler_started{false};
    automindai::TaskHandlerRegistry registry(
        [](const automindai::ScheduledTask& task) -> std::optional<std::string> {
            const auto separator = task.id.find('/');
            return separator == std::string::npos
                ? std::nullopt
                : std::optional<std::string>(task.id.substr(0, separator));
        });
    assert(registry.register_handler(
        "diagnostics.wait",
        [&handler_started](const automindai::ScheduledTask&,
                           const automindai::RuntimeService::CancellationProbe& cancelled,
                           const automindai::RuntimeService::PauseCheckpoint&) {
            handler_started.store(true, std::memory_order_release);
            while (!cancelled()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return false;
        }));

    {
        automindai::RuntimeHost host(config, registry.executor());
        std::jthread runner([&host]() { (void)host.run(); });
        bool started = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (host.healthy()) {
                started = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(started);
        automindai::RuntimeControlServer server(host, directory / "control.sock");
        std::string error;
        assert(server.start(error));

        automindai::RuntimeControlRequest enqueue;
        enqueue.command = automindai::RuntimeControlCommand::Enqueue;
        enqueue.type = "diagnostics.wait";
        enqueue.id = "cancel-me";
        enqueue.priority = automindai::TaskPriority::High;
        const auto queued = automindai::RuntimeControlClient::request(
            directory / "control.sock", enqueue, error);
        assert(queued && queued->success);

        bool executing = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (handler_started.load(std::memory_order_acquire)) {
                executing = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(executing);

        automindai::RuntimeControlRequest cancel;
        cancel.command = automindai::RuntimeControlCommand::CancelTask;
        cancel.type = "diagnostics.wait";
        cancel.id = "cancel-me";
        const auto response = automindai::RuntimeControlClient::request(
            directory / "control.sock", cancel, error);
        assert(response && response->success);
        assert(response->message ==
               "cancellation accepted; query task status for final state");

        bool cancelled = false;
        for (int attempt = 0; attempt < 500; ++attempt) {
            const auto task = host.find("diagnostics.wait/cancel-me");
            if (task && task->state == automindai::TaskState::Cancelled) {
                cancelled = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(cancelled);

        automindai::RuntimeControlRequest stop;
        stop.command = automindai::RuntimeControlCommand::Stop;
        const auto stopped = automindai::RuntimeControlClient::request(
            directory / "control.sock", stop, error);
        assert(stopped && stopped->success);
        runner.join();
        server.stop();
    }

    std::filesystem::remove_all(directory);
}

void verify_control_server_recovers_stale_socket_after_crash() {
    const auto directory = automindai::test_support::unique_temp_path("automindai_runtime_control_stale_socket");
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory / "host";
    automindai::RuntimeHost host(
        config,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; });

    const auto socket_path = host.data_directory() / "control.sock";
    const int stale = ::socket(AF_UNIX, SOCK_STREAM, 0);
    assert(stale >= 0);
    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    const auto path_string = socket_path.string();
    assert(path_string.size() < sizeof(address.sun_path));
    std::memcpy(address.sun_path, path_string.c_str(), path_string.size() + 1);
    assert(::bind(stale, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
    ::close(stale);

    automindai::RuntimeControlServer server(host, socket_path);
    std::string error;
    assert(server.start(error));
    automindai::RuntimeControlRequest status_request;
    status_request.command = automindai::RuntimeControlCommand::Status;
    const auto status = automindai::RuntimeControlClient::request(
        socket_path, status_request, error);
    assert(status && status->success);
    server.stop();
    std::filesystem::remove_all(directory);
}

void verify_control_server_refuses_active_socket_replacement() {
    const auto directory = automindai::test_support::unique_temp_path("automindai_runtime_control_active_socket");
    std::filesystem::remove_all(directory);

    automindai::RuntimeHostConfig config;
    config.data_directory = directory / "host";
    automindai::RuntimeHost host(
        config,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; });

    const auto socket_path = host.data_directory() / "control.sock";
    automindai::RuntimeControlServer primary(host, socket_path);
    automindai::RuntimeControlServer duplicate(host, socket_path);
    std::string error;
    assert(primary.start(error));
    error.clear();
    assert(!duplicate.start(error));
    assert(error.find("already active") != std::string::npos);

    automindai::RuntimeControlRequest status_request;
    status_request.command = automindai::RuntimeControlCommand::Status;
    error.clear();
    const auto status = automindai::RuntimeControlClient::request(
        socket_path, status_request, error);
    assert(status && status->success);
    assert(status->message.find("state=Stopped") != std::string::npos);

    primary.stop();
    std::filesystem::remove_all(directory);
}

void verify_control_server_refuses_regular_file_replacement() {
    const auto directory = automindai::test_support::unique_temp_path("automindai_runtime_control_regular_file");
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory / "host");
    const auto socket_path = directory / "host" / "control.sock";
    {
        std::ofstream out(socket_path);
        assert(out);
        out << "do not replace";
    }

    automindai::RuntimeHostConfig config;
    config.data_directory = directory / "host";
    automindai::RuntimeHost host(
        config,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; });

    automindai::RuntimeControlServer server(host, socket_path);
    std::string error;
    assert(!server.start(error));
    assert(error.find("Refusing to replace") != std::string::npos);
    assert(std::filesystem::is_regular_file(socket_path));
    std::filesystem::remove_all(directory);
}

} // namespace

int main() {
    verify_local_control_status_enqueue_restart_and_stop();
    verify_control_cancel_requests_cooperative_handler_cancellation();
    verify_control_server_recovers_stale_socket_after_crash();
    verify_control_server_refuses_active_socket_replacement();
    verify_control_server_refuses_regular_file_replacement();
    return 0;
}
#elif defined(_WIN32)
int main() {
    const auto stage = [](const char* name) {
        std::cerr << "RUNTIME_CONTROL_WINDOWS_STAGE " << name << std::endl;
    };
    stage("create-host");
    const auto directory=automindai::test_support::unique_temp_path("automindai_runtime_control_windows");
    std::filesystem::remove_all(directory);
    automindai::RuntimeHostConfig config;
    config.data_directory=directory;
    config.worker_pool.worker_count=1;
    config.worker_pool.reserved_interactive_workers=1;
    config.service.idle_poll_interval=std::chrono::milliseconds(5);
    config.supervisor.health_check_interval=std::chrono::milliseconds(5);
    config.supervisor.startup_grace_period=std::chrono::milliseconds(500);
    automindai::RuntimeHost host(config,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; });
    stage("start-host-thread");
    stage("start-host-thread");
    std::jthread runner([&host](){ (void)host.run(); });
    bool healthy=false;
    for(int attempt=0;attempt<500;++attempt) {
        if(host.healthy()){ healthy=true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(healthy);
    stage("host-healthy");
    stage("host-healthy");
    automindai::RuntimeControlServer server(host,directory/"control.sock");
    std::string error;
    assert(server.start(error));
    stage("pipe-server-started");
    automindai::RuntimeControlRequest status;
    status.command=automindai::RuntimeControlCommand::Status;
    stage("status-request");
    stage("status-request");
    const auto response=automindai::RuntimeControlClient::request(directory/"control.sock",status,error);
    if (!response || !response->success) {
        std::cerr << "Windows RuntimeControl Status request failed: "
                  << (response ? response->message : error) << '\\n';
    }
    assert(response && response->success);
    stage("status-response");
    assert(response->message.find("state=Running")!=std::string::npos);
    automindai::RuntimeControlRequest stop;
    stop.command=automindai::RuntimeControlCommand::Stop;
    stage("stop-request");
    stage("stop-request");
    const auto stopped=automindai::RuntimeControlClient::request(directory/"control.sock",stop,error);
    assert(stopped && stopped->success);
    stage("stop-response");
    stage("join-host");
    runner.join();
    stage("stop-pipe-server");
    server.stop();
    assert(!server.running());
    stage("server-stopped");
    std::filesystem::remove_all(directory);
    return 0;
}
#else
int main() {
    automindai::RuntimeHostConfig config;
    config.data_directory =
        automindai::test_support::unique_temp_path("automindai_runtime_control_unsupported");
    automindai::RuntimeHost host(
        config,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; });

    const auto socket_path = config.data_directory / "control.sock";
    automindai::RuntimeControlServer server(host, socket_path);
    std::string error;
    assert(!server.start(error));
    assert(!server.running());
    assert(error.find("not supported on this platform") != std::string::npos);

    automindai::RuntimeControlRequest request;
    request.command = automindai::RuntimeControlCommand::Status;
    error.clear();
    const auto response =
        automindai::RuntimeControlClient::request(socket_path, request, error);
    assert(!response);
    assert(error.find("not supported on this platform") != std::string::npos);
    return 0;
}
#endif
