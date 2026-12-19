#pragma once

#include "learning/learning_control.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace automind::learning {

struct SandboxUsage {
    std::uint64_t used_bytes{0U};
    std::uint64_t file_count{0U};
    bool complete{true};
    std::string error;
};

struct SandboxDecision {
    bool allowed{false};
    std::uint64_t used_bytes{0U};
    std::uint64_t quota_bytes{0U};
    std::string reason;
};

// Filesystem workspace manager only. It does not execute code or claim OS-level
// process/network isolation; callers must keep untrusted execution disabled.
class SandboxManager final {
public:
    explicit SandboxManager(std::filesystem::path root,
                            SandboxQuota quota = {})
        : root_(std::move(root)), quota_policy_(quota) {}

    [[nodiscard]] bool initialize(std::string* error = nullptr) const {
        std::error_code ec;
        std::filesystem::create_directories(root_, ec);
        if (ec) {
            if (error) *error = "Cannot create sandbox root: " + ec.message();
            return false;
        }
        const auto status = std::filesystem::symlink_status(root_, ec);
        if (ec || std::filesystem::is_symlink(status) ||
            !std::filesystem::is_directory(status)) {
            if (error) *error = "Sandbox root must be a real directory, not a symlink";
            return false;
        }
        const auto canonical = std::filesystem::canonical(root_, ec);
        if (ec) {
            if (error) *error = "Cannot canonicalize sandbox root: " + ec.message();
            return false;
        }
        root_ = canonical;
        return true;
    }

