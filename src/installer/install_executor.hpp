#pragma once

#include "installer/install_transaction.hpp"

#include <functional>

namespace automind::installer {

struct InstallOperations final {
    std::function<bool()> resolve;
    std::function<bool()> download;
    // Authenticate the signed manifest and verify the artifact bytes.
    std::function<bool()> verify;
    // Extract into a private, transaction-owned staging directory.
    std::function<bool()> stage;
    // Atomically publish staged files and retain a rollback snapshot.
    std::function<bool()> install;
    std::function<bool()> health_check;
    // Atomically finalize the published installation. On failure/exception, keep
    // the rollback snapshot intact so rollback remains possible.
    std::function<bool()> commit;
    // Restore the previous installation; this callback is invoked at most once.
    std::function<bool()> rollback;
};

enum class InstallResult {
    Committed,
    InvalidOperations,
    OperationFailed,
    RollbackFailed
};

class InstallExecutor final {
public:
    [[nodiscard]] InstallResult execute(
        InstallTransaction& transaction,
        const InstallOperations& operations) const noexcept;
};

} // namespace automind::installer
