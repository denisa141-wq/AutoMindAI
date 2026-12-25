#include "learning/learning_control.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace automind::learning {

std::optional<std::string> CreatorApprovalQueue::submit(
    ChangeKind kind, std::string summary) {
    if (summary.empty() || summary.size() > 4096U ||
        static_cast<unsigned int>(kind) >
            static_cast<unsigned int>(ChangeKind::MergeOrRelease)) return std::nullopt;
    std::lock_guard lock(mutex_);
    if (proposals_.size() >= 1000U ||
        next_id_ == std::numeric_limits<std::uint64_t>::max()) return std::nullopt;
    const std::string id = "learning-" + std::to_string(next_id_++);
    proposals_.push_back({id, kind, std::move(summary), ApprovalState::Pending});
    return id;
}

bool CreatorApprovalQueue::resolve(const std::string& id, ApprovalState decision) {
    if (decision == ApprovalState::Pending) return false;
    std::lock_guard lock(mutex_);
    const auto it = std::find_if(proposals_.begin(), proposals_.end(),
        [&id](const ApprovalProposal& proposal) { return proposal.id == id; });
    if (it == proposals_.end() || it->state != ApprovalState::Pending) return false;
    it->state = decision;
    return true;
}

std::optional<ApprovalProposal> CreatorApprovalQueue::find(const std::string& id) const {
    std::lock_guard lock(mutex_);
    const auto it = std::find_if(proposals_.begin(), proposals_.end(),
        [&id](const ApprovalProposal& proposal) { return proposal.id == id; });
    if (it == proposals_.end()) return std::nullopt;
    return *it;
}

std::vector<ApprovalProposal> CreatorApprovalQueue::pending() const {
    std::lock_guard lock(mutex_);
    std::vector<ApprovalProposal> result;
    for (const auto& proposal : proposals_) {
        if (proposal.state == ApprovalState::Pending) result.push_back(proposal);
    }
    return result;
}

std::vector<ApprovalProposal> CreatorApprovalQueue::all() const {
    std::lock_guard lock(mutex_);
    return proposals_;
}

bool CreatorApprovalQueue::restore(const std::vector<ApprovalProposal>& proposals) {
    if (proposals.size() > 1000U) return false;
    std::unordered_set<std::string> ids;
    std::uint64_t next_id = 1U;
    for (const auto& proposal : proposals) {
        if (proposal.id.rfind("learning-", 0U) != 0U || proposal.summary.empty() ||
            proposal.summary.size() > 4096U ||
            static_cast<unsigned int>(proposal.kind) >
                static_cast<unsigned int>(ChangeKind::MergeOrRelease) ||
            static_cast<unsigned int>(proposal.state) >
                static_cast<unsigned int>(ApprovalState::Cancelled) ||
            !ids.insert(proposal.id).second) {
            return false;
        }
        const auto suffix = proposal.id.substr(9U);
        std::uint64_t numeric_id = 0U;
        const auto parsed = std::from_chars(
            suffix.data(), suffix.data() + suffix.size(), numeric_id);
        if (suffix.empty() || parsed.ec != std::errc{} ||
            parsed.ptr != suffix.data() + suffix.size() ||
            numeric_id == std::numeric_limits<std::uint64_t>::max()) {
            return false;
        }
        next_id = std::max(next_id, numeric_id + 1U);
    }
    std::lock_guard lock(mutex_);
    proposals_ = proposals;
    next_id_ = next_id;
    return true;
}

SandboxQuotaPolicy::SandboxQuotaPolicy(SandboxQuota quota) : quota_(quota) {
    constexpr std::uint64_t maximum_supported_mib = 16384U;
    quota_.initial_mib = std::clamp<std::uint64_t>(
        quota_.initial_mib, 1U, maximum_supported_mib);
    quota_.maximum_mib = std::clamp<std::uint64_t>(
        quota_.maximum_mib, quota_.initial_mib, maximum_supported_mib);
    quota_.free_space_reserve_mib = std::min<std::uint64_t>(
        quota_.free_space_reserve_mib, maximum_supported_mib);
}

std::uint64_t SandboxQuotaPolicy::allowed_mib(
    std::uint64_t current_mib, std::uint64_t free_disk_mib) const noexcept {
    if (free_disk_mib <= quota_.free_space_reserve_mib) return current_mib;
    const std::uint64_t disk_ceiling = free_disk_mib - quota_.free_space_reserve_mib;
    const std::uint64_t ceiling = std::min(quota_.maximum_mib, disk_ceiling);
    if (current_mib >= ceiling) return current_mib;
    return std::max(current_mib, std::min(quota_.initial_mib, ceiling));
}

bool SandboxQuotaPolicy::can_grow_to(
    std::uint64_t requested_mib, std::uint64_t free_disk_mib) const noexcept {
    if (requested_mib > quota_.maximum_mib ||
        free_disk_mib <= quota_.free_space_reserve_mib) return false;
    return requested_mib <= free_disk_mib - quota_.free_space_reserve_mib;
}

const SandboxQuota& SandboxQuotaPolicy::config() const noexcept { return quota_; }

BackgroundWorkDecision evaluate_background_work(
    const BackgroundWorkContext& context) noexcept {
    if (!context.runtime_context_validated)
        return {false, BackgroundPauseReason::RuntimeContextUnvalidated};
    if (!context.enabled) return {false, BackgroundPauseReason::DisabledByCreator};
    if (context.foreground_busy) return {false, BackgroundPauseReason::ForegroundBusy};
    if (context.vehicle_diagnostics_active)
        return {false, BackgroundPauseReason::VehicleDiagnosticsActive};
    if (context.resource_pressure == automind::runtime::ResourcePressure::Severe ||
        context.resource_pressure == automind::runtime::ResourcePressure::Critical)
        return {false, BackgroundPauseReason::ResourcePressure};
    if (context.heavy_task &&
        (context.resource_pressure != automind::runtime::ResourcePressure::Normal ||
         !context.heavy_tasks_allowed))
        return {false, BackgroundPauseReason::HeavyTaskNotAllowed};
    return {true, BackgroundPauseReason::None};
}

} // namespace automind::learning
