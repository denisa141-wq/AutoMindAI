#include "learning/apsds_planner.hpp"
#include "security/secure_file_io.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <span>
#include <iomanip>
#include <limits>
#include <system_error>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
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
            step.approved || !step_ids.insert(step.id).second ||
            (step.completed && incomplete_seen) ||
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

bool secure_journal_directory(const std::filesystem::path& directory,
                              std::string& error) {
    std::error_code ec;
    const auto absolute = std::filesystem::absolute(directory, ec).lexically_normal();
    if (ec) {
        error = "Cannot resolve APSDS journal directory";
        return false;
    }
    const auto canonical = std::filesystem::canonical(absolute, ec);
    if (ec || !std::filesystem::is_directory(canonical, ec) || ec) {
        error = "APSDS journal directory is missing or unsafe";
        return false;
    }
#ifndef _WIN32
    // Reject symlinked ancestors as well as a symlink at the final directory.
    if (canonical != absolute) {
        error = "APSDS journal directory path contains a symlink component";
        return false;
    }
#endif
    const auto status = std::filesystem::symlink_status(absolute, ec);
    if (ec || std::filesystem::is_symlink(status) ||
        !std::filesystem::is_directory(status)) {
        error = "APSDS journal directory must be a real directory";
        return false;
    }
    std::error_code temp_error;
    const auto system_temp = std::filesystem::canonical(
        std::filesystem::temp_directory_path(temp_error), temp_error);
    if (temp_error || canonical == canonical.root_path() || canonical == system_temp) {
        error = "APSDS journal must use a dedicated private state directory";
        return false;
    }
    const auto restricted = automind::security::detail::restrict_private_directory(canonical);
    if (!restricted) {
        error = "Cannot restrict APSDS journal directory permissions";
        return false;
    }
    return true;
}

bool read_regular_journal(const std::filesystem::path& path, std::string& contents,
                          std::string& error) {
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "Cannot securely open APSDS journal";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0U) {
        CloseHandle(file);
        error = "APSDS journal must be a regular non-reparse file";
        return false;
    }
    const std::uint64_t size = (static_cast<std::uint64_t>(info.nFileSizeHigh) << 32U) |
                               static_cast<std::uint64_t>(info.nFileSizeLow);
    if (size > kMaxJournalBytes) {
        CloseHandle(file);
        error = "APSDS journal exceeds the size limit";
        return false;
    }
    contents.clear();
    contents.reserve(static_cast<std::size_t>(size));
    char buffer[8192];
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(file, buffer, sizeof(buffer), &read, nullptr)) {
            CloseHandle(file);
            error = "Cannot read APSDS journal";
            return false;
        }
        if (read == 0U) break;
        if (contents.size() + read > kMaxJournalBytes) {
            CloseHandle(file);
            error = "APSDS journal exceeds the size limit";
            return false;
        }
        contents.append(buffer, read);
    }
    CloseHandle(file);
    return true;
#else
    const int descriptor = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK
#ifdef O_CLOEXEC
                                  | O_CLOEXEC
