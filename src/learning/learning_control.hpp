#pragma once

#include "runtime/resource_governor.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace automind::learning {

enum class ChangeKind : std::uint8_t {
    ProductionCode,
    ModelOrWeights,
    PromptOrPolicy,
    Dependency,
    SystemPermission,
    PrivateDataExport,
    PermanentDataDeletion,
    MergeOrRelease
};

enum class ApprovalState : std::uint8_t { Pending, Approved, Rejected, Cancelled };

struct ApprovalProposal {
    std::string id;
    ChangeKind kind{ChangeKind::ProductionCode};
    std::string summary;
    ApprovalState state{ApprovalState::Pending};
};

// Approval is deliberately explicit and scoped to one proposal ID.
class CreatorApprovalQueue final {
public:
    [[nodiscard]] std::optional<std::string> submit(ChangeKind kind, std::string summary);
    [[nodiscard]] bool resolve(const std::string& id, ApprovalState decision);
    [[nodiscard]] std::optional<ApprovalProposal> find(const std::string& id) const;
    [[nodiscard]] std::vector<ApprovalProposal> pending() const;
    [[nodiscard]] std::vector<ApprovalProposal> all() const;
    [[nodiscard]] bool restore(const std::vector<ApprovalProposal>& proposals);

private:
    mutable std::mutex mutex_;
    std::vector<ApprovalProposal> proposals_;
    std::uint64_t next_id_{1U};
};

struct SandboxQuota {
    std::uint64_t initial_mib{2048U};
    std::uint64_t maximum_mib{16384U};
    std::uint64_t free_space_reserve_mib{2048U};
};

// Computes a safe quota ceiling; it does not itself enforce filesystem limits.
class SandboxQuotaPolicy final {
public:
    explicit SandboxQuotaPolicy(SandboxQuota quota = {});
    [[nodiscard]] std::uint64_t allowed_mib(
        std::uint64_t current_mib, std::uint64_t free_disk_mib) const noexcept;
    [[nodiscard]] bool can_grow_to(
        std::uint64_t requested_mib, std::uint64_t free_disk_mib) const noexcept;
    [[nodiscard]] const SandboxQuota& config() const noexcept;

private:
    SandboxQuota quota_;
};

enum class BackgroundPauseReason : std::uint8_t {
    None,
    RuntimeContextUnvalidated,
    DisabledByCreator,
    ForegroundBusy,
    VehicleDiagnosticsActive,
    ResourcePressure,
    HeavyTaskNotAllowed
};

struct BackgroundWorkContext {
    // Set only after the caller validates the runtime heartbeat's schema,
    // freshness, source, and resource snapshot. Missing context fails closed.
    bool runtime_context_validated{false};
    bool enabled{false};
    bool foreground_busy{false};
    bool vehicle_diagnostics_active{false};
    bool heavy_task{false};
    automind::runtime::ResourcePressure resource_pressure{automind::runtime::ResourcePressure::Normal};
    bool heavy_tasks_allowed{false};
};

struct BackgroundWorkDecision {
    bool may_run{false};
    BackgroundPauseReason reason{BackgroundPauseReason::RuntimeContextUnvalidated};
};

[[nodiscard]] BackgroundWorkDecision evaluate_background_work(
    const BackgroundWorkContext& context) noexcept;

} // namespace automind::learning
