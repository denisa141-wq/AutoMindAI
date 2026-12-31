#include "automindai/apsds.hpp"
#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>
#include <vector>
#include <iomanip>
class IdleTelemetry final : public automindai::ResourceTelemetryProvider {
public:
 std::optional<automindai::ResourceTelemetry> sample(bool interactive=false) override {
  automindai::ResourceTelemetry t; t.cpu_usage_percent=10; t.memory_usage_percent=35;
  t.disk_free_percent=80; t.interactive_workload_active=interactive; return t;
 }
};
void verify_completed_planning_step_reconciles_pending_scheduler_task() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_recovery_tests");
 std::filesystem::remove_all(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 {
  automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
  std::string error;
  assert(planning.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="goal-r"; proposal.title="Recovery"; proposal.domain="maintenance";
  proposal.evidence.push_back({"test","recovery boundary"});
  proposal.steps.push_back({"step","recover completed step",false,false,false});
  assert(planning.submit(proposal,error));
  assert(planning.mark_completed("goal-r","step",error));
 }
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/6/goal-r/4/step";
  task.payload=std::string("APSDS1")+"6:goal-r"+"4:step";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
  const auto pending=scheduler.find(task.id);
  assert(pending&&pending->state==automindai::TaskState::Pending);
 }
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 assert(!runtime.dispatch(false));
 {
  automindai::Scheduler recovered(dir/"apsds_tasks.sqlite");
  assert(recovered.load());
  const auto task=recovered.find("apsds/6/goal-r/4/step");
  assert(task&&task->state==automindai::TaskState::Completed);
 }
 std::filesystem::remove_all(dir);
}

void verify_incomplete_step_with_terminal_scheduler_state_fails_closed() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_terminal_conflict");
 std::filesystem::remove_all(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 {
  automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
  std::string error;
  assert(planning.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="goal-conflict"; proposal.title="Terminal conflict"; proposal.domain="maintenance";
  proposal.evidence.push_back({"test","terminal-state recovery"});
  proposal.steps.push_back({"step","incomplete step",false,false,false});
  assert(planning.submit(proposal,error));
 }
 const std::string task_id="apsds/13/goal-conflict/4/step";
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id=task_id;
  task.payload=std::string("APSDS1")+"13:goal-conflict"+"4:step";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
  const auto running=scheduler.take_next();
  assert(running&&running->id==task_id);
  assert(scheduler.complete(task_id));
 }
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(!runtime.restore(error));
 assert(error.find("conflicts")!=std::string::npos);
 std::filesystem::remove_all(dir);
}

void verify_corrupt_journal_is_rejected() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_corrupt_journal");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 {
  std::ofstream out(dir/"apsds_journal.log");
  assert(out);
  out<<"APSDS_GOAL_V1 "<<std::quoted(std::string("bad-goal"))<<' '
     <<std::quoted(std::string("Bad goal"))<<' '
     <<std::quoted(std::string("maintenance"))<<" 101 1 0 0 1 1\n";
  out<<"E "<<std::quoted(std::string("test"))<<' '
     <<std::quoted(std::string("invalid priority"))<<"\n";
  out<<"S "<<std::quoted(std::string("step"))<<' '
     <<std::quoted(std::string("invalid priority step"))<<" 0 0 0\n";
 }
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
 std::string error;
 assert(!planning.restore(error));
 std::filesystem::remove_all(dir);
}


void verify_rejected_goal_cannot_resume_or_dispatch() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_rejected_goal");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 {
  std::ofstream out(dir/"apsds_journal.log");
  assert(out);
  out<<"APSDS_GOAL_V1 "<<std::quoted(std::string("goal-rejected"))<<' '
     <<std::quoted(std::string("Rejected goal"))<<' '
     <<std::quoted(std::string("maintenance"))<<" 10 1 1 3 1 1\n";
  out<<"E "<<std::quoted(std::string("test"))<<' '
     <<std::quoted(std::string("rejected goal safety"))<<"\n";
  out<<"S "<<std::quoted(std::string("step"))<<' '
     <<std::quoted(std::string("must not dispatch"))<<" 1 0 0\n";
 }
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/13/goal-rejected/4/step";
  task.payload=std::string("APSDS1")+"13:goal-rejected"+"4:step";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
 }
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(!runtime.restore(error));
 assert(error.find("Non-active")!=std::string::npos);
 assert(!runtime.dispatch(false));
 automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
 assert(planning.restore(error));
 assert(!planning.authorize("goal-rejected","step",error));
 assert(!planning.mark_completed("goal-rejected","step",error));
 std::filesystem::remove_all(dir);
}

