#include "security/account_session_coordinator.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "test_temp_directory.hpp"
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "CHECK failed at line " << __LINE__ << ": " #condition "\n"; ++failures; \
} } while (false)

using namespace automind::security;

class TestProtector final : public IAvatarProfileProtector {
public:
    automind::common::Result<std::vector<std::uint8_t>> protect(
        std::span<const std::uint8_t> data) const override {
        return automind::common::Result<std::vector<std::uint8_t>>::success(
            std::vector<std::uint8_t>(data.begin(), data.end()));
    }
    automind::common::Result<std::vector<std::uint8_t>> unprotect(
        std::span<const std::uint8_t> data) const override {
        return protect(data);
    }
};

class TestProvider final : public IAuthenticationProvider {
public:
    automind::common::Result<VerifiedAuthentication> verify(std::string_view credentials) override {
        if (credentials == "bad")
            return automind::common::Result<VerifiedAuthentication>::failure(
                automind::common::Error::make(automind::common::ErrorCode::InvalidState, "rejected"));
        const std::string account = credentials == "user-b"
            ? "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa"
            : "123e4567-e89b-12d3-a456-426614174000";
        return automind::common::Result<VerifiedAuthentication>::success({
            account, "session-" + std::string(credentials), expiry});
    }
    TimePoint expiry = TimePoint{} + std::chrono::hours(25);
};

class TestObserver final : public IAccountSessionObserver {
public:
    automind::common::Result<void> clear_account_state() override {
        ++clear_count;
        active.clear();
        return automind::common::Result<void>::success();
    }
    automind::common::Result<void> activate_account(
        const AuthenticatedPrincipal& principal,
        const std::optional<AvatarAccountProfile>& profile) override {
        if (fail_activation)
            return automind::common::Result<void>::failure(
                automind::common::Error::make(automind::common::ErrorCode::InvalidState, "activation failed"));
        active = principal.account_id();
        selected_avatar = profile ? profile->selected_avatar_id : std::string{};
        return automind::common::Result<void>::success();
    }
    int clear_count{0};
    bool fail_activation{false};
    std::string active;
    std::string selected_avatar;
};
}

int main() {
    const auto now = TimePoint{} + std::chrono::hours(1);
    TestProvider provider;
    HostAuthenticationService authentication(provider);
    TestProtector protector;
    const auto root = automindai::test_support::unique_temp_path("automindai-session-coordinator-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    AvatarProfileRepository profiles(root, protector);
    TestObserver observer;
    AccountSessionCoordinator sessions(authentication, profiles, observer);

    // Startup-restored or stale runtime state must be cleared even though the
    // coordinator itself has no active principal yet.
    observer.active = "stale-startup-account";
    CHECK(sessions.sign_in("user-a", now));
    CHECK(observer.clear_count == 1);
    CHECK(sessions.active_account_id().has_value());
    CHECK(sessions.active_account_id().value() == "123e4567-e89b-12d3-a456-426614174000");
    CHECK(observer.active == "123e4567-e89b-12d3-a456-426614174000");

    CHECK(sessions.sign_in("user-b", now));
    CHECK(sessions.active_account_id().value() == "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa");
    CHECK(observer.clear_count == 2);
    CHECK(observer.active == "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa");

    CHECK(!sessions.sign_in("bad", now));
    CHECK(!sessions.active_account_id().has_value());
    CHECK(observer.active.empty());
    CHECK(observer.clear_count == 3);

    observer.fail_activation = true;
    CHECK(!sessions.sign_in("user-a", now));
    CHECK(!sessions.active_account_id().has_value());
    CHECK(observer.active.empty());

    observer.fail_activation = false;
    CHECK(sessions.sign_in("user-a", now));
    auto not_expired = sessions.expire_if_needed(now + std::chrono::hours(23));
    CHECK(not_expired && !not_expired.value());
    auto expired = sessions.expire_if_needed(now + std::chrono::hours(25));
    CHECK(expired && expired.value());
    CHECK(!sessions.active_account_id().has_value());
    CHECK(observer.active.empty());

    CHECK(sessions.sign_in("user-a", now));
    CHECK(sessions.sign_out());
    CHECK(!sessions.active_account_id().has_value());
    CHECK(observer.active.empty());

    // Sign-out must also clean stale state when no principal is registered.
    observer.active = "stale-startup-account";
    CHECK(sessions.sign_out());
    CHECK(observer.active.empty());
    CHECK(observer.clear_count == 10);

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return EXIT_FAILURE;
    std::cout << "All account session coordinator tests passed\n";
    return EXIT_SUCCESS;
}
