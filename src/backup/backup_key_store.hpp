#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <span>
#include <vector>

namespace automind::backup {

class BackupKeyStore {
public:
    virtual ~BackupKeyStore() = default;
    [[nodiscard]] virtual std::optional<std::vector<std::uint8_t>> load_or_create(
        const std::filesystem::path& key_file, std::string& error) const = 0;
    // Recovery must never create a replacement key when inspecting rollback state.
    [[nodiscard]] virtual std::optional<std::vector<std::uint8_t>> load_existing(
        const std::filesystem::path& key_file, std::string& error) const {
        (void)key_file;
        error = "This key store does not support non-creating key reads";
        return std::nullopt;
    }
    [[nodiscard]] virtual bool store_protected(
        const std::filesystem::path& key_file, std::span<const std::uint8_t> key,
        std::string& error) const = 0;
};

class PlatformBackupKeyStore final : public BackupKeyStore {
public:
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> load_or_create(
        const std::filesystem::path& key_file, std::string& error) const override;
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> load_existing(
        const std::filesystem::path& key_file, std::string& error) const override;
    [[nodiscard]] bool store_protected(
        const std::filesystem::path& key_file, std::span<const std::uint8_t> key,
        std::string& error) const override;
};

void secure_clear_key(std::vector<std::uint8_t>& key) noexcept;

} // namespace automind::backup