void verify_failed_restore_disables_dispatch() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_restore_fail_closed");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 automindai::apsds::Proposal proposal;
 proposal.id="restore-fail-closed"; proposal.title="Restore fail closed";
 proposal.domain="maintenance";
 proposal.evidence.push_back({"test","restore must disable dispatch"});
 proposal.steps.push_back({"step","must remain pending",false,false,false});
 assert(runtime.submit(proposal,error));
 {
  std::ofstream out(dir/"apsds_journal.log",std::ios::app);
  assert(out);
  out<<"CORRUPT_RECORD\n";
 }
 assert(!runtime.restore(error));
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(dir);
}

void verify_enqueue_failure_requires_restore() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_enqueue_failure");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 const auto database=dir/"apsds_tasks.sqlite";
 std::filesystem::remove(database);
 std::filesystem::remove(database.string()+"-wal");
 std::filesystem::remove(database.string()+"-shm");
 std::filesystem::create_directory(database);
 automindai::apsds::Proposal first;
 first.id="persisted-not-enqueued"; first.title="Persisted but not queued";
 first.domain="maintenance";
 first.evidence.push_back({"test","scheduler persistence failure"});
 first.steps.push_back({"step","retry after restore",false,false,false});
 assert(!runtime.submit(first,error));
 assert(error.find("Failed to enqueue APSDS step") != std::string::npos);

 // The planning journal commit happens before scheduler enqueue. A failed
 // enqueue must therefore leave the goal durable and disable further submits
 // until restore reconciles the journal with the scheduler.
 const auto persisted_before_restore = runtime.planning().goals();
 assert(std::any_of(persisted_before_restore.begin(), persisted_before_restore.end(),
     [](const automindai::apsds::Goal& goal) {
         return goal.proposal.id == "persisted-not-enqueued" &&
                goal.status == automindai::apsds::GoalStatus::Active;
     }));

 std::filesystem::remove_all(database);
 automindai::apsds::Proposal second;
 second.id="must-wait-for-restore"; second.title="Must wait for restore";
 second.domain="maintenance";
 second.evidence.push_back({"test","runtime must fail closed"});
 second.steps.push_back({"step","second goal",false,false,false});
 assert(!runtime.submit(second,error));
 assert(runtime.restore(error));

 const auto recovered_goals = runtime.planning().goals();
 assert(std::any_of(recovered_goals.begin(), recovered_goals.end(),
     [](const automindai::apsds::Goal& goal) {
         return goal.proposal.id == "persisted-not-enqueued" &&
                goal.status == automindai::apsds::GoalStatus::Active;
     }));

 // Restore must reconstruct the missing scheduler task from the durable goal.
 automindai::Scheduler recovered_scheduler(database);
 assert(recovered_scheduler.load());
 const auto recovered_task = recovered_scheduler.find("apsds/22/persisted-not-enqueued/4/step");
 assert(recovered_task && recovered_task->state == automindai::TaskState::Pending);
 assert(runtime.submit(second,error));
 std::filesystem::remove_all(dir);
}

void verify_orphan_scheduler_task_blocks_restore() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_orphan_task");
 std::filesystem::remove_all(dir);
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/4/ghost/4/step";
  task.payload=std::string("APSDS1")+"4:ghost"+"4:step";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
 }
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(!runtime.restore(error));
 assert(error.find("Orphan")!=std::string::npos);
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(dir);
}

void verify_planning_journal_write_failure_disables_runtime() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_journal_write_failure");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 const auto journal=dir/"apsds_journal.log";
 std::filesystem::create_directory(journal);
 automindai::apsds::Proposal proposal;
 proposal.id="journal-write-failure"; proposal.title="Journal write failure";
 proposal.domain="maintenance";
 proposal.evidence.push_back({"test","journal write failure"});
 proposal.steps.push_back({"step","must not dispatch",false,false,false});
 assert(!runtime.submit(proposal,error));
 assert(!runtime.dispatch(false));
 assert(!runtime.submit(proposal,error));
 std::filesystem::remove_all(journal);
 assert(runtime.restore(error));
 assert(runtime.submit(proposal,error));
 std::filesystem::remove_all(dir);
}