    [[nodiscard]] std::optional<std::filesystem::path> create_workspace(
        const std::string& task_id, std::string* error = nullptr) const {
        if (task_id.empty() || task_id.size() > 80U) {
            if (error) *error = "Task ID length is invalid";
            return std::nullopt;
        }
        for (const unsigned char ch : task_id) {
            const bool valid = (ch >= 'a' && ch <= 'z') ||
                (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                ch == '-' || ch == '_';
            if (!valid) {
                if (error) *error = "Task ID contains unsupported characters";
                return std::nullopt;
            }
        }
        if (!initialize(error)) return std::nullopt;

        const auto candidate = root_ / task_id;
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec)) {
            if (error) *error = "Workspace already exists";
            return std::nullopt;
        }
        if (ec) {
            if (error) *error = "Cannot inspect workspace path: " + ec.message();
            return std::nullopt;
        }
        std::filesystem::create_directory(candidate, ec);
        if (ec) {
            if (error) *error = "Cannot create workspace: " + ec.message();
            return std::nullopt;
        }
        const auto resolved = std::filesystem::canonical(candidate, ec);
        if (ec || !is_within_root(resolved)) {
            std::filesystem::remove(candidate, ec);
            if (error) *error = "Created workspace escaped the sandbox root";
            return std::nullopt;
        }
        return resolved;
    }

    // Resolves an existing or not-yet-created relative path without allowing
    // absolute paths, traversal, or symlink escapes.
    [[nodiscard]] std::optional<std::filesystem::path> resolve(
        const std::filesystem::path& relative, std::string* error = nullptr) const {
        if (relative.empty() || relative.is_absolute() || relative.has_root_name()) {
            if (error) *error = "Sandbox path must be non-empty and relative";
            return std::nullopt;
        }
        for (const auto& component : relative) {
            if (component == ".." || component == ".") {
                if (error) *error = "Sandbox path traversal is not allowed";
                return std::nullopt;
            }
        }
        if (!initialize(error)) return std::nullopt;
        std::error_code ec;
        const auto resolved = std::filesystem::weakly_canonical(root_ / relative, ec);
        if (ec || !is_within_root(resolved)) {
            if (error) *error = "Sandbox path resolves outside the allowed root";
            return std::nullopt;
        }
        return resolved;
    }

    [[nodiscard]] SandboxUsage usage() const {
        SandboxUsage result;
        std::string init_error;
        if (!initialize(&init_error)) {
            result.complete = false;
            result.error = std::move(init_error);
            return result;
        }
        std::error_code ec;
        std::filesystem::recursive_directory_iterator it(
            root_, std::filesystem::directory_options::skip_permission_denied, ec);
        const std::filesystem::recursive_directory_iterator end;
        if (ec) {
            result.complete = false;
            result.error = "Cannot enumerate sandbox: " + ec.message();
            return result;
        }
        for (; it != end; it.increment(ec)) {
            if (ec) {
                result.complete = false;
                result.error = "Sandbox scan incomplete: " + ec.message();
                ec.clear();
                continue;
            }
            const auto status = it->symlink_status(ec);
            if (ec) {
                result.complete = false;
                result.error = "Cannot inspect sandbox entry: " + ec.message();
                ec.clear();
                continue;
            }
            if (std::filesystem::is_symlink(status)) {
                if (it->is_directory(ec)) it.disable_recursion_pending();
                ec.clear();
                continue;
            }
            if (std::filesystem::is_regular_file(status)) {
                const auto size = it->file_size(ec);
                if (ec) {
                    result.complete = false;
                    result.error = "Cannot read sandbox file size: " + ec.message();
                    ec.clear();
                    continue;
                }
                if (size > UINT64_MAX - result.used_bytes) {
                    result.complete = false;
                    result.error = "Sandbox usage counter overflow";
                    return result;
                }
                result.used_bytes += static_cast<std::uint64_t>(size);
                ++result.file_count;
            }
        }
        return result;
    }

    [[nodiscard]] SandboxDecision may_allocate(std::uint64_t additional_bytes) const {
        const auto current = usage();
        if (!current.complete) return {false, current.used_bytes, 0U, current.error};
        constexpr std::uint64_t mib = 1024U * 1024U;
        const auto current_quota_mib = quota_policy_.config().initial_mib;
        auto quota_mib = current_quota_mib;
        if (additional_bytes > UINT64_MAX - current.used_bytes) {
            return {false, current.used_bytes, 0U, "Requested allocation overflows the size counter"};
        }
        const auto required_bytes = current.used_bytes + additional_bytes;
        if (required_bytes > current_quota_mib * mib) {
            const auto requested_mib = required_bytes / mib +
                (required_bytes % mib == 0U ? 0U : 1U);
            if (!quota_policy_.can_grow_to(requested_mib, free_disk_mib())) {
                return {false, current.used_bytes, current_quota_mib * mib,
                        "Sandbox quota cannot grow without consuming reserved disk space"};
            }
            quota_mib = requested_mib;
        }
        const auto quota_bytes = quota_mib > UINT64_MAX / mib
            ? UINT64_MAX : quota_mib * mib;
        if (required_bytes > quota_bytes) {
            return {false, current.used_bytes, quota_bytes,
                    "Sandbox quota would be exceeded"};
        }
        const auto free_bytes = free_disk_bytes();
        const auto reserve_bytes = quota_policy_.config().free_space_reserve_mib * mib;
        if (free_bytes < reserve_bytes ||
            additional_bytes > free_bytes - reserve_bytes) {
            return {false, current.used_bytes, quota_bytes,
                    "Allocation would consume the reserved free disk space"};
        }
        return {true, current.used_bytes, quota_bytes, {}};
    }

    [[nodiscard]] const std::filesystem::path& root() const noexcept { return root_; }

private:
    [[nodiscard]] bool is_within_root(const std::filesystem::path& path) const {
        const auto relative = path.lexically_relative(root_);
        if (relative.empty()) return path == root_;
        if (relative.is_absolute()) return false;
        const auto first = *relative.begin();
        return first != "..";
    }

    [[nodiscard]] std::uint64_t free_disk_bytes() const noexcept {
        std::error_code ec;
        const auto info = std::filesystem::space(root_, ec);
        return ec ? 0U : static_cast<std::uint64_t>(info.available);
    }

    [[nodiscard]] std::uint64_t free_disk_mib() const noexcept {
        return free_disk_bytes() / (1024U * 1024U);
    }

    mutable std::filesystem::path root_;
    SandboxQuotaPolicy quota_policy_;
};

} // namespace automind::learning
