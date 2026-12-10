#include "security/account_session_coordinator.hpp"

#include "common/error.hpp"

#include <utility>

namespace automind::security {
namespace {
common::Error session_error(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidState, std::move(message));
}
}

AccountSessionCoordinator::AccountSessionCoordinator(
    HostAuthenticationService& authentication,
    const AvatarProfileRepository& profiles,
    IAccountSessionObserver& observer)
    : authentication_(authentication), profiles_(profiles), observer_(observer) {}

common::Result<void> AccountSessionCoordinator::sign_in(
    std::string_view credentials, TimePoint now) {
    std::lock_guard lock(mutex_);

    // Clear unconditionally: the observer may contain state restored by startup,
    // a partially completed activation, or another host component even when this
    // coordinator has no active principal. Never authenticate into dirty state.
    auto cleared = observer_.clear_account_state();
    active_principal_.reset();
    if (!cleared) return cleared;

    auto authenticated = authentication_.authenticate(credentials, now);
    if (!authenticated)
        return common::Result<void>::failure(authenticated.error());

    auto principal = std::move(authenticated).value();
    auto profile = profiles_.load(principal, now);
    if (!profile)
        return common::Result<void>::failure(profile.error());

    auto activated = observer_.activate_account(principal, profile.value());
    if (!activated) {
        // Activation may have partially populated UI/companion state. Fail closed.
        (void)observer_.clear_account_state();
        return activated;
    }

    active_principal_.emplace(std::move(principal));
    return common::Result<void>::success();
}

common::Result<void> AccountSessionCoordinator::sign_out() {
    std::lock_guard lock(mutex_);
    // Sign-out is also a cleanup boundary for state restored before this
    // coordinator established a principal. Never leave account data active
    // merely because the coordinator's local session is already empty.
    auto cleared = observer_.clear_account_state();
    active_principal_.reset();
    return cleared;
}

common::Result<bool> AccountSessionCoordinator::expire_if_needed(TimePoint now) {
    std::lock_guard lock(mutex_);
    if (!active_principal_ || active_principal_->active_at(now))
        return common::Result<bool>::success(false);

    auto cleared = observer_.clear_account_state();
    active_principal_.reset();
    if (!cleared) return common::Result<bool>::failure(cleared.error());
    return common::Result<bool>::success(true);
}

std::optional<std::string> AccountSessionCoordinator::active_account_id() const {
    std::lock_guard lock(mutex_);
    if (!active_principal_) return std::nullopt;
    return active_principal_->account_id();
}

} // namespace automind::security