void verify_authorization_journal_failure_blocks_runtime_and_orphan_recovery() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_authorization_journal_failure");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 automindai::apsds::Proposal proposal;
 proposal.id="authorization-write-failure"; proposal.title="Authorization write failure";
 proposal.domain="maintenance"; proposal.risk=automindai::apsds::Risk::SafetyCritical;
 proposal.evidence.push_back({"test","authorization journal failure"});
 proposal.steps.push_back({"first","first approved step",true,false,false});
 proposal.steps.push_back({"second","requires owner approval",true,false,false});
 assert(runtime.submit(proposal,error));
 assert(runtime.authorize(proposal.id,"first",error));
 const auto first=runtime.dispatch(false);
 assert(first&&first->id=="apsds/27/authorization-write-failure/5/first");
 assert(runtime.complete(first->id,error));
 const auto journal=dir/"apsds_journal.log";
 std::filesystem::remove(journal);
 std::filesystem::create_directory(journal);
 assert(!runtime.authorize(proposal.id,"second",error));
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(journal);
 assert(!runtime.restore(error));
 assert(error.find("Orphan")!=std::string::npos);
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(dir);
}

void verify_orphan_and_out_of_order_scheduler_tasks_fail_closed() {
 const auto orphan_dir=automindai::test_support::unique_temp_path("automindai_apsds_orphan_task");
 std::filesystem::remove_all(orphan_dir);
 {
  automindai::Scheduler scheduler(orphan_dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/5/ghost/4/step";
  task.payload=std::string("APSDS1")+"5:ghost"+"4:step";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
 }
 {
  IdleTelemetry telemetry;
  automindai::ResourceMonitor monitor;
  automindai::apsds::Policy policy;
  policy.allowed_domains={"maintenance"};
  automindai::apsds::ApsdsRuntime runtime(orphan_dir,telemetry,monitor,policy);
  std::string error;
  assert(!runtime.restore(error));
  assert(error.find("Orphan")!=std::string::npos);
  assert(!runtime.dispatch(false));
 }
 std::filesystem::remove_all(orphan_dir);

 const auto order_dir=automindai::test_support::unique_temp_path("automindai_apsds_out_of_order_task");
 std::filesystem::remove_all(order_dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 {
  automindai::apsds::PlanningEngine planning(policy,order_dir/"apsds_journal.log");
  std::string error;
  assert(planning.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="ordered-goal"; proposal.title="Ordered goal"; proposal.domain="maintenance";
  proposal.evidence.push_back({"test","step order"});
  proposal.steps.push_back({"first","first step",false,false,false});
  proposal.steps.push_back({"second","second step",false,false,false});
  assert(planning.submit(proposal,error));
 }
 {
  automindai::Scheduler scheduler(order_dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/12/ordered-goal/6/second";
  task.payload=std::string("APSDS1")+"12:ordered-goal"+"6:second";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
 }
 {
  IdleTelemetry telemetry;
  automindai::ResourceMonitor monitor;
  automindai::apsds::ApsdsRuntime runtime(order_dir,telemetry,monitor,policy);
  std::string error;
  assert(!runtime.restore(error));
  assert(error.find("non-next")!=std::string::npos);
  assert(!runtime.dispatch(false));
 }
 std::filesystem::remove_all(order_dir);
}

void verify_new_proposals_cannot_preapprove_steps() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_preapproved_proposal");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));

 for (const auto risk : {automindai::apsds::Risk::InternalReversible,
                         automindai::apsds::Risk::SafetyCritical}) {
  automindai::apsds::Proposal proposal;
  proposal.id = risk == automindai::apsds::Risk::InternalReversible
      ? "preapproved-internal" : "preapproved-protected";
  proposal.title = "Proposal must not carry approval";
  proposal.domain = "maintenance";
  proposal.risk = risk;
  proposal.evidence.push_back({"test","approval must come from authorize"});
  proposal.steps.push_back({"step","not pre-approved by proposal",true,true,false});
  error.clear();
  assert(!runtime.submit(proposal,error));
  assert(error.find("pre-approve")!=std::string::npos);
 }
 assert(runtime.planning().goals().empty());
 assert(!runtime.dispatch(false));
 assert(!std::filesystem::exists(dir/"apsds_journal.log"));
 std::filesystem::remove_all(dir);
}

void verify_unapproved_protected_step_cannot_be_scheduled_on_recovery() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_unapproved_step");
 std::filesystem::remove_all(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 {
  automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
  std::string error;
  assert(planning.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="unapproved-goal";
  proposal.title="Protected goal awaiting approval";
  proposal.domain="maintenance";
  proposal.risk=automindai::apsds::Risk::SafetyCritical;
  proposal.evidence.push_back({"test","protected step must not be dispatchable"});
  proposal.steps.push_back({"first","requires explicit approval",false,false,false});
  assert(planning.submit(proposal,error));
 }
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/15/unapproved-goal/5/first";
  task.payload=std::string("APSDS1")+"15:unapproved-goal"+"5:first";
  task.priority=automindai::TaskPriority::Low;
  assert(scheduler.enqueue(task));
 }
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(!runtime.restore(error));
 assert(error.find("Unapproved")!=std::string::npos);
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(dir);
}

void verify_scheduler_priority_must_match_planning_journal() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_priority_mismatch");
 std::filesystem::remove_all(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 {
  automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
  std::string error;
  assert(planning.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="priority-check"; proposal.title="Priority integrity";
  proposal.domain="maintenance"; proposal.priority=0;
  proposal.evidence.push_back({"test","priority must match plan"});
  proposal.steps.push_back({"step","background work",false,false,false});
  assert(planning.submit(proposal,error));
 }
 {
  automindai::Scheduler scheduler(dir/"apsds_tasks.sqlite");
  assert(scheduler.load());
  automindai::ScheduledTask task;
  task.id="apsds/14/priority-check/4/step";
  task.payload=std::string("APSDS1")+"14:priority-check"+"4:step";
  task.priority=automindai::TaskPriority::Normal;
  assert(scheduler.enqueue(task));
 }
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(!runtime.restore(error));
 assert(error.find("priority")!=std::string::npos);
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(dir);
}

void verify_non_boolean_journal_flags_are_rejected() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_invalid_flags");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 {
  std::ofstream out(dir/"apsds_journal.log");
  assert(out);
  out<<"APSDS_GOAL_V1 "<<std::quoted(std::string("bad-bool"))<<' '
     <<std::quoted(std::string("Bad boolean"))<<' '
     <<std::quoted(std::string("maintenance"))<<" 10 1 0 0 1 1\n";
  out<<"E "<<std::quoted(std::string("test"))<<' '
     <<std::quoted(std::string("strict boolean parsing"))<<"\n";
  out<<"S "<<std::quoted(std::string("step"))<<' '
     <<std::quoted(std::string("invalid boolean"))<<" 2 0 0\n";
 }
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::PlanningEngine planning(policy,dir/"apsds_journal.log");
 std::string error;
 assert(!planning.restore(error));
 std::filesystem::remove_all(dir);
}

void verify_proposal_rejects_journal_control_characters() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_control_characters");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 const auto journal=dir/"apsds_journal.log";
 automindai::apsds::PlanningEngine planning(policy,journal);
 automindai::apsds::Proposal proposal;
 proposal.id="control-goal";
 proposal.title="Invalid\nTitle";
 proposal.domain="maintenance";
 proposal.priority=10;
 proposal.resource_units=1;
 proposal.evidence.push_back({"test","valid evidence"});
 proposal.steps.push_back({"step","valid description",false,false,false});
 std::string error;
 assert(!planning.submit(proposal,error));
 assert(!std::filesystem::exists(journal));

 proposal.title="Valid title";
 proposal.steps.front().description=std::string("bad\0description",15);
 assert(!planning.submit(proposal,error));
 assert(!std::filesystem::exists(journal));
 {
  std::ofstream corrupt(journal,std::ios::binary);
  assert(corrupt);
  std::string invalid_title="Bad";
  invalid_title.push_back(static_cast<char>(10));
  invalid_title+="Title";
  corrupt<<"APSDS_GOAL_V1 "<<std::quoted(std::string("bad-journal"))<<' '
         <<std::quoted(invalid_title)<<' '
         <<std::quoted(std::string("maintenance"))<<" 10 1 0 "
         <<static_cast<int>(automindai::apsds::GoalStatus::Active)<<" 1 1";
  corrupt.put(static_cast<char>(10));
  corrupt<<"E "<<std::quoted(std::string("test"))<<' '
         <<std::quoted(std::string("invalid control character"));
  corrupt.put(static_cast<char>(10));
  corrupt<<"S "<<std::quoted(std::string("step"))<<' '
         <<std::quoted(std::string("valid step"))<<" 0 0 0";
  corrupt.put(static_cast<char>(10));
 }
 automindai::apsds::PlanningEngine recovered(policy,journal);
 error.clear();
 assert(!recovered.restore(error));
 assert(error.find("input limits")!=std::string::npos);
 std::filesystem::remove_all(dir);
}

void verify_apsds_journal_goal_count_is_bounded() {
 constexpr std::size_t max_journal_goals=10000;
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_journal_goal_count");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 const auto journal=dir/"apsds_journal.log";
 {
  std::ofstream out(journal,std::ios::binary);
  assert(out);
  for(std::size_t index=0;index<=max_journal_goals;++index){
   const auto id="rejected-"+std::to_string(index);
   out<<"APSDS_GOAL_V1 "<<std::quoted(id)<<' '
      <<std::quoted(std::string("Rejected goal"))<<' '
      <<std::quoted(std::string("maintenance"))<<" 10 1 0 "
      <<static_cast<int>(automindai::apsds::GoalStatus::Rejected)<<" 1 1\n";
   out<<"E "<<std::quoted(std::string("test"))<<' '
      <<std::quoted(std::string("goal count bound"))<<"\n";
   out<<"S "<<std::quoted(std::string("step"))<<' '
      <<std::quoted(std::string("inactive step"))<<" 0 0 0\n";
  }
 }
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::PlanningEngine planning(policy,journal);
 std::string error;
 assert(!planning.restore(error));
 assert(error.find("goal count limit")!=std::string::npos);
 std::filesystem::remove_all(dir);
}

void verify_apsds_journal_size_is_bounded() {
 constexpr std::uintmax_t max_journal_bytes=64ULL*1024ULL*1024ULL;
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_journal_size");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 const auto journal=dir/"apsds_journal.log";
 {
  std::ofstream out(journal,std::ios::binary);
  assert(out);
 }
 std::filesystem::resize_file(journal,max_journal_bytes+1);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::PlanningEngine reader(policy,journal);
 std::string error;
 assert(!reader.restore(error));
 assert(error.find("size limit")!=std::string::npos);

 std::filesystem::resize_file(journal,max_journal_bytes-1);
 automindai::apsds::PlanningEngine writer(policy,journal);
 automindai::apsds::Proposal proposal;
 proposal.id="bounded-goal";
 proposal.title="Bounded journal";
 proposal.domain="maintenance";
 proposal.priority=10;
 proposal.resource_units=1;
 proposal.evidence.push_back({"test","valid evidence"});
 proposal.steps.push_back({"step","valid description",false,false,false});
 error.clear();
 assert(!writer.submit(proposal,error));
 assert(error.find("size limit")!=std::string::npos);
 std::filesystem::remove_all(dir);
}

void verify_generated_scheduler_task_id_limit_is_enforced() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_task_id_limit");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));

 automindai::apsds::Proposal boundary;
 boundary.id=std::string(120,'g');
 boundary.title="Maximum valid generated task ID";
 boundary.domain="maintenance";
 boundary.evidence.push_back({"test","scheduler task ID boundary"});
 boundary.steps.push_back({std::string(121,'s'),"boundary step",false,false,false});
 assert(runtime.submit(boundary,error));
 const auto task=runtime.dispatch(false);
 assert(task);
 assert(task->id.size()==256);

 automindai::apsds::Proposal oversized;
 oversized.id=std::string(121,'g');
 oversized.title="Generated task ID exceeds scheduler limit";
 oversized.domain="maintenance";
 oversized.evidence.push_back({"test","reject before journal persistence"});
 oversized.steps.push_back({std::string(121,'s'),"oversized step",false,false,false});
 const auto journal=dir/"apsds_journal.log";
 const auto size_before=std::filesystem::file_size(journal);
 assert(!runtime.submit(oversized,error));
 assert(error.find("task ID limit")!=std::string::npos);
 assert(std::filesystem::file_size(journal)==size_before);
 std::filesystem::remove_all(dir);
}
void verify_apsds_journal_symlinks_are_rejected() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_journal_symlink");
 std::filesystem::remove_all(dir);
 std::filesystem::create_directories(dir);
 const auto outside=dir/"outside.log";
 const auto journal=dir/"apsds_journal.log";
 {
  std::ofstream out(outside,std::ios::binary);
  assert(out);
 }
 std::error_code ec;
 std::filesystem::create_symlink(outside,journal,ec);
 if (!ec) {
  automindai::apsds::Policy policy;
  policy.allowed_domains={"maintenance"};
  automindai::apsds::PlanningEngine reader(policy,journal);
  std::string error;
  assert(!reader.restore(error));
  assert(!error.empty());

  automindai::apsds::Proposal proposal;
  proposal.id="symlink-goal";
  proposal.title="Reject journal symlink";
  proposal.domain="maintenance";
  proposal.evidence.push_back({"test","journal path must not follow symlinks"});
  proposal.steps.push_back({"step","must not write outside",false,false,false});
  error.clear();
  assert(!reader.submit(proposal,error));
  assert(!error.empty());
  assert(std::filesystem::file_size(outside)==0U);
 }
 std::filesystem::remove_all(dir);
}

