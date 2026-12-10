#pragma once

#include "security/authenticated_principal.hpp"

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace automind::security {

struct AvatarAccountProfile {
    std::string selected_avatar_id;
    std::string capability_preference{"A"};
    bool expressions_enabled{true};
    bool animations_enabled{true};
    std::string last_known_good_avatar_id;

    [[nodiscard]] bool validate() const noexcept;
};

class IAvatarProfileProtector {
public:
    virtual ~IAvatarProfileProtector() = default;
    [[nodiscard]] virtual common::Result<std::vector<std::uint8_t>> protect(
        std::span<const std::uint8_t> plaintext) const = 0;
    [[nodiscard]] virtual common::Result<std::vector<std::uint8_t>> unprotect(
        std::span<const std::uint8_t> ciphertext) const = 0;
};

// Uses Windows DPAPI for the current OS user. Other platforms fail closed until
// a native secure-storage provider is implemented and tested for that platform.
class PlatformAvatarProfileProtector final : public IAvatarProfileProtector {
public:
    [[nodiscard]] common::Result<std::vector<std::uint8_t>> protect(
        std::span<const std::uint8_t> plaintext) const override;
    [[nodiscard]] common::Result<std::vector<std::uint8_t>> unprotect(
        std::span<const std::uint8_t> ciphertext) const override;
};

class AvatarProfileRepository final {
public:
    AvatarProfileRepository(std::filesystem::path root,
                            const IAvatarProfileProtector& protector);

    [[nodiscard]] common::Result<std::optional<AvatarAccountProfile>> load(
        const AuthenticatedPrincipal& principal, TimePoint now = Clock::now()) const;
    [[nodiscard]] common::Result<void> save(
        const AuthenticatedPrincipal& principal, const AvatarAccountProfile& profile,
        TimePoint now = Clock::now()) const;

private:
    [[nodiscard]] std::filesystem::path profile_path(const std::string& account_id) const;
    std::filesystem::path root_;
    const IAvatarProfileProtector& protector_;
    mutable std::mutex mutex_;
};

} // namespace automind::security
