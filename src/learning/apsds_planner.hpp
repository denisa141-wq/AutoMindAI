#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace automind::learning::apsds {

enum class Risk { InternalReversible, External, Irreversible, SafetyCritical };
enum class GoalStatus { Active, Blocked, Completed, Rejected };

struct Evidence {
    std::string source;
    std::string observation;
};

struct Step {
    std::string id;
    std::string description;
    bool requires_approval{false};
    bool approved{false};
    bool completed{false};
};

struct Proposal {
    std::string id;
    std::string title;
    std::string domain;
    int priority{0};
    unsigned resource_units{1};
    Risk risk{Risk::InternalReversible};
    std::vector<Evidence> evidence;
    std::vector<Step> steps;
};

struct Goal {
    Proposal proposal;
    GoalStatus status{GoalStatus::Active};
};

struct Policy {
    std::vector<std::string> allowed_domains;
    unsigned max_resource_units_per_goal{10};
    std::size_t max_active_goals{3};
};

// Evidence-backed planner only. Execution is delegated to the existing
// BackgroundJobService; this class never launches processes or accesses tools.
class PlanningEngine final {
public:
    PlanningEngine(Policy policy, std::filesystem::path journal);

    [[nodiscard]] bool restore(std::string& error);
    [[nodiscard]] bool submit(Proposal proposal, std::string& error);
    [[nodiscard]] bool authorize(const std::string& goal_id,
                                 const std::string& step_id,
                                 std::string& error);
    [[nodiscard]] bool mark_completed(const std::string& goal_id,
                                      const std::string& step_id,
                                      std::string& error);
    [[nodiscard]] std::vector<Goal> goals() const;

private:
    [[nodiscard]] bool persist_locked(const std::vector<Goal>& goals,
                                      std::string& error) const;
    [[nodiscard]] bool domain_allowed(const std::string& domain) const;
    [[nodiscard]] bool valid_proposal(const Proposal& proposal) const;

    Policy policy_;
    std::filesystem::path journal_;
    mutable std::mutex mutex_;
    std::vector<Goal> goals_;
};

} // namespace automind::learning::apsds
