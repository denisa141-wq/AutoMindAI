#include "automindai/adaptive_workspace.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <system_error>

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automindai {
namespace {

std::uint64_t percent_of(const std::uint64_t value, const double percent) {
    const long double result = static_cast<long double>(value) *
                               static_cast<long double>(percent) / 100.0L;
    return result >= static_cast<long double>(UINT64_MAX)
        ? UINT64_MAX : static_cast<std::uint64_t>(result);
}

void secure_directory(const std::filesystem::path& path) {
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    struct stat status {};
    if (::lstat(path.c_str(), &status) != 0 || !S_ISDIR(status.st_mode) ||
        S_ISLNK(status.st_mode) || status.st_uid != ::geteuid()) {
        throw std::runtime_error("Adaptive workspace directory is not a real directory owned by this user: " + path.string());
    }
    if ((status.st_mode & 0777) != 0700 && ::chmod(path.c_str(), 0700) != 0) {
        throw std::runtime_error("Cannot secure adaptive workspace directory: " + path.string());
    }
#else
    (void)path;
#endif
}

bool path_is_within(const std::filesystem::path& root,
                    const std::filesystem::path& candidate,
                    const bool allow_equal = false) {
    if (candidate == root) return allow_equal;
    const auto relative = candidate.lexically_relative(root);
    if (relative.empty() || relative.is_absolute()) return false;
    for (const auto& component : relative) {
        if (component == "..") return false;
    }
    return true;
}

bool inspect_entry(const std::filesystem::path& path, bool& exists,
                   std::string& error) {
    std::error_code fs_error;
    const auto status = std::filesystem::symlink_status(path, fs_error);
    if (fs_error == std::errc::no_such_file_or_directory) {
        exists = false;
        return true;
    }
    if (fs_error) {
        error = "Cannot inspect path " + path.string() + ": " + fs_error.message();
        return false;
    }
    exists = std::filesystem::exists(status);
    return true;
}

bool inspect_real_directory(const std::filesystem::path& path,
                            const std::filesystem::path& workspace_root,
                            std::filesystem::path& canonical_path,
                            std::string& error) {
    std::error_code fs_error;
    const auto status = std::filesystem::symlink_status(path, fs_error);
    if (fs_error || std::filesystem::is_symlink(status) ||
        !std::filesystem::is_directory(status)) {
        error = "Directory is missing, a symlink, or not a directory: " + path.string();
        return false;
    }
    canonical_path = std::filesystem::canonical(path, fs_error);
    if (fs_error || !path_is_within(workspace_root, canonical_path, true)) {
        error = "Directory escapes the adaptive workspace: " + path.string();
        return false;
    }
    return true;
}

} // namespace

AdaptiveWorkspace::AdaptiveWorkspace(AdaptiveWorkspaceConfig config)
    : config_(std::move(config)),
      areas_{"knowledge", "experiments", "checkpoints", "builds",
             "test-results", "reports", "cache", "verified",
             "sandbox/in-progress", "sandbox/review",
             "sandbox/rejected", "sandbox/archive"} {
    if (config_.state_directory.empty() ||
        !std::isfinite(config_.reserve_free_percent) ||
        !std::isfinite(config_.max_capacity_percent) ||
        config_.reserve_free_percent < 1.0 ||
        config_.reserve_free_percent >= 90.0 ||
        config_.max_capacity_percent <= 0.0 ||
        config_.max_capacity_percent > 50.0 ||
        config_.minimum_budget_bytes == 0 ||
        config_.maximum_budget_bytes < config_.minimum_budget_bytes) {
        throw std::invalid_argument("Adaptive workspace configuration is invalid");
    }
    root_ = config_.state_directory / "self-development";
}

AdaptiveWorkspaceStatus AdaptiveWorkspace::initialize() {
    std::error_code error;
    std::filesystem::create_directories(config_.state_directory, error);
    if (error) {
        throw std::runtime_error("Cannot create adaptive workspace state directory: " + error.message());
    }
    secure_directory(config_.state_directory);

    const auto state_root = std::filesystem::canonical(config_.state_directory, error);
    if (error) throw std::runtime_error("Cannot canonicalize adaptive workspace state directory: " + error.message());
    const auto absolute_root = state_root / "self-development";
    const auto existing_root_status = std::filesystem::symlink_status(absolute_root, error);
    if (error && error != std::errc::no_such_file_or_directory)
        throw std::runtime_error("Cannot inspect adaptive workspace path: " + error.message());
    if (!error && std::filesystem::exists(existing_root_status) &&
        (std::filesystem::is_symlink(existing_root_status) ||
         !std::filesystem::is_directory(existing_root_status))) {
        throw std::runtime_error("Adaptive workspace path must be a real directory, not a symlink or file");
    }
    error.clear();
    std::filesystem::create_directories(absolute_root, error);
    if (error) throw std::runtime_error("Cannot create adaptive workspace: " + error.message());
    secure_directory(absolute_root);
    root_ = std::filesystem::canonical(absolute_root, error);
    if (error) throw std::runtime_error("Cannot canonicalize adaptive workspace: " + error.message());
    if (root_ != absolute_root)
        throw std::runtime_error("Adaptive workspace escaped its configured state directory");
    secure_directory(root_);

    for (const auto& area : areas_) {
        const auto directory = root_ / area;
        std::filesystem::create_directories(directory, error);
        if (error) throw std::runtime_error("Cannot create adaptive workspace area: " + error.message());
        secure_directory(directory);
    }

    const auto status = refresh();
    const auto manifest = root_ / "workspace-status.txt";
    std::ofstream output(manifest, std::ios::trunc);
    if (!output) throw std::runtime_error("Cannot write adaptive workspace status");
    output << "format=1\n"
           << "policy=adaptive-reserved-space\n"
           << "budget_bytes=" << status.budget_bytes << '\n'
           << "filesystem_capacity_bytes=" << status.filesystem_capacity_bytes << '\n'
           << "filesystem_available_bytes=" << status.filesystem_available_bytes << '\n'
           << "reserved_free_bytes=" << status.reserved_free_bytes << '\n'
           << "current_usage_bytes=" << status.current_usage_bytes << '\n'
           << "remaining_budget_bytes=" << status.remaining_budget_bytes << '\n'
           << "growth_allowed=" << (status.growth_allowed ? "true" : "false") << '\n';
    output.close();
    if (!output) throw std::runtime_error("Cannot finish adaptive workspace status write");
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    if (::chmod(manifest.c_str(), 0600) != 0) {
        throw std::runtime_error("Cannot secure adaptive workspace status file");
    }
#endif
    return status;
}

AdaptiveWorkspaceStatus AdaptiveWorkspace::refresh() const {
    std::error_code error;
    const auto space = std::filesystem::space(root_, error);
    if (error || space.capacity == 0 || space.available > space.capacity) {
        throw std::runtime_error("Cannot measure adaptive workspace filesystem capacity");
    }
    AdaptiveWorkspaceStatus status;
    status.root = root_;
    status.filesystem_capacity_bytes = space.capacity;
    status.filesystem_available_bytes = space.available;
    status.reserved_free_bytes = std::max<std::uint64_t>(
        percent_of(space.capacity, config_.reserve_free_percent),
        config_.minimum_budget_bytes);
    const auto usable = space.available > status.reserved_free_bytes
        ? space.available - status.reserved_free_bytes : 0;
    const auto capacity_limit = percent_of(space.capacity, config_.max_capacity_percent);
    status.budget_bytes = std::min({usable, capacity_limit, config_.maximum_budget_bytes});
    status.growth_allowed = status.budget_bytes >= config_.minimum_budget_bytes;
    if (!status.growth_allowed) status.budget_bytes = 0;

    std::filesystem::recursive_directory_iterator iterator(
        root_, std::filesystem::directory_options::none, error), end;
    if (error) throw std::runtime_error("Cannot inspect adaptive workspace usage");
    for (; iterator != end; iterator.increment(error)) {
        if (error) throw std::runtime_error("Adaptive workspace usage scan failed");
        const auto entry_status = iterator->symlink_status(error);
        if (error || std::filesystem::is_symlink(entry_status)) {
            throw std::runtime_error("Adaptive workspace contains an unsafe or unreadable entry");
        }
        if (std::filesystem::is_regular_file(entry_status)) {
            const auto size = iterator->file_size(error);
            if (error || size > UINT64_MAX - status.current_usage_bytes) {
                throw std::runtime_error("Adaptive workspace usage cannot be measured safely");
            }
            status.current_usage_bytes += size;
        }
    }
    status.remaining_budget_bytes = status.current_usage_bytes < status.budget_bytes
        ? status.budget_bytes - status.current_usage_bytes : 0;
    status.growth_allowed = status.growth_allowed &&
                            status.remaining_budget_bytes >= config_.minimum_budget_bytes;
    return status;
}

bool AdaptiveWorkspace::can_allocate(const std::uint64_t requested_bytes) const {
    const auto status = refresh();
    return status.growth_allowed && requested_bytes != 0 &&
           requested_bytes <= status.remaining_budget_bytes;
}

std::filesystem::path AdaptiveWorkspace::verified_directory() const {
    return root_ / "verified";
}
std::filesystem::path AdaptiveWorkspace::in_progress_directory() const {
    return root_ / "sandbox" / "in-progress";
}
std::filesystem::path AdaptiveWorkspace::review_directory() const {
    return root_ / "sandbox" / "review";
}
std::filesystem::path AdaptiveWorkspace::rejected_directory() const {
    return root_ / "sandbox" / "rejected";
}
std::filesystem::path AdaptiveWorkspace::archive_directory() const {
    return root_ / "sandbox" / "archive";
}

bool AdaptiveWorkspace::promote_verified(
    const std::filesystem::path& relative_artifact,
    const VerificationEvidence& evidence,
    std::string& error) {
    error.clear();
    if (!evidence.build_passed || !evidence.tests_passed ||
        !evidence.independent_review_passed ||
        evidence.source_snapshot_id.empty() ||
        evidence.source_snapshot_id.size() > 128 ||
        !std::all_of(evidence.source_snapshot_id.begin(),
                     evidence.source_snapshot_id.end(),
                     [](const unsigned char ch) {
                         return (ch >= 'a' && ch <= 'z') ||
                                (ch >= 'A' && ch <= 'Z') ||
                                (ch >= '0' && ch <= '9') ||
                                ch == '-' || ch == '_' || ch == '.';
                     })) {
        error = "Promotion denied: build, tests, independent review and snapshot evidence are required";
        return false;
    }
    if (relative_artifact.empty() || relative_artifact.is_absolute() ||
        relative_artifact.has_root_name() || relative_artifact.has_root_directory()) {
        error = "Promotion denied: artifact path must be relative to the in-progress sandbox";
        return false;
    }
    for (const auto& component : relative_artifact) {
        if (component == "." || component == ".." || component.empty()) {
            error = "Promotion denied: artifact path contains traversal components";
            return false;
        }
    }

    std::error_code fs_error;
    const auto workspace_status = std::filesystem::symlink_status(root_, fs_error);
    if (fs_error || std::filesystem::is_symlink(workspace_status) ||
        !std::filesystem::is_directory(workspace_status)) {
        error = "Promotion denied: adaptive workspace root is missing or unsafe";
        return false;
    }
    const auto workspace_root = std::filesystem::canonical(root_, fs_error);
    if (fs_error) {
        error = "Cannot resolve adaptive workspace root: " + fs_error.message();
        return false;
    }
    std::filesystem::path source_root;
    if (!inspect_real_directory(in_progress_directory(), workspace_root, source_root, error)) {
        return false;
    }
    std::filesystem::path verified_root;
    if (!inspect_real_directory(verified_directory(), workspace_root, verified_root, error)) {
        return false;
    }

    auto source = source_root;
    std::filesystem::file_status source_status;
    for (auto component = relative_artifact.begin(); component != relative_artifact.end(); ++component) {
        source /= *component;
        source_status = std::filesystem::symlink_status(source, fs_error);
        if (fs_error || std::filesystem::is_symlink(source_status)) {
            error = "Promotion denied: source path contains a symlink or unreadable entry";
            return false;
        }
        auto next = component;
        ++next;
        if (next != relative_artifact.end() && !std::filesystem::is_directory(source_status)) {
            error = "Promotion denied: source path parent is not a real directory";
            return false;
        }
    }
    if (!std::filesystem::is_regular_file(source_status) &&
        !std::filesystem::is_directory(source_status)) {
        error = "Promotion denied: source artifact is not a regular file or directory";
        return false;
    }
    const auto canonical_source = std::filesystem::canonical(source, fs_error);
    if (fs_error || !path_is_within(source_root, canonical_source)) {
        error = "Promotion denied: source escapes the in-progress sandbox";
        return false;
    }
    if (std::filesystem::is_directory(source_status)) {
        std::filesystem::recursive_directory_iterator iterator(
            canonical_source, std::filesystem::directory_options::none, fs_error), end;
        if (fs_error) {
            error = "Cannot inspect candidate artifact directory: " + fs_error.message();
            return false;
        }
        for (; iterator != end; iterator.increment(fs_error)) {
            if (fs_error || std::filesystem::is_symlink(iterator->symlink_status(fs_error)) ||
                fs_error) {
                error = "Promotion denied: artifact directory contains a symlink or unreadable entry";
                return false;
            }
        }
    }
    const auto relative_check = canonical_source.lexically_relative(source_root);
    if (relative_check.empty() || relative_check.is_absolute() ||
        *relative_check.begin() == "..") {
        error = "Promotion denied: source escapes the in-progress sandbox";
        return false;
    }

    auto destination_parent = verified_root;
    for (const auto& component : relative_artifact.parent_path()) {
        destination_parent /= component;
        bool parent_exists = false;
        if (!inspect_entry(destination_parent, parent_exists, error)) return false;
        if (!parent_exists) {
            fs_error.clear();
            (void)std::filesystem::create_directory(destination_parent, fs_error);
            if (fs_error) {
                error = "Cannot create verified artifact directory: " + fs_error.message();
                return false;
            }
        }
        const auto parent_status = std::filesystem::symlink_status(destination_parent, fs_error);
        if (fs_error || std::filesystem::is_symlink(parent_status) ||
            !std::filesystem::is_directory(parent_status)) {
            error = "Promotion denied: verified destination path contains a symlink or non-directory";
            return false;
        }
        const auto canonical_parent = std::filesystem::canonical(destination_parent, fs_error);
        if (fs_error || !path_is_within(verified_root, canonical_parent, true)) {
            error = "Promotion denied: verified destination directory escapes its root";
            return false;
        }
        try {
            secure_directory(destination_parent);
        } catch (const std::exception& exception) {
            error = exception.what();
            return false;
        }
    }

    const auto destination = destination_parent / relative_artifact.filename();
    bool destination_exists = false;
    if (!inspect_entry(destination, destination_exists, error)) return false;
    const auto evidence_path = destination_parent /
        (destination.filename().string() + ".verification.txt");
    bool evidence_exists = false;
    if (!inspect_entry(evidence_path, evidence_exists, error)) return false;
    if (destination_exists || evidence_exists) {
        error = "Promotion denied: verified artifact or evidence record already exists";
        return false;
    }

    const auto temporary_evidence_path = destination_parent /
        (evidence_path.filename().string() + ".tmp-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    bool temporary_exists = false;
    if (!inspect_entry(temporary_evidence_path, temporary_exists, error)) return false;
    if (temporary_exists) {
        error = "Promotion denied: temporary verification record already exists";
        return false;
    }
    std::ofstream record(temporary_evidence_path,
                         std::ios::out | std::ios::trunc | std::ios::binary);
    if (!record) {
        error = "Cannot create temporary verification record; artifact was not promoted";
        return false;
    }
    record << "format=1\n"
           << "build_passed=true\n"
           << "tests_passed=true\n"
           << "independent_review_passed=true\n"
           << "source_snapshot_id=" << evidence.source_snapshot_id << '\n';
    record.close();
    if (!record) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary_evidence_path, cleanup_error);
        error = "Cannot finish verification record; artifact was not promoted";
        return false;
    }
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    if (::chmod(temporary_evidence_path.c_str(), 0600) != 0) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary_evidence_path, cleanup_error);
        error = "Cannot secure temporary verification record; artifact was not promoted";
        return false;
    }
#endif
    std::filesystem::rename(canonical_source, destination, fs_error);
    if (fs_error) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary_evidence_path, cleanup_error);
        error = "Promotion to verified storage failed: " + fs_error.message();
        return false;
    }
    std::filesystem::rename(temporary_evidence_path, evidence_path, fs_error);
    if (fs_error) {
        std::error_code rollback_error;
        std::filesystem::rename(destination, canonical_source, rollback_error);
        std::error_code cleanup_error;
        std::filesystem::remove(temporary_evidence_path, cleanup_error);
        if (rollback_error) {
            error = "Promotion outcome is indeterminate: artifact remains at " +
                    destination.string() + " without its verification record";
        } else {
            error = "Verification record publication failed; artifact was rolled back: " +
                    fs_error.message();
        }
        return false;
    }
    return true;
}

const std::vector<std::string>& AdaptiveWorkspace::areas() const noexcept {
    return areas_;
}

} // namespace automindai
