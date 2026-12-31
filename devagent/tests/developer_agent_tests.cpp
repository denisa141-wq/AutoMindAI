#include "automindai/developer_agent.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace {
class TestTelemetry final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(bool interactive) override {
        automindai::ResourceTelemetry sample;
        sample.cpu_usage_percent = 10.0;
        sample.memory_usage_percent = 35.0;
        sample.disk_free_percent = 80.0;
        sample.interactive_workload_active = interactive;
        return sample;
    }
};

void register_test_handler(automindai::DeveloperAgent& agent,
                           int& executions, int& verifications,
                           bool& allow_verification) {
    using namespace automindai;
    const bool registered = agent.register_step_handler(
        "code-quality", "audit",
        [&executions](const DeveloperAgent::StepContext& context,
                      const DeveloperAgent::CancellationProbe& cancelled,
                      const DeveloperAgent::PauseCheckpoint& pause,
                      std::string& artifact, std::string& error) {
            ++executions;
            if ((cancelled && cancelled()) || (pause && !pause())) {
                error = "cancelled before audit";
                return false;
            }
            if (context.step.description != "Run read-only audit" ||
                !context.task.id.starts_with("apsds/")) {
                error = "unexpected audit context";
                return false;
            }
            artifact = "verified-artifact-" + context.goal.proposal.id;
            return true;
        },
        [&verifications, &allow_verification](const DeveloperAgent::StepContext& context,
                                               const std::string& artifact,
                                               const DeveloperAgent::CancellationProbe& cancelled,
                                               const DeveloperAgent::PauseCheckpoint& pause,
                                               std::string& error) {
            ++verifications;
            if ((cancelled && cancelled()) || (pause && !pause())) {
                error = "cancelled during independent QA";
                return false;
            }
            if (!allow_verification || artifact !=
                "verified-artifact-" + context.goal.proposal.id) {
                error = "independent QA rejected artifact";
                return false;
            }
            return true;
        });
    assert(registered);
}

automindai::apsds::Proposal make_proposal(const std::string& id) {
    automindai::apsds::Proposal proposal;
    proposal.id = id;
    proposal.title = "Inspect the codebase";
    proposal.domain = "code-quality";
    proposal.priority = 25;
    proposal.evidence.push_back({"test", "Unit test proposal"});
    proposal.steps.push_back({"audit", "Run read-only audit", false, false, false});
    return proposal;
}
}

int main() {
    using namespace automindai;
    // Tests may run from several worktrees or CI agents at the same time.
    // A fixed shared path lets one process remove another process's journal.
    const auto run_id = std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() /
        ("automindai-developer-agent-test-" + run_id);
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);

    TestTelemetry telemetry;
    ResourceMonitor monitor;
    DeveloperAgent::Config config;
    config.data_directory = root / "state";
    config.planning_policy.allowed_domains = {"code-quality"};

    int executions = 0;
    int verifications = 0;
    bool allow_verification = true;
    DeveloperAgent agent(config, telemetry, monitor);
    register_test_handler(agent, executions, verifications, allow_verification);

    std::string error;
    assert(agent.restore(error));
    assert(agent.submit(make_proposal("developer-agent-test"), error));
    const auto goals = agent.goals();
    assert(goals.size() == 1);
    assert(goals.front().proposal.id == "developer-agent-test");
    assert(goals.front().status == apsds::GoalStatus::Active);

    const auto always_continue = []( ) { return true; };
    assert(agent.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Completed);
    assert(executions == 1);
    assert(verifications == 1);
    assert(agent.goals().front().status == apsds::GoalStatus::Completed);

    const auto caps = DeveloperAgent::capabilities();
    assert(caps.durable_planning);
    assert(caps.typed_task_dispatch);
    assert(caps.read_only_workspace_audit);
    assert(caps.independent_audit_qa);
#if defined(__linux__)
    assert(caps.isolated_process_execution);
#else
    assert(!caps.isolated_process_execution);
