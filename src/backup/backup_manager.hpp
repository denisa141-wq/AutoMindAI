#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace automind::backup {
class Sha256Provider {
public:
    virtual ~Sha256Provider() = default;
    [[nodiscard]] virtual std::optional<std::string> sha256_file(
        const std::filesystem::path& file) const = 0;
};
struct BackupFile {
    std::filesystem::path relative_path;
    std::uintmax_t size_bytes{0};
    std::string sha256;
};
struct BackupResult { bool success{false}; std::string snapshot_id; std::string error; };
struct VerificationResult { bool valid{false}; std::vector<std::string> errors; std::vector<BackupFile> files; };

class BackupManager final {
public:
    BackupManager(std::filesystem::path source_root,
                  std::filesystem::path backup_root,
                  const Sha256Provider& digest_provider);
    [[nodiscard]] BackupResult create_snapshot(
        const std::vector<std::filesystem::path>& relative_files) const;
    [[nodiscard]] VerificationResult verify_snapshot(const std::string& snapshot_id) const;
    [[nodiscard]] BackupResult restore_snapshot(const std::string& snapshot_id) const;
private:
    std::filesystem::path source_root_;
    std::filesystem::path backup_root_;
    const Sha256Provider& digest_provider_;
};
} // namespace automind::backup
