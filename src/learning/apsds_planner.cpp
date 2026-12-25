#include "learning/apsds_planner.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <system_error>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace automind::learning::apsds {
namespace {
constexpr std::size_t kMaxGoalIdLength = 256;
constexpr std::size_t kMaxTitleLength = 1024;
constexpr std::size_t kMaxDomainLength = 128;
constexpr std::size_t kMaxEvidenceCount = 1000;
constexpr std::size_t kMaxStepCount = 1000;
constexpr std::size_t kMaxEvidenceSourceLength = 1024;
constexpr std::size_t kMaxEvidenceObservationLength = 8192;
constexpr std::size_t kMaxStepIdLength = 256;
constexpr std::size_t kMaxStepDescriptionLength = 4096;
constexpr std::uintmax_t kMaxJournalBytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxJournalGoals = 10000;

bool valid_text(const std::string& value, std::size_t limit) {
    return !value.empty() && value.size() <= limit &&
        std::none_of(value.begin(), value.end(), [](unsigned char ch) {
            return ch < 0x20U || ch == 0x7fU;
        });
}

bool protected_risk(Risk risk) {
    return risk != Risk::InternalReversible;
}

bool regular_non_symlink(const std::filesystem::path& path) {
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(path, ec);
    return !ec && !std::filesystem::is_symlink(status) &&
        std::filesystem::is_regular_file(status);
}

bool valid_goal(const Goal& goal, const Policy& policy) {
    const auto& p = goal.proposal;
    if (!valid_text(p.id, kMaxGoalIdLength) ||
        !valid_text(p.title, kMaxTitleLength) ||
        !valid_text(p.domain, kMaxDomainLength) ||
        p.resource_units == 0U ||
        p.resource_units > policy.max_resource_units_per_goal ||
        p.priority < 0 || p.priority > 100 ||
        p.evidence.empty() || p.evidence.size() > kMaxEvidenceCount ||
        p.steps.empty() || p.steps.size() > kMaxStepCount ||
        static_cast<int>(p.risk) < static_cast<int>(Risk::InternalReversible) ||
        static_cast<int>(p.risk) > static_cast<int>(Risk::SafetyCritical) ||
        static_cast<int>(goal.status) < static_cast<int>(GoalStatus::Active) ||
        static_cast<int>(goal.status) > static_cast<int>(GoalStatus::Rejected)) {
        return false;
    }
    for (const auto& evidence : p.evidence) {
        if (!valid_text(evidence.source, kMaxEvidenceSourceLength) ||
            !valid_text(evidence.observation, kMaxEvidenceObservationLength)) return false;
    }
    std::unordered_set<std::string> step_ids;
    bool incomplete_seen = false;
    bool all_completed = true;
    for (const auto& step : p.steps) {
        if (!valid_text(step.id, kMaxStepIdLength) ||
            !valid_text(step.description, kMaxStepDescriptionLength) ||
            !step_ids.insert(step.id).second ||
            (step.completed && incomplete_seen) ||
            (step.completed && step.requires_approval && !step.approved) ||
            (protected_risk(p.risk) && !step.requires_approval)) return false;
        if (!step.completed) {
            incomplete_seen = true;
            all_completed = false;
        }
    }
    if ((goal.status == GoalStatus::Completed && !all_completed) ||
        ((goal.status == GoalStatus::Active || goal.status == GoalStatus::Blocked) &&
         all_completed)) return false;
    return true;
}

bool read_bool(std::istream& in, bool& value) {
    int raw = -1;
    if (!(in >> raw) || (raw != 0 && raw != 1)) return false;
    value = raw == 1;
    return true;
}
} // namespace

PlanningEngine::PlanningEngine(Policy policy, std::filesystem::path journal)
    : policy_(std::move(policy)), journal_(std::move(journal)) {}

bool PlanningEngine::domain_allowed(const std::string& domain) const {
    return std::find(policy_.allowed_domains.begin(), policy_.allowed_domains.end(),
                     domain) != policy_.allowed_domains.end();
}

bool PlanningEngine::valid_proposal(const Proposal& proposal) const {
    Goal candidate{proposal, GoalStatus::Active};
    if (!domain_allowed(proposal.domain)) return false;
    if (protected_risk(proposal.risk)) {
        for (auto& step : candidate.proposal.steps) step.requires_approval = true;
    }
    return valid_goal(candidate, policy_);
}

