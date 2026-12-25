#include "installer/install_transaction.hpp"

#include <cassert>

using namespace automind::installer;

int main() {
    InstallTransaction transaction;
    assert(transaction.stage() == TransactionStage::Created);
    assert(!transaction.advance(TransactionStage::Installed));
    assert(transaction.advance(TransactionStage::Resolved));
    assert(transaction.advance(TransactionStage::Downloaded));
    assert(transaction.advance(TransactionStage::Verified));
    assert(transaction.advance(TransactionStage::Staged));
    assert(transaction.advance(TransactionStage::Installed));
    assert(transaction.advance(TransactionStage::HealthChecked));
    assert(transaction.advance(TransactionStage::Committed));
    assert(!transaction.advance(TransactionStage::RolledBack));
    assert(!transaction.advance(TransactionStage::Failed));

    InstallTransaction failed;
    assert(failed.advance(TransactionStage::Failed));
    assert(failed.advance(TransactionStage::RolledBack));
    assert(!failed.advance(TransactionStage::Resolved));

    InstallTransaction rollback_after_install;
    assert(rollback_after_install.advance(TransactionStage::Resolved));
    assert(rollback_after_install.advance(TransactionStage::Downloaded));
    assert(rollback_after_install.advance(TransactionStage::Verified));
    assert(rollback_after_install.advance(TransactionStage::Staged));
    assert(rollback_after_install.advance(TransactionStage::Installed));
    assert(rollback_after_install.advance(TransactionStage::RolledBack));
    assert(!rollback_after_install.advance(TransactionStage::Committed));

    InstallTransaction health_failure;
    assert(health_failure.advance(TransactionStage::Resolved));
    assert(health_failure.advance(TransactionStage::Downloaded));
    assert(health_failure.advance(TransactionStage::Verified));
    assert(health_failure.advance(TransactionStage::Staged));
    assert(health_failure.advance(TransactionStage::Installed));
    assert(health_failure.advance(TransactionStage::HealthChecked));
    assert(health_failure.advance(TransactionStage::RolledBack));

    return 0;
}
