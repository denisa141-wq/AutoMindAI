#pragma once

#include "security/avatar_profile_repository.hpp"

#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace automind::security {

// The observer owns UI, companion and other account-scoped runtime state.
// Implementations must clear all private state on account changes and must not
// call back into AccountSessionCoordinator from these methods.
class IAccountSessionObserver {
public:
    virtual ~IAccountSessionObserver() = default;
    [[nodiscard]] virtual common::Result<void> clear_account_state() = 0;
    [[nodiscard]] virtual common::Result<void> activate_account(
        const AuthenticatedPrincipal& principal,
        const std::optional<AvatarAccountProfile>& avatar_profile) = 0;
};

// Host-owned session boundary. Authentication and profile loading complete
// before an account becomes active. Failed switches leave the host signed out.
class AccountSessionCoordinator final {
public:
    AccountSessionCoordinator(HostAuthenticationService& authentication,
                              const AvatarProfileRepository& profiles,
                              IAccountSessionObserver& observer);

    [[nodiscard]] common::Result<void> sign_in(
        std::string_view credentials, TimePoint now = Clock::now());
    [[nodiscard]] common::Result<void> sign_out();
    [[nodiscard]] common::Result<bool> expire_if_needed(TimePoint now = Clock::now());
    [[nodiscard]] std::optional<std::string> active_account_id() const;

private:
    HostAuthenticationService& authentication_;
    const AvatarProfileRepository& profiles_;
    IAccountSessionObserver& observer_;
    mutable std::mutex mutex_;
    std::optional<AuthenticatedPrincipal> active_principal_;
};

} // namespace automind::security