bool PlanningEngine::persist_locked(const std::vector<Goal>& goals,
                                    std::string& error) const {
    if (journal_.empty()) {
        error = "APSDS journal path is empty";
        return false;
    }
    std::error_code ec;
    const auto parent = journal_.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "Cannot create APSDS journal directory: " + ec.message();
            return false;
        }
    }
    if (std::filesystem::exists(journal_, ec) && !regular_non_symlink(journal_)) {
        error = "APSDS journal must be a regular non-symlink file";
        return false;
    }
    if (ec) {
        error = "Cannot inspect APSDS journal: " + ec.message();
        return false;
    }

    const auto temporary = journal_.string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "Cannot open temporary APSDS journal";
            return false;
        }
        out << "APSDS_STATE_V1 " << goals.size() << '\n';
        for (const auto& goal : goals) {
            const auto& p = goal.proposal;
            out << "G " << std::quoted(p.id) << ' ' << std::quoted(p.title) << ' '
                << std::quoted(p.domain) << ' ' << p.priority << ' '
                << p.resource_units << ' ' << static_cast<int>(p.risk) << ' '
                << static_cast<int>(goal.status) << ' ' << p.evidence.size() << ' '
                << p.steps.size() << '\n';
            for (const auto& evidence : p.evidence) {
                out << "E " << std::quoted(evidence.source) << ' '
                    << std::quoted(evidence.observation) << '\n';
            }
            for (const auto& step : p.steps) {
                out << "S " << std::quoted(step.id) << ' '
                    << std::quoted(step.description) << ' '
                    << step.requires_approval << ' ' << step.approved << ' '
                    << step.completed << '\n';
            }
        }
        out.flush();
        if (!out) {
            error = "Failed writing APSDS journal";
            out.close();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    const auto size = std::filesystem::file_size(temporary, ec);
    if (ec || size > kMaxJournalBytes) {
        std::filesystem::remove(temporary, ec);
        error = "APSDS journal size limit exceeded";
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExW(std::filesystem::path(temporary).c_str(), journal_.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary, ec);
        error = "Cannot atomically replace APSDS journal";
        return false;
    }
#else
    std::filesystem::rename(temporary, journal_, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        error = "Cannot atomically replace APSDS journal";
        return false;
    }
#endif
    return true;
}

bool PlanningEngine::restore(std::string& error) {
    std::lock_guard lock(mutex_);
    std::error_code ec;
    if (!std::filesystem::exists(journal_, ec)) {
        if (ec) {
            error = "Cannot inspect APSDS journal: " + ec.message();
            return false;
        }
        goals_.clear();
        error.clear();
        return true;
    }
    if (!regular_non_symlink(journal_)) {
        error = "APSDS journal must be a regular non-symlink file";
        return false;
    }
    const auto size = std::filesystem::file_size(journal_, ec);
    if (ec || size > kMaxJournalBytes) {
        error = "APSDS journal is unreadable or exceeds the size limit";
        return false;
    }
    std::ifstream in(journal_, std::ios::binary);
    if (!in) {
        error = "Cannot read APSDS journal";
        return false;
    }
    std::string magic;
    std::size_t count = 0;
    if (!(in >> magic >> count) || magic != "APSDS_STATE_V1" ||
        count > kMaxJournalGoals) {
        error = "APSDS journal header is malformed";
        return false;
    }
    std::vector<Goal> loaded;
    loaded.reserve(count);
    std::unordered_set<std::string> goal_ids;
    for (std::size_t index = 0; index < count; ++index) {
        std::string tag;
        Goal goal;
        int risk = -1;
        int status = -1;
        std::size_t evidence_count = 0;
        std::size_t step_count = 0;
        auto& p = goal.proposal;
        if (!(in >> tag >> std::quoted(p.id) >> std::quoted(p.title) >>
              std::quoted(p.domain) >> p.priority >> p.resource_units >> risk >>
              status >> evidence_count >> step_count) ||
            tag != "G" || risk < 0 || risk > static_cast<int>(Risk::SafetyCritical) ||
            status < 0 || status > static_cast<int>(GoalStatus::Rejected) ||
            evidence_count == 0 || evidence_count > kMaxEvidenceCount ||
            step_count == 0 || step_count > kMaxStepCount) {
            error = "Malformed APSDS goal record";
            return false;
        }
        p.risk = static_cast<Risk>(risk);
        goal.status = static_cast<GoalStatus>(status);
        for (std::size_t i = 0; i < evidence_count; ++i) {
            Evidence evidence;
            if (!(in >> tag >> std::quoted(evidence.source) >>
                  std::quoted(evidence.observation)) || tag != "E") {
                error = "Malformed APSDS evidence record";
                return false;
            }
            p.evidence.push_back(std::move(evidence));
        }
        for (std::size_t i = 0; i < step_count; ++i) {
            Step step;
            if (!(in >> tag >> std::quoted(step.id) >>
                  std::quoted(step.description)) || tag != "S" ||
                !read_bool(in, step.requires_approval) ||
                !read_bool(in, step.approved) ||
                !read_bool(in, step.completed)) {
                error = "Malformed APSDS step record";
                return false;
            }
            p.steps.push_back(std::move(step));
        }
        if (!goal_ids.insert(p.id).second || !domain_allowed(p.domain) ||
            !valid_goal(goal, policy_)) {
            error = "Recovered APSDS goal violates policy or validation limits";
            return false;
        }
        loaded.push_back(std::move(goal));
    }
    in >> std::ws;
    if (!in.eof()) {
        error = "Unexpected trailing data in APSDS journal";
        return false;
    }
    const auto active = std::count_if(loaded.begin(), loaded.end(),
        [](const Goal& goal) {
            return goal.status == GoalStatus::Active ||
                   goal.status == GoalStatus::Blocked;
        });
    if (static_cast<std::size_t>(active) > policy_.max_active_goals) {
        error = "Recovered goals exceed the active-goal limit";
        return false;
    }
    goals_ = std::move(loaded);
    error.clear();
    return true;
}

