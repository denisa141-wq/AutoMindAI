#pragma once

#include "security/avatar_profile_repository.hpp"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace automind::security {

// Must be implemented by the trusted host setup/recovery flow, never by QML
// or the Unreal companion. A successful result means the one-time owner
// enrollment proof was verified by a trusted mechanism.
class IInitialOwnerEnrollmentAuthorizer {
public:
    virtual ~IInitialOwnerEnrollmentAuthorizer() = default;
    [[nodiscard]] virtual common::Result<bool> authorize_initial_owner(
        const AuthenticatedPrincipal& principal, std::string_view proof) const = 0;
};

// Stores exactly one owner UUID in an OS-protected, create-once file.
// The underlying protector must be backed by OS secure storage in production.
class ProtectedOwnerAccountStore final : public IOwnerAccountStore {
public:
    ProtectedOwnerAccountStore(std::filesystem::path file,
                              const IAvatarProfileProtector& protector);

    [[nodiscard]] common::Result<std::optional<std::string>> owner_account_id() const override;

    [[nodiscard]] common::Result<void> initialize_owner(
        const AuthenticatedPrincipal& principal,
        std::string_view enrollment_proof,
        const IInitialOwnerEnrollmentAuthorizer& authorizer,
        TimePoint now = Clock::now()) const;

private:
    std::filesystem::path file_;
    const IAvatarProfileProtector& protector_;
    mutable std::mutex mutex_;
};

} // namespace automind::security
