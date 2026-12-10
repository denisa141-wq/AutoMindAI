#pragma once
#include "backup/backup_manager.hpp"
namespace automind::backup {
class PlatformCryptoProvider final : public Sha256Provider {
public:
 [[nodiscard]] std::optional<std::string> sha256_file(const std::filesystem::path& file) const override;
 [[nodiscard]] std::optional<std::string> hmac_sha256(std::string_view message, std::span<const std::uint8_t> key) const override;
};
} // namespace automind::backup