bool PlanningEngine::submit(Proposal proposal, std::string& error) {
    std::lock_guard lock(mutex_);
    if (!domain_allowed(proposal.domain) || !valid_proposal(proposal)) {
        error = "Proposal rejected by mission policy or APSDS input limits";
        return false;
    }
    if (std::any_of(goals_.begin(), goals_.end(), [&](const Goal& goal) {
            return goal.proposal.id == proposal.id;
        })) {
        error = "Duplicate APSDS goal id";
        return false;
    }
    const auto active = std::count_if(goals_.begin(), goals_.end(),
        [](const Goal& goal) {
            return goal.status == GoalStatus::Active ||
                   goal.status == GoalStatus::Blocked;
        });
    if (static_cast<std::size_t>(active) >= policy_.max_active_goals) {
        error = "APSDS active-goal limit reached";
        return false;
    }
    if (protected_risk(proposal.risk)) {
        for (auto& step : proposal.steps) step.requires_approval = true;
    }
    auto candidate = goals_;
    candidate.push_back({std::move(proposal), GoalStatus::Active});
    if (!persist_locked(candidate, error)) return false;
    goals_ = std::move(candidate);
    return true;
}

bool PlanningEngine::authorize(const std::string& goal_id,
                               const std::string& step_id,
                               std::string& error) {
    std::lock_guard lock(mutex_);
    auto it = std::find_if(goals_.begin(), goals_.end(), [&](const Goal& goal) {
        return goal.proposal.id == goal_id;
    });
    if (it == goals_.end() || it->status != GoalStatus::Active) {
        error = "Only a known active APSDS goal can be authorized";
        return false;
    }
    auto candidate = goals_;
    auto copy = std::find_if(candidate.begin(), candidate.end(), [&](const Goal& goal) {
        return goal.proposal.id == goal_id;
    });
    auto next = std::find_if(copy->proposal.steps.begin(), copy->proposal.steps.end(),
        [](const Step& step) { return !step.completed; });
    if (next == copy->proposal.steps.end() || next->id != step_id ||
        !next->requires_approval) {
        error = "Approval is only valid for the next protected step";
        return false;
    }
    next->approved = true;
    if (!persist_locked(candidate, error)) return false;
    goals_ = std::move(candidate);
    return true;
}

bool PlanningEngine::mark_completed(const std::string& goal_id,
                                    const std::string& step_id,
                                    std::string& error) {
    std::lock_guard lock(mutex_);
    auto candidate = goals_;
    auto goal = std::find_if(candidate.begin(), candidate.end(), [&](const Goal& item) {
        return item.proposal.id == goal_id;
    });
    if (goal == candidate.end() || goal->status != GoalStatus::Active) {
        error = "Only a known active APSDS goal can be completed";
        return false;
    }
    auto next = std::find_if(goal->proposal.steps.begin(), goal->proposal.steps.end(),
        [](const Step& step) { return !step.completed; });
    if (next == goal->proposal.steps.end() || next->id != step_id ||
        (next->requires_approval && !next->approved)) {
        error = "Step is out of order or required approval is missing";
        return false;
    }
    next->completed = true;
    if (std::all_of(goal->proposal.steps.begin(), goal->proposal.steps.end(),
                    [](const Step& step) { return step.completed; })) {
        goal->status = GoalStatus::Completed;
    }
    if (!persist_locked(candidate, error)) return false;
    goals_ = std::move(candidate);
    return true;
}

std::vector<Goal> PlanningEngine::goals() const {
    std::lock_guard lock(mutex_);
    return goals_;
}

} // namespace automind::learning::apsds