void verify_concurrent_apsds_journal_writers_are_serialized() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_journal_concurrent");
 std::filesystem::remove_all(dir);
 const auto journal=dir/"apsds_journal.log";
 constexpr int thread_count=4;
 constexpr int goals_per_thread=16;
 std::vector<std::thread> writers;
 for (int thread_index=0;thread_index<thread_count;++thread_index) {
  writers.emplace_back([&,thread_index] {
   automindai::apsds::Policy policy;
   policy.allowed_domains={"maintenance"};
   policy.max_active_goals=thread_count*goals_per_thread;
   automindai::apsds::PlanningEngine writer(policy,journal);
   for (int goal_index=0;goal_index<goals_per_thread;++goal_index) {
    automindai::apsds::Proposal proposal;
    proposal.id="parallel-"+std::to_string(thread_index)+"-"+std::to_string(goal_index);
    proposal.title="Concurrent journal append";
    proposal.domain="maintenance";
    proposal.evidence.push_back({"test","serialize complete journal records"});
    proposal.steps.push_back({"step","persist complete record",false,false,false});
    std::string error;
    assert(writer.submit(std::move(proposal),error));
   }
  });
 }
 for (auto& writer : writers) writer.join();
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 policy.max_active_goals=thread_count*goals_per_thread;
 automindai::apsds::PlanningEngine reader(policy,journal);
 std::string error;
 assert(reader.restore(error));
 assert(reader.goals().size()==static_cast<std::size_t>(thread_count*goals_per_thread));
 std::filesystem::remove_all(dir);
}

