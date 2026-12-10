#pragma once

#include "common/error.hpp"
#include "common/result.hpp"

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace automind::security {

using Clock = std::chrono::system_clock;
using TimePoint = Clock::time_point;

struct VerifiedAuthentication {
    std::string account_id;
    std::string session_id;
    TimePoint expires_at{};
};

// Implementations must verify credentials with the configured identity provider.
// UI and Unreal companion code must never implement or call this interface.
class IAuthenticationProvider {
public:
    virtual ~IAuthenticationProvider() = default;
    [[nodiscard]] virtual common::Result<VerifiedAuthentication> verify(
        std::string_view credentials) = 0;
};

class AuthenticatedPrincipal final {
public:
    AuthenticatedPrincipal(const AuthenticatedPrincipal&) = default;
    AuthenticatedPrincipal(AuthenticatedPrincipal&&) noexcept = default;
    AuthenticatedPrincipal& operator=(const AuthenticatedPrincipal&) = default;
    AuthenticatedPrincipal& operator=(AuthenticatedPrincipal&&) noexcept = default;

    [[nodiscard]] const std::string& account_id() const noexcept { return account_id_; }
    [[nodiscard]] const std::string& session_id() const noexcept { return session_id_; }
    [[nodiscard]] TimePoint expires_at() const noexcept { return expires_at_; }
    [[nodiscard]] bool active_at(TimePoint now) const noexcept { return now < expires_at_; }

private:
    friend class HostAuthenticationService;
    AuthenticatedPrincipal(std::string account_id, std::string session_id, TimePoint expires_at)
        : account_id_(std::move(account_id)),
          session_id_(std::move(session_id)),
          expires_at_(expires_at) {}

    std::string account_id_;
    std::string session_id_;
    TimePoint expires_at_{};
};

class HostAuthenticationService final {
public:
    explicit HostAuthenticationService(IAuthenticationProvider& provider) : provider_(provider) {}

    [[nodiscard]] common::Result<AuthenticatedPrincipal> authenticate(
        std::string_view credentials, TimePoint now = Clock::now()) {
        if (credentials.empty() || credentials.size() > 8192) {
            return failure("Authentication credentials are empty or too large");
        }

        auto verified = provider_.verify(credentials);
        if (!verified) {
            return common::Result<AuthenticatedPrincipal>::failure(verified.error());
        }

        auto claims = std::move(verified).value();
        if (!is_uuid(claims.account_id)) {
            return failure("Identity provider returned an invalid immutable account UUID");
        }
        if (claims.session_id.empty() || claims.session_id.size() > 128) {
            return failure("Identity provider returned an invalid session identifier");
        }
        if (claims.expires_at <= now) {
            return failure("Authentication session is expired");
        }

        return common::Result<AuthenticatedPrincipal>::success(
            AuthenticatedPrincipal(std::move(claims.account_id),
                                  std::move(claims.session_id),
                                  claims.expires_at));
    }

private:
    static bool is_uuid(std::string_view value) noexcept {
        if (value.size() != 36) return false;
        for (std::size_t i = 0; i < value.size(); ++i) {
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (value[i] != '-') return false;
                continue;
            }
            const char c = value[i];
            const bool hex = (c >= '0' && c <= '9') ||
                             (c >= 'a' && c <= 'f') ||
                             (c >= 'A' && c <= 'F');
            if (!hex) return false;
        }
        return true;
    }

    static common::Result<AuthenticatedPrincipal> failure(std::string message) {
        return common::Result<AuthenticatedPrincipal>::failure(
            common::Error::make(common::ErrorCode::InvalidArgument, std::move(message)));
    }

    IAuthenticationProvider& provider_;
};

// The production implementation must read the owner UUID from OS-protected,
// host-controlled storage. Never populate it from QML, INI, or companion data.
class IOwnerAccountStore {
public:
    virtual ~IOwnerAccountStore() = default;
    [[nodiscard]] virtual common::Result<std::optional<std::string>> owner_account_id() const = 0;
};

class OwnerAuthorizationService final {
public:
    explicit OwnerAuthorizationService(const IOwnerAccountStore& store) : store_(store) {}

    [[nodiscard]] common::Result<bool> is_owner(
        const AuthenticatedPrincipal& principal, TimePoint now = Clock::now()) const {
        if (!principal.active_at(now)) {
            return common::Result<bool>::failure(common::Error::make(
                common::ErrorCode::InvalidState, "Expired session cannot be authorized"));
        }
        auto owner = store_.owner_account_id();
        if (!owner) return common::Result<bool>::failure(owner.error());
        if (!owner.value().has_value()) return common::Result<bool>::success(false);
        return common::Result<bool>::success(*owner.value() == principal.account_id());
    }

private:
    const IOwnerAccountStore& store_;
};

} // namespace automind::security