#endif
    assert(!caps.source_patching);
    assert(!caps.build_and_test_execution);

    // A verifier rejection must not complete the goal. The durable task is
    // requeued with backoff, then may complete after a fresh independent QA pass.
    assert(agent.submit(make_proposal("developer-agent-retry"), error));
    allow_verification = false;
    assert(agent.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Retried);
    assert(agent.goals().back().status == apsds::GoalStatus::Active);
    allow_verification = true;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    assert(agent.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Completed);
    assert(executions == 3);
    assert(verifications == 3);
    assert(agent.goals().back().status == apsds::GoalStatus::Completed);

    // Recovered goals require their exact trusted handlers to be registered.
    DeveloperAgent recovered(config, telemetry, monitor);
    int recovered_executions = 0;
    int recovered_verifications = 0;
    bool recovered_qa = true;
    register_test_handler(recovered, recovered_executions,
                          recovered_verifications, recovered_qa);
    assert(recovered.restore(error));
    assert(recovered.goals().size() == 2);

    // Exhausted retries produce a durable Blocked goal; recovery must keep
    // the host available rather than failing the entire runtime on that goal.
    DeveloperAgent::Config failing_config = config;
    failing_config.data_directory = root / "failing-state";
    DeveloperAgent failing(failing_config, telemetry, monitor);
    assert(failing.register_step_handler(
        "code-quality", "audit",
        [](const DeveloperAgent::StepContext&, const DeveloperAgent::CancellationProbe&,
           const DeveloperAgent::PauseCheckpoint&, std::string& artifact, std::string&) {
            artifact = "rejected-artifact";
            return true;
        },
        [](const DeveloperAgent::StepContext&, const std::string&,
           const DeveloperAgent::CancellationProbe&, const DeveloperAgent::PauseCheckpoint&,
           std::string& error) {
            error = "deliberate QA rejection";
            return false;
        }));
    assert(failing.restore(error));
    assert(failing.submit(make_proposal("developer-agent-blocked"), error));
    assert(failing.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Retried);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    assert(failing.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Retried);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    assert(failing.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Failed);
    assert(failing.goals().front().status == apsds::GoalStatus::Blocked);

    DeveloperAgent blocked_recovered(failing_config, telemetry, monitor);
    // A blocked goal cannot execute, so recovery must not depend on its
    // old handler still being registered.
    const bool blocked_restore_ok = blocked_recovered.restore(error);
    if (!blocked_restore_ok) std::cerr << "Blocked APSDS recovery failed: " << error << '\n';
    assert(blocked_restore_ok);
    assert(blocked_recovered.goals().front().status == apsds::GoalStatus::Blocked);

    // Scheduler finalization can fail after the planning journal has durably
    // recorded completion. DeveloperAgent must become unavailable until restore.
    DeveloperAgent::Config recovery_config = config;
    recovery_config.data_directory = root / "finalization-recovery";
    DeveloperAgent recovery_agent(recovery_config, telemetry, monitor);
    const auto recovery_database = recovery_config.data_directory / "apsds_tasks.sqlite";
    assert(recovery_agent.register_step_handler(
        "code-quality", "audit",
        [recovery_database](const DeveloperAgent::StepContext&,
                            const DeveloperAgent::CancellationProbe&,
                            const DeveloperAgent::PauseCheckpoint&,
                            std::string& artifact, std::string&) {
            std::error_code failure;
            std::filesystem::remove(recovery_database, failure);
            failure.clear();
            std::filesystem::remove(recovery_database.string() + "-wal", failure);
            failure.clear();
            std::filesystem::remove(recovery_database.string() + "-shm", failure);
            failure.clear();
            std::filesystem::create_directory(recovery_database, failure);
            assert(!failure);
            artifact = "durable-artifact";
            return true;
        },
        [](const DeveloperAgent::StepContext&, const std::string& artifact,
           const DeveloperAgent::CancellationProbe&,
           const DeveloperAgent::PauseCheckpoint&, std::string&) {
            return artifact == "durable-artifact";
        }));
    assert(recovery_agent.restore(error));
    assert(recovery_agent.submit(make_proposal("scheduler-finalization-failure"), error));
    assert(recovery_agent.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::Rejected);
    assert(error.find("reconciliation required") != std::string::npos);
    assert(recovery_agent.goals().front().status == apsds::GoalStatus::Completed);
    assert(!recovery_agent.submit(make_proposal("must-wait-for-restore"), error));
    assert(error.find("must restore") != std::string::npos);
    std::filesystem::remove_all(recovery_database, ec);
    assert(!ec);
    assert(recovery_agent.restore(error));
    assert(recovery_agent.goals().front().status == apsds::GoalStatus::Completed);
    assert(recovery_agent.execute_next(false, {}, always_continue, error) ==
           DeveloperAgent::ExecutionResult::NoTask);

    // A planning-journal write failure during Submit must also invalidate
    // DeveloperAgent readiness, while ordinary validation failures do not.
    DeveloperAgent::Config submit_failure_config = config;
    submit_failure_config.data_directory = root / "submit-persistence-failure";
    DeveloperAgent submit_failure_agent(submit_failure_config, telemetry, monitor);
    int submit_execs = 0;
    int submit_qas = 0;
    bool submit_qa = true;
    register_test_handler(submit_failure_agent, submit_execs, submit_qas, submit_qa);
    assert(submit_failure_agent.restore(error));
    const auto journal_path = submit_failure_config.data_directory / "apsds_journal.log";
    std::filesystem::create_directory(journal_path, ec);
    assert(!ec);
    assert(!submit_failure_agent.submit(make_proposal("journal-write-failure"), error));
    assert(error.find("Cannot open APSDS journal") != std::string::npos);
    assert(!submit_failure_agent.submit(make_proposal("must-wait-after-journal-failure"), error));
    assert(error.find("must restore") != std::string::npos);
    std::filesystem::remove_all(journal_path, ec);
    assert(!ec);
    assert(submit_failure_agent.restore(error));
    assert(submit_failure_agent.goals().empty());
    auto policy_rejected = make_proposal("ordinary-policy-rejection");
    policy_rejected.domain = "not-allowed";
    assert(!submit_failure_agent.submit(std::move(policy_rejected), error));
    assert(submit_failure_agent.submit(make_proposal("valid-after-policy-rejection"), error));

    // No implicit generic handler is allowed for unregistered task types.
    DeveloperAgent unconfigured(config, telemetry, monitor);
    assert(unconfigured.restore(error));
    assert(!unconfigured.submit(make_proposal("unregistered-step"), error));
    assert(error.find("No trusted handler") != std::string::npos);

    std::filesystem::remove_all(root, ec);
    assert(!ec);
    return 0;
}