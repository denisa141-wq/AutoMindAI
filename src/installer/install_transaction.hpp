#pragma once

namespace automind::installer {

enum class TransactionStage {
    Created,
    Resolved,
    Downloaded,
    Verified,
    Staged,
    Installed,
    HealthChecked,
    Committed,
    Failed,
    RolledBack
};

class InstallTransaction final {
public:
    [[nodiscard]] TransactionStage stage() const noexcept { return stage_; }
    [[nodiscard]] bool advance(TransactionStage next) noexcept;

private:
    TransactionStage stage_{TransactionStage::Created};
};

} // namespace automind::installer