void verify_running_apsds_task_is_requeued_after_process_restart() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_running_crash_recovery");
 std::filesystem::remove_all(dir);
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 const std::string expected_id="apsds/19/crash-recovery-goal/4/step";
 {
  IdleTelemetry telemetry;
  automindai::ResourceMonitor monitor;
  automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
  std::string error;
  assert(runtime.restore(error));
  automindai::apsds::Proposal proposal;
  proposal.id="crash-recovery-goal";
  proposal.title="Recover interrupted APSDS execution";
  proposal.domain="maintenance";
  proposal.evidence.push_back({"test","process exits after durable dispatch"});
  proposal.steps.push_back({"step","replay the interrupted step",false,false,false});
  assert(runtime.submit(proposal,error));
  const auto running=runtime.dispatch(false);
  assert(running && running->id==expected_id);
  assert(running->state==automindai::TaskState::Running);
  assert(running->attempts==1);
  // Destroying the runtime simulates process loss before the handler completes.
 }
 {
  IdleTelemetry telemetry;
  automindai::ResourceMonitor monitor;
  automindai::apsds::ApsdsRuntime recovered(dir,telemetry,monitor,policy);
  std::string error;
  assert(recovered.restore(error));
  const auto replayed=recovered.dispatch(false);
  assert(replayed && replayed->id==expected_id);
  assert(replayed->state==automindai::TaskState::Running);
  assert(replayed->attempts==2);
  assert(recovered.complete(replayed->id,error));
  assert(!recovered.complete(replayed->id,error));
  const auto goals=recovered.planning().goals();
  assert(goals.size()==1);
  assert(goals.front().status==automindai::apsds::GoalStatus::Completed);
 }
 std::filesystem::remove_all(dir);
}

