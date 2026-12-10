#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include "backup/backup_operation_gate.hpp"
namespace automind::backup {
class Sha256Provider {
public:
 virtual ~Sha256Provider() = default;
 [[nodiscard]] virtual std::optional<std::string> sha256_file(const std::filesystem::path& file) const = 0;
 [[nodiscard]] virtual std::optional<std::string> hmac_sha256(std::string_view message, std::span<const std::uint8_t> key) const = 0;
 [[nodiscard]] virtual bool encrypt_file(const std::filesystem::path&, const std::filesystem::path&, std::span<const std::uint8_t>) const { return false; }
 [[nodiscard]] virtual bool decrypt_file(const std::filesystem::path&, const std::filesystem::path&, std::span<const std::uint8_t>) const { return false; }
};
struct BackupFile { std::filesystem::path relative_path; std::uintmax_t size_bytes{0}; std::string sha256; };
struct BackupResult { bool success{false}; std::string snapshot_id; std::string error; };
struct VerificationResult { bool valid{false}; unsigned int format_version{2U}; std::vector<std::string> errors; std::vector<BackupFile> files; };
struct SnapshotInfo { std::string id; bool valid{false}; unsigned int format_version{0U}; std::vector<std::string> errors; };
struct PruneResult { std::vector<std::string> candidates; std::vector<std::string> removed; std::vector<std::string> preserved; std::vector<std::string> errors; };
class BackupManager final {
public:
 BackupManager(std::filesystem::path source_root, std::filesystem::path backup_root,
               const Sha256Provider& crypto_provider, std::span<const std::uint8_t> manifest_key,
               std::shared_ptr<BackupOperationGate> operation_gate = {});
 [[nodiscard]] std::shared_ptr<BackupOperationGate> operation_gate() const noexcept { return operation_gate_; }
 [[nodiscard]] BackupResult create_snapshot(const std::vector<std::filesystem::path>& relative_files) const;
 [[nodiscard]] VerificationResult verify_snapshot(const std::string& snapshot_id) const;
 [[nodiscard]] BackupResult restore_snapshot(const std::string& snapshot_id) const;
 [[nodiscard]] std::vector<SnapshotInfo> list_snapshots() const;
 [[nodiscard]] PruneResult prune_snapshots(std::size_t keep_last, bool dry_run = true) const;
 // Caller must hold BackupRotationLock; the watcher must share operation_gate() with this manager.
 [[nodiscard]] BackupResult rekey_snapshot_store(const std::filesystem::path& destination_root,
     std::span<const std::uint8_t> new_master_key) const;
private:
 std::filesystem::path source_root_;
 std::filesystem::path backup_root_;
 const Sha256Provider& crypto_provider_;
 std::span<const std::uint8_t> manifest_key_;
 std::shared_ptr<BackupOperationGate> operation_gate_;
};
} // namespace automind::backup
