#include "learning/learning_control.hpp"

#include <algorithm>
#include <utility>

namespace automind::learning {

std::optional<std::string> CreatorApprovalQueue::submit(
    ChangeKind kind, std::string summary) {
    if (summary.empty()) return std::nullopt;
    std::lock_guard lock(mutex_);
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

SandboxQuotaPolicy::SandboxQuotaPolicy(SandboxQuota quota) : quota_(quota) {
    quota_.initial_mib = std::max<std::uint64_t>(1U, quota_.initial_mib);
    quota_.maximum_mib = std::max(quota_.initial_mib, quota_.maximum_mib);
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