void verify_scheduler_completion_failure_recovers_in_same_runtime() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_same_runtime_recovery");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));
 automindai::apsds::Proposal proposal;
 proposal.id="same-runtime-recovery";
 proposal.title="Recover scheduler finalization";
 proposal.domain="maintenance";
 proposal.evidence.push_back({"test","planning commit succeeds while scheduler persistence fails"});
 proposal.steps.push_back({"step","complete then reconcile",false,false,false});
 assert(runtime.submit(proposal,error));
 const auto dispatched=runtime.dispatch(false);
 assert(dispatched && dispatched->state==automindai::TaskState::Running);
 const auto database=dir/"apsds_tasks.sqlite";
 std::filesystem::remove(database);
 std::filesystem::remove(database.string()+"-wal");
 std::filesystem::remove(database.string()+"-shm");
 std::filesystem::create_directory(database);
 assert(!runtime.complete(dispatched->id,error));
 assert(error.find("reconciliation required")!=std::string::npos);
 const auto committed_goals=runtime.planning().goals();
 assert(committed_goals.size()==1);
 assert(committed_goals.front().status==automindai::apsds::GoalStatus::Completed);
 const auto scheduler_task_before=runtime.dispatch(false);
 assert(!scheduler_task_before);
 // A failed reconciliation must retain the recovery marker and keep dispatch disabled.
 assert(!runtime.restore(error));
 assert(error.find("Failed reconciling completed APSDS step")!=std::string::npos);
 assert(!runtime.dispatch(false));
 std::filesystem::remove_all(database);
 assert(runtime.restore(error));
 assert(!runtime.dispatch(false));
 const auto goals=runtime.planning().goals();
 assert(goals.size()==1);
 assert(goals.front().status==automindai::apsds::GoalStatus::Completed);
 automindai::Scheduler recovered(database);
 assert(recovered.load());
 const auto reconciled=recovered.find(dispatched->id);
 assert(reconciled && reconciled->state==automindai::TaskState::Completed);
 std::filesystem::remove_all(dir);
}

