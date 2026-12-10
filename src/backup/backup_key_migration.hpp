#pragma once
#include "backup/backup_key_store.hpp"
#include "backup/platform_crypto.hpp"
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace automind::backup {

class BackupKeyMigration final {
public:
    using KeyValidator = std::function<bool(std::span<const std::uint8_t>)>;

    explicit BackupKeyMigration(const PlatformCryptoProvider& crypto) : crypto_(crypto) {}

    [[nodiscard]] bool export_key(std::span<const std::uint8_t> master_key,
        const std::filesystem::path& envelope_file, std::string_view passphrase,
        std::string& error) const;

    // Import is fail-closed: validator must authenticate an existing snapshot
    // before the destination key is written to the platform key store.
    [[nodiscard]] bool import_key(const std::filesystem::path& envelope_file,
        const std::filesystem::path& destination_key_file, std::string_view passphrase,
        const BackupKeyStore& key_store, const KeyValidator& validator,
        std::string& error) const;

private:
    const PlatformCryptoProvider& crypto_;
};

} // namespace automind::backup
