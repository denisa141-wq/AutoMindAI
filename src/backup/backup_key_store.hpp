#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>\n#include <span>
#include <vector>

namespace automind::backup {

class BackupKeyStore {
public:
    virtual ~BackupKeyStore() = default;
    [[nodiscard]] virtual std::optional<std::vector<std::uint8_t>> load_or_create(
        const std::filesystem::path& key_file, std::string& error) const = 0;
    [[nodiscard]] virtual bool store_protected(
        const std::filesystem::path& key_file, std::span<const std::uint8_t> key,
        std::string& error) const = 0;
};

class PlatformBackupKeyStore final : public BackupKeyStore {
public:
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> load_or_create(
        const std::filesystem::path& key_file, std::string& error) const override;
    [[nodiscard]] bool store_protected(
        const std::filesystem::path& key_file, std::span<const std::uint8_t> key,
        std::string& error) const override;
};

void secure_clear_key(std::vector<std::uint8_t>& key) noexcept;

} // namespace automind::backup
