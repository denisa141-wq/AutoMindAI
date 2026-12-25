#include "installer/install_transaction.hpp"

namespace automind::installer {
namespace {

bool is_terminal(TransactionStage stage) noexcept {
    return stage == TransactionStage::Committed ||
        stage == TransactionStage::RolledBack;
}

bool can_fail(TransactionStage stage) noexcept {
    return stage != TransactionStage::Committed &&
        stage != TransactionStage::RolledBack &&
        stage != TransactionStage::Failed;
}

} // namespace

bool InstallTransaction::advance(TransactionStage next) noexcept {
    if (is_terminal(stage_)) return false;

    if (next == TransactionStage::Failed) {
        if (!can_fail(stage_)) return false;
        stage_ = next;
        return true;
    }

    if (next == TransactionStage::RolledBack) {
        if (stage_ != TransactionStage::Failed &&
            stage_ != TransactionStage::Installed &&
            stage_ != TransactionStage::HealthChecked) {
            return false;
        }
        stage_ = next;
        return true;
    }

    const bool valid =
        (stage_ == TransactionStage::Created && next == TransactionStage::Resolved) ||
        (stage_ == TransactionStage::Resolved && next == TransactionStage::Downloaded) ||
        (stage_ == TransactionStage::Downloaded && next == TransactionStage::Verified) ||
        (stage_ == TransactionStage::Verified && next == TransactionStage::Staged) ||
        (stage_ == TransactionStage::Staged && next == TransactionStage::Installed) ||
        (stage_ == TransactionStage::Installed && next == TransactionStage::HealthChecked) ||
        (stage_ == TransactionStage::HealthChecked && next == TransactionStage::Committed);

    if (!valid) return false;
    stage_ = next;
    return true;
}

} // namespace automind::installer
