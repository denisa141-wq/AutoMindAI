#include "learning/apsds_planner.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

#include "test_temp_directory.hpp"
using namespace automind::learning::apsds;

namespace {
Proposal proposal(std::string id = "goal-1", Risk risk = Risk::InternalReversible) {
    Proposal value;
    value.id = std::move(id);
    value.title = "Improve local indexing";
    value.domain = "internal-maintenance";
    value.priority = 50;
    value.resource_units = 1;
    value.risk = risk;
    value.evidence.push_back({"test-suite", "Index latency regression is reproducible"});
    value.steps.push_back({"inspect", "Inspect current index metrics"});
    value.steps.push_back({"optimize", "Apply a reversible index optimization"});
    return value;
}
}

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai_apsds_planner_tests");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    const auto journal = root / "goals.log";
    Policy policy{{"internal-maintenance"}, 5U, 4U};

    PlanningEngine planner(policy, journal);
    std::string error;
    assert(planner.restore(error));
    assert(planner.submit(proposal(), error));
    auto goals = planner.goals();
    assert(goals.size() == 1U);
    assert(goals.front().status == GoalStatus::Active);

    // Ordered steps: the second step cannot be marked complete first.
    assert(!planner.mark_completed("goal-1", "optimize", error));
    assert(planner.mark_completed("goal-1", "inspect", error));
    assert(planner.mark_completed("goal-1", "optimize", error));
    goals = planner.goals();
    assert(goals.front().status == GoalStatus::Completed);

    // Protected steps stay blocked: this planner has no approval bypass. They
    // remain non-completable until a verified owner-signature adapter is wired.
    assert(planner.submit(proposal("goal-2", Risk::External), error));
    goals = planner.goals();
    assert(goals.size() == 2U);
    assert(goals.back().proposal.steps.front().requires_approval);
    assert(!planner.mark_completed("goal-2", "inspect", error));

    assert(planner.submit(proposal("stale-evidence"), error));
    assert(planner.reject_goal("stale-evidence", error));
    goals = planner.goals();
    const auto rejected = std::find_if(goals.begin(), goals.end(), [](const Goal& goal) {
        return goal.proposal.id == "stale-evidence";
    });
    assert(rejected != goals.end() && rejected->status == GoalStatus::Rejected);

    // Restart recovery preserves ordered completion and approval state.
    PlanningEngine restored(policy, journal);
    assert(restored.restore(error));
    goals = restored.goals();
    assert(goals.size() == 3U);
    assert(goals.front().status == GoalStatus::Completed);
    const auto recovered_rejected = std::find_if(goals.begin(), goals.end(), [](const Goal& goal) {
        return goal.proposal.id == "stale-evidence";
    });
    assert(recovered_rejected != goals.end() && recovered_rejected->status == GoalStatus::Rejected);
    const auto restored_external = std::find_if(goals.begin(), goals.end(), [](const Goal& goal) {
        return goal.proposal.id == "goal-2";
    });
    assert(restored_external != goals.end() &&
        !restored_external->proposal.steps.front().approved);
    assert(!restored.mark_completed("goal-2", "inspect", error));

    // Mission-domain and duplicate-goal checks fail closed.
    auto forbidden = proposal("forbidden");
    forbidden.domain = "unrestricted-shell";
    assert(!restored.submit(std::move(forbidden), error));
    assert(!restored.submit(proposal("goal-1"), error));

    // Priority is honored and full identifier limits remain compatible with hashed workspaces.
    auto low_priority = proposal("low-priority");
    low_priority.priority = 10;
    auto high_priority = proposal("high-priority");
    high_priority.priority = 90;
    assert(restored.submit(low_priority, error));
    assert(restored.submit(high_priority, error));
    auto maximum_ids = proposal(std::string(256U, 'g'));
    maximum_ids.steps.front().id = std::string(256U, 's');
    assert(restored.submit(maximum_ids, error));
    goals = restored.goals();
    assert(goals.front().proposal.id == "high-priority");
    assert(goals.front().proposal.priority == 90);
    auto oversized_goal_id = proposal(std::string(257U, 'g'));
    assert(!restored.submit(std::move(oversized_goal_id), error));
    auto oversized_step_id = proposal("oversized-step");
    oversized_step_id.steps.front().id = std::string(257U, 's');
    assert(!restored.submit(std::move(oversized_step_id), error));

    // Corrupt journals are rejected; they are not silently reset.
    {
        std::ofstream out(journal, std::ios::binary | std::ios::trunc);
        out << "UNTRUSTED";
    }
    PlanningEngine corrupt(policy, journal);
    assert(!corrupt.restore(error));

    // Journals are stored only under private, non-symlinked state directories.
    const auto shared_directory = root / "shared-state";
    std::filesystem::create_directories(shared_directory);
#ifndef _WIN32
    std::error_code permissions_error;
    std::filesystem::permissions(shared_directory, std::filesystem::perms::all,
                                  std::filesystem::perm_options::replace, permissions_error);
    assert(!permissions_error);
    const auto private_directory = shared_directory / "apsds-private";
    PlanningEngine private_directory_planner(policy, private_directory / "private.log");
    assert(private_directory_planner.submit(proposal("private-state"), error));
    const auto private_permissions = std::filesystem::status(private_directory).permissions();
    assert((private_permissions & (std::filesystem::perms::group_all |
                                   std::filesystem::perms::others_all)) == std::filesystem::perms::none);
#endif
    PlanningEngine relative_journal(policy, "apsds-relative-journal.log");
    assert(!relative_journal.submit(proposal("relative-path"), error));

    // Symlink journal paths fail closed.
    const auto outside = root / "outside.log";
    {
        std::ofstream out(outside);
        out << "APSDS_STATE_V1 0\n";
    }
    const auto linked = root / "linked.log";
    std::error_code ec;
    std::filesystem::create_symlink(outside, linked, ec);
    if (!ec) {
        PlanningEngine symlinked(policy, linked);
        assert(!symlinked.restore(error));
    }
    const auto dangling = root / "dangling.log";
    std::filesystem::create_symlink(root / "missing-target.log", dangling, ec);
    if (!ec) {
        PlanningEngine dangling_symlink(policy, dangling);
        assert(!dangling_symlink.restore(error));
    }

    std::filesystem::remove_all(root);
    return 0;
}
