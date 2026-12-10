#include "security/authenticated_principal.hpp"

#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "CHECK failed at line " << __LINE__ << ": " #condition "\n"; ++failures; \
} } while (false)

using namespace automind::security;

class FakeProvider final : public IAuthenticationProvider {
public:
    automind::common::Result<VerifiedAuthentication> verify(std::string_view credentials) override {
        if (credentials != "valid-test-credential") {
            return automind::common::Result<VerifiedAuthentication>::failure(
                automind::common::Error::make(automind::automind::common::ErrorCode::InvalidArgument, "rejected"));
        }
        return automind::common::Result<VerifiedAuthentication>::success(claims);
    }
    VerifiedAuthentication claims{
        "123e4567-e89b-12d3-a456-426614174000",
        "session-1",
        TimePoint{} + std::chrono::hours(24)
    };
};

class FakeOwnerStore final : public IOwnerAccountStore {
public:
    automind::common::Result<std::optional<std::string>> owner_account_id() const override {
        return automind::common::Result<std::optional<std::string>>::success(owner);
    }
    std::optional<std::string> owner;
};
}

int main() {
    static_assert(!std::is_default_constructible_v<AuthenticatedPrincipal>);
    static_assert(!std::is_constructible_v<AuthenticatedPrincipal,
        std::string, std::string, TimePoint>);

    constexpr auto now = TimePoint{} + std::chrono::hours(1);
    FakeProvider provider;
    HostAuthenticationService auth(provider);

    auto principal = auth.authenticate("valid-test-credential", now);
    CHECK(principal);
    if (principal) {
        CHECK(principal.value().account_id() == "123e4567-e89b-12d3-a456-426614174000");
        CHECK(principal.value().session_id() == "session-1");
        CHECK(principal.value().active_at(now));

        FakeOwnerStore ownerStore;
        OwnerAuthorizationService authorization(ownerStore);
        auto noOwner = authorization.is_owner(principal.value(), now);
        CHECK(noOwner && !noOwner.value());

        ownerStore.owner = principal.value().account_id();
        auto owner = authorization.is_owner(principal.value(), now);
        CHECK(owner && owner.value());

        ownerStore.owner = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
        auto regular = authorization.is_owner(principal.value(), now);
        CHECK(regular && !regular.value());

        auto expired = authorization.is_owner(principal.value(), TimePoint{} + std::chrono::hours(25));
        CHECK(!expired);
    }

    CHECK(!auth.authenticate("", now));
    CHECK(!auth.authenticate("invalid", now));

    provider.claims.account_id = "not-a-uuid";
    CHECK(!auth.authenticate("valid-test-credential", now));
    provider.claims.account_id = "123e4567-e89b-12d3-a456-426614174000";
    provider.claims.session_id.clear();
    CHECK(!auth.authenticate("valid-test-credential", now));
    provider.claims.session_id = "session-expired";
    provider.claims.expires_at = now;
    CHECK(!auth.authenticate("valid-test-credential", now));

    if (failures != 0) return EXIT_FAILURE;
    std::cout << "All authenticated principal tests passed\n";
    return EXIT_SUCCESS;
}
