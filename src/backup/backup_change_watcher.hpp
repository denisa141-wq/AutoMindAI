#pragma once
#include "backup/backup_manager.hpp"
#include "backup/backup_operation_gate.hpp"
#include <filesystem>
#include <map>
#include <memory>
#include <vector>

namespace automind::backup {

enum class BackupChangeKind { created, modified, removed };
struct BackupChange {
    std::filesystem::path relative_path;
    BackupChangeKind kind{BackupChangeKind::modified};
};

class BackupChangeWatcher final {
public:
    BackupChangeWatcher(std::filesystem::path source_root,
                        std::vector<std::filesystem::path> allowlist,
                        const Sha256Provider& crypto_provider,
                        std::shared_ptr<BackupOperationGate> operation_gate = {});
    [[nodiscard]] std::vector<BackupChange> poll(bool force_hash_scan = false);
    void reset() noexcept;

private:
    struct Fingerprint {
        bool exists{false};
        std::uintmax_t size{0};
        std::filesystem::file_time_type modified{};
        std::string digest;
    };
    std::filesystem::path source_root_;
    std::vector<std::filesystem::path> allowlist_;
    const Sha256Provider& crypto_provider_;
    std::shared_ptr<BackupOperationGate> operation_gate_;
    std::map<std::string, Fingerprint> previous_;
    bool initialized_{false};
};

} // namespace automind::backup