void verify_apsds_can_share_host_scheduler_and_dispatcher() {
 const auto dir = automindai::test_support::unique_temp_path("automindai_apsds_shared_runtime");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::Scheduler host_scheduler(dir / "scheduler.sqlite");
 automindai::ScheduledTask unrelated;
 unrelated.id = "diagnostics.ping/unrelated";
 unrelated.payload = "ping";
 assert(host_scheduler.enqueue(unrelated));
 assert(host_scheduler.save());
 automindai::ResourceAwareScheduler host_dispatcher(host_scheduler, telemetry, monitor);
 automindai::apsds::Policy policy;
 policy.allowed_domains = {"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir, host_scheduler, host_dispatcher, policy);
 std::string error;
 assert(host_scheduler.load());
 assert(runtime.restore(error));
 automindai::apsds::Proposal proposal;
 proposal.id = "shared-goal";
 proposal.title = "Use host queue";
 proposal.domain = "maintenance";
 proposal.evidence.push_back({"test", "APSDS must share the RuntimeHost queue"});
 proposal.steps.push_back({"inspect", "Read-only inspection", false, false, false});
 assert(runtime.submit(proposal, error));
 const auto unrelated_dispatch = host_scheduler.take_next();
 assert(unrelated_dispatch && unrelated_dispatch->id == unrelated.id);
 assert(host_scheduler.complete(unrelated_dispatch->id));
 const auto host_visible = host_scheduler.find("apsds/11/shared-goal/7/inspect");
 assert(host_visible && host_visible->state == automindai::TaskState::Pending);
 const auto dispatched = host_dispatcher.take_next(false);
 assert(dispatched && dispatched->id == host_visible->id);
 assert(runtime.complete(dispatched->id, error));
 assert(runtime.planning().goals().front().status == automindai::apsds::GoalStatus::Completed);
 std::filesystem::remove_all(dir);
}

void verify_blocked_goal_cancels_pending_task_and_recovers() {
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_blocked_goal_recovery");
 std::filesystem::remove_all(dir);
 IdleTelemetry telemetry;
 automindai::ResourceMonitor monitor;
 automindai::apsds::Policy policy;
 policy.allowed_domains={"maintenance"};
 automindai::apsds::ApsdsRuntime runtime(dir,telemetry,monitor,policy);
 std::string error;
 assert(runtime.restore(error));

 automindai::apsds::Proposal proposal;
 proposal.id="blocked-goal";
 proposal.title="Block pending work";
 proposal.domain="maintenance";
 proposal.evidence.push_back({"test","blocked goal scheduler reconciliation"});
 proposal.steps.push_back({"step","must not execute after block",false,false,false});
 assert(runtime.submit(proposal,error));

 const std::string task_id="apsds/12/blocked-goal/4/step";
 assert(runtime.block_goal("blocked-goal",error));
 const auto goals=runtime.planning().goals();
 assert(goals.size()==1);
 assert(goals.front().status==automindai::apsds::GoalStatus::Blocked);

 {
  automindai::Scheduler persisted(dir/"apsds_tasks.sqlite");
  assert(persisted.load());
  const auto task=persisted.find(task_id);
  assert(task && task->state==automindai::TaskState::Cancelled);
 }

 assert(runtime.restore(error));
 assert(!runtime.dispatch(false));

 automindai::apsds::Proposal active_proposal;
 active_proposal.id="active-goal";
 active_proposal.title="Do not interrupt active handler";
 active_proposal.domain="maintenance";
 active_proposal.evidence.push_back({"test","active handler block guard"});
 active_proposal.steps.push_back({"inspect","finish before blocking",false,false,false});
 assert(runtime.submit(active_proposal,error));
 const auto active_task=runtime.dispatch(false);
 assert(active_task && active_task->state==automindai::TaskState::Running);
 assert(!runtime.block_goal("active-goal",error));
 assert(error.find("handlers is active")!=std::string::npos);
 assert(runtime.planning().goals().back().status==automindai::apsds::GoalStatus::Active);
 assert(runtime.complete(active_task->id,error));

 std::filesystem::remove_all(dir);
}

int main(){
 verify_blocked_goal_cancels_pending_task_and_recovers();
 verify_running_apsds_task_is_requeued_after_process_restart();
 verify_scheduler_completion_failure_recovers_in_same_runtime();
 verify_apsds_can_share_host_scheduler_and_dispatcher();
 verify_concurrent_apsds_journal_writers_are_serialized();
 verify_apsds_journal_symlinks_are_rejected();
 verify_generated_scheduler_task_id_limit_is_enforced();
 verify_proposal_rejects_journal_control_characters();
 verify_apsds_journal_size_is_bounded();
 verify_apsds_journal_goal_count_is_bounded();
 verify_non_boolean_journal_flags_are_rejected();
 verify_new_proposals_cannot_preapprove_steps();
 verify_unapproved_protected_step_cannot_be_scheduled_on_recovery();
 verify_scheduler_priority_must_match_planning_journal();
 verify_orphan_scheduler_task_blocks_restore();
 verify_planning_journal_write_failure_disables_runtime();
 verify_authorization_journal_failure_blocks_runtime_and_orphan_recovery();
 verify_orphan_and_out_of_order_scheduler_tasks_fail_closed();
 verify_failed_restore_disables_dispatch();
 verify_enqueue_failure_requires_restore();
 verify_rejected_goal_cannot_resume_or_dispatch();
 verify_completed_planning_step_reconciles_pending_scheduler_task();
 verify_incomplete_step_with_terminal_scheduler_state_fails_closed();
 verify_corrupt_journal_is_rejected();
 using namespace automindai::apsds;
 const auto dir=automindai::test_support::unique_temp_path("automindai_apsds_tests");
 std::filesystem::remove_all(dir); IdleTelemetry telemetry; automindai::ResourceMonitor monitor;
 Policy policy; policy.allowed_domains={"maintenance","research"};
 ApsdsRuntime runtime(dir,telemetry,monitor,policy); std::string error;
 assert(runtime.restore(error));
 Proposal invalid; invalid.id="no-evidence"; invalid.title="Invalid"; invalid.domain="research";
 invalid.steps.push_back({"s1","inspect",false,false,false}); assert(!runtime.submit(invalid,error));
 Proposal invalid_risk; invalid_risk.id="invalid-risk"; invalid_risk.title="Invalid risk";
 invalid_risk.domain="research"; invalid_risk.risk=static_cast<Risk>(99);
 invalid_risk.evidence.push_back({"test","risk enum validation"});
 invalid_risk.steps.push_back({"s1","inspect",false,false,false});
 assert(!runtime.submit(invalid_risk,error));
 Proposal oversized; oversized.id="oversized"; oversized.title="Oversized";
 oversized.domain="research"; oversized.evidence.push_back({"test",std::string(8193,'x')});
 oversized.steps.push_back({"s1","inspect",false,false,false});
 assert(!runtime.submit(oversized,error));
 Proposal too_many_steps; too_many_steps.id="too-many"; too_many_steps.title="Too many steps";
 too_many_steps.domain="research"; too_many_steps.evidence.push_back({"test","step limit"});
 for(std::size_t i=0;i<1001;++i) too_many_steps.steps.push_back(
     {"step-"+std::to_string(i),"bounded step",false,false,false});
 assert(!runtime.submit(too_many_steps,error));
 Proposal p; p.id="goal-1"; p.title="Review scheduler"; p.domain="maintenance"; p.priority=25;
 p.evidence.push_back({"ci","CI found an integration opportunity"});
 p.steps.push_back({"inspect","Inspect scheduler",false,false,false});
 p.steps.push_back({"change","Apply approved change",true,false,false});
 assert(runtime.submit(p,error));
 const std::string first_task_id="apsds/6/goal-1/7/inspect";
 assert(!runtime.complete(first_task_id,error));
 assert(runtime.planning().goals().front().status==GoalStatus::Active);
 const auto first=runtime.dispatch(false); assert(first); assert(first->priority==automindai::TaskPriority::Low);
 assert(runtime.complete(first->id,error)); assert(!runtime.dispatch(false));
 assert(runtime.authorize("goal-1","change",error));
 const auto second=runtime.dispatch(false); assert(second); assert(runtime.complete(second->id,error));
 const auto goals=runtime.planning().goals(); assert(goals.size()==1);
 assert(goals.front().status==GoalStatus::Completed);
 std::filesystem::remove_all(dir); return 0;
}