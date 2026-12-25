#include "installer/install_executor.hpp"

namespace automind::installer {
namespace {

template <typename Operation>
bool invoke(Operation const& operation) noexcept {
    try {
        return operation && operation();
    } catch (...) {
        return false;
    }
}

bool rollback(InstallTransaction& transaction,
              InstallOperations const& operations) noexcept {
    if (transaction.stage() != TransactionStage::Failed &&
        !transaction.advance(TransactionStage::Failed)) {
        return false;
    }
    const bool restored = invoke(operations.rollback);
    if (!restored) {
        return false;
    }
    return transaction.advance(TransactionStage::RolledBack);
}

} // namespace

InstallResult InstallExecutor::execute(
    InstallTransaction& transaction,
    const InstallOperations& operations) const noexcept {
    if (transaction.stage() != TransactionStage::Created ||
        !operations.resolve || !operations.download || !operations.verify ||
        !operations.stage || !operations.install || !operations.health_check ||
        !operations.commit || !operations.rollback) {
        return InstallResult::InvalidOperations;
    }

    const auto run_step = [&transaction](auto const& operation,
                                         TransactionStage next) noexcept {
        if (!invoke(operation)) {
            return false;
        }
        return transaction.advance(next);
    };

    if (!run_step(operations.resolve, TransactionStage::Resolved) ||
        !run_step(operations.download, TransactionStage::Downloaded) ||
        !run_step(operations.verify, TransactionStage::Verified) ||
        !run_step(operations.stage, TransactionStage::Staged) ||
        !run_step(operations.install, TransactionStage::Installed) ||
        !run_step(operations.health_check, TransactionStage::HealthChecked)) {
        return rollback(transaction, operations)
            ? InstallResult::OperationFailed
            : InstallResult::RollbackFailed;
    }

    // Finalization is an explicit operation. A failed or throwing commit must
    // leave the rollback snapshot available; invoke() converts exceptions to failure.
    if (!invoke(operations.commit) ||
        !transaction.advance(TransactionStage::Committed)) {
        return rollback(transaction, operations)
            ? InstallResult::OperationFailed
            : InstallResult::RollbackFailed;
    }
    return InstallResult::Committed;
}

} // namespace automind::installer