#endif
    );
    if (descriptor < 0) {
        error = "Cannot securely open APSDS journal";
        return false;
    }
    struct stat info{};
    if (::fstat(descriptor, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || static_cast<std::uintmax_t>(info.st_size) > kMaxJournalBytes) {
        (void)::close(descriptor);
        error = "APSDS journal must be a bounded regular non-symlink file";
        return false;
    }
    contents.clear();
    contents.reserve(static_cast<std::size_t>(info.st_size));
    char buffer[8192];
    for (;;) {
        const auto count = ::read(descriptor, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) {
            (void)::close(descriptor);
            error = "Cannot read APSDS journal";
            return false;
        }
        if (count == 0) break;
        if (contents.size() + static_cast<std::size_t>(count) > kMaxJournalBytes) {
            (void)::close(descriptor);
            error = "APSDS journal exceeds the size limit";
            return false;
        }
        contents.append(buffer, static_cast<std::size_t>(count));
    }
    (void)::close(descriptor);
    return true;
#endif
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
    if (!journal_.is_absolute()) {
        error = "APSDS journal path must be absolute";
        return false;
    }
    std::error_code ec;
    const auto existing = std::filesystem::symlink_status(journal_, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        error = "Cannot inspect APSDS journal: " + ec.message();
        return false;
    }
    if (!ec && existing.type() != std::filesystem::file_type::not_found &&
        (std::filesystem::is_symlink(existing) ||
         !std::filesystem::is_regular_file(existing))) {
        error = "APSDS journal must be a regular non-symlink file";
        return false;
    }

    std::ostringstream out;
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
    const std::string serialized = out.str();
    if (serialized.size() > kMaxJournalBytes) {
        error = "APSDS journal size limit exceeded";
        return false;
    }

    if (journal_.filename().empty() || journal_.filename() == "." ||
        journal_.filename() == "..") {
        error = "APSDS journal filename is invalid";
        return false;
    }
    auto directory = journal_.parent_path();
    if (directory.empty()) {
        error = "APSDS journal must be inside an explicit private state directory";
        return false;
    }
    std::filesystem::create_directories(directory, ec);
    if (ec || !secure_journal_directory(directory, error)) {
        if (error.empty()) error = "Cannot create APSDS journal directory: " + ec.message();
        return false;
    }
    const auto stem = journal_.filename().string() + ".apsds";
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(serialized.data()), serialized.size());
    auto temporary = automind::security::detail::write_unique_temporary(
        directory, stem, bytes);
    if (!temporary) {
        error = "Cannot create a unique secure APSDS temporary file";
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.value().c_str(), journal_.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary.value(), ec);
        error = "Cannot atomically replace APSDS journal";
        return false;
    }
#else
    std::filesystem::rename(temporary.value(), journal_, ec);
    if (ec) {
        std::filesystem::remove(temporary.value(), ec);
        error = "Cannot atomically replace APSDS journal";
        return false;
    }
#endif
    return true;
}

bool PlanningEngine::restore(std::string& error) {
    std::lock_guard lock(mutex_);
    if (journal_.empty() || !journal_.is_absolute()) {
        error = "APSDS journal path must be non-empty and absolute";
        return false;
    }
    std::error_code ec;
    const auto journal_status = std::filesystem::symlink_status(journal_, ec);
    if (ec == std::errc::no_such_file_or_directory ||
        (!ec && journal_status.type() == std::filesystem::file_type::not_found)) {
        goals_.clear();
        error.clear();
        return true;
    }
    if (ec) {
        error = "Cannot inspect APSDS journal: " + ec.message();
        return false;
    }
    if (std::filesystem::is_symlink(journal_status) ||
        !std::filesystem::is_regular_file(journal_status)) {
        error = "APSDS journal must be a regular non-symlink file";
        return false;
    }
    const auto directory = journal_.parent_path();
    if (directory.empty() || !secure_journal_directory(directory, error)) return false;
    const auto size = std::filesystem::file_size(journal_, ec);
    if (ec || size > kMaxJournalBytes) {
        error = "APSDS journal is unreadable or exceeds the size limit";
        return false;
    }
    std::string journal_contents;
    if (!read_regular_journal(journal_, journal_contents, error)) return false;
    std::istringstream in(journal_contents);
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
    if (goals_.size() >= kMaxJournalGoals || !domain_allowed(proposal.domain) ||
        !valid_proposal(proposal)) {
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

bool PlanningEngine::reject_goal(const std::string& goal_id,
                                std::string& error) {
    std::lock_guard lock(mutex_);
    auto candidate = goals_;
    auto goal = std::find_if(candidate.begin(), candidate.end(), [&](const Goal& item) {
        return item.proposal.id == goal_id;
    });
    if (goal == candidate.end()) {
        error = "Cannot reject an unknown APSDS goal";
        return false;
    }
    if (goal->status == GoalStatus::Rejected) {
        error.clear();
        return true;
    }
    if (goal->status != GoalStatus::Active) {
        error = "Only an active APSDS goal can be rejected";
        return false;
    }
    goal->status = GoalStatus::Rejected;
    if (!persist_locked(candidate, error)) return false;
    goals_ = std::move(candidate);
    error.clear();
    return true;
}

std::vector<Goal> PlanningEngine::goals() const {
    std::lock_guard lock(mutex_);
    auto ordered = goals_;
    std::stable_sort(ordered.begin(), ordered.end(),
        [](const Goal& left, const Goal& right) {
            return left.proposal.priority > right.proposal.priority;
        });
    return ordered;
}

} // namespace automind::learning::apsds
