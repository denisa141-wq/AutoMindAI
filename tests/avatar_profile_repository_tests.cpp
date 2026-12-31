#include "security/avatar_profile_repository.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <atomic>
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

class TestPrincipalFactory : public IAuthenticationProvider {
public:
    automind::common::Result<VerifiedAuthentication> verify(std::string_view) override {
        return automind::common::Result<VerifiedAuthentication>::success({
            account, "test-session", TimePoint{} + std::chrono::hours(48)});
    }
    std::string account{"123e4567-e89b-12d3-a456-426614174000"};
};
}

int main() {
    const auto now = TimePoint{} + std::chrono::hours(1);
    TestPrincipalFactory provider;
    HostAuthenticationService auth(provider);
    auto first = auth.authenticate("test", now);
    CHECK(first);
    TestProtector protector;
    const auto root = automindai::test_support::unique_temp_path("automindai-avatar-profile-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    AvatarProfileRepository repository(root, protector);
    if (first) {
        auto absent = repository.load(first.value(), now);
        CHECK(absent && !absent.value());
    }

    AvatarAccountProfile profile{"silver-female", "E", true, true, "silver-female"};
    CHECK(first && repository.save(first.value(), profile, now));
    if (first) {
        auto loaded = repository.load(first.value(), now);
        CHECK(loaded && loaded.value().has_value());
        if (loaded && loaded.value()) {
            CHECK(loaded.value()->selected_avatar_id == "silver-female");
            CHECK(loaded.value()->capability_preference == "E");
            CHECK(loaded.value()->last_known_good_avatar_id == "silver-female");
        }
    }

    provider.account = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
    auto second = auth.authenticate("test", now);
    CHECK(second);
    if (second) {
        auto isolated = repository.load(second.value(), now);
        CHECK(isolated && !isolated.value().has_value());
    }

    // Independent repository instances must not collide on a shared temporary filename.
    std::atomic<int> concurrent_successes{0};
    std::vector<std::thread> writers;
    for (int i = 0; i < 8; ++i) {
        writers.emplace_back([&, i] {
            AvatarProfileRepository concurrent_repository(root, protector);
            AvatarAccountProfile concurrent_profile{
                "avatar-" + std::to_string(i), "E", true, true, "avatar-" + std::to_string(i)};
            if (first && concurrent_repository.save(first.value(), concurrent_profile, now))
                concurrent_successes.fetch_add(1, std::memory_order_relaxed);
        });
    }
    for (auto& writer : writers) writer.join();
    CHECK(concurrent_successes == 8);
    if (first) {
        auto after_concurrent_writes = repository.load(first.value(), now);
        CHECK(after_concurrent_writes && after_concurrent_writes.value().has_value());
        if (after_concurrent_writes && after_concurrent_writes.value())
            CHECK(after_concurrent_writes.value()->selected_avatar_id.starts_with("avatar-"));
    }

    // A symlinked account directory must never be treated as another account's store.
    if (second) {
        const auto outside = root.parent_path() / "automindai-avatar-profile-outside";
        std::filesystem::create_directories(outside, ec);
        const auto linked = root / second.value().account_id();
        std::filesystem::create_directory_symlink(outside, linked, ec);
        if (!ec) {
            auto symlink_profile = repository.load(second.value(), now);
            CHECK(!symlink_profile);
            std::filesystem::remove(linked, ec);
        }
        std::filesystem::remove_all(outside, ec);
    }

#ifndef _WIN32
    // Dangling symlinks must be rejected, not mistaken for missing profiles.
    const auto dangling_root = root.parent_path() / "automindai-avatar-profile-dangling-root";
    std::filesystem::remove_all(dangling_root, ec);
    std::filesystem::create_symlink(dangling_root / "missing-target", dangling_root, ec);
    if (!ec && first) {
        AvatarProfileRepository dangling_root_repository(dangling_root, protector);
        CHECK(!dangling_root_repository.load(first.value(), now));
    }
    std::filesystem::remove(dangling_root, ec);

    const auto dangling_account_root = root.parent_path() / "automindai-avatar-profile-dangling-account";
    std::filesystem::remove_all(dangling_account_root, ec);
    std::filesystem::create_directories(dangling_account_root, ec);
    const auto dangling_account = dangling_account_root / "123e4567-e89b-12d3-a456-426614174000";
    std::filesystem::create_symlink(dangling_account_root / "missing-account-target",
                                    dangling_account, ec);
    if (!ec && first) {
        AvatarProfileRepository dangling_account_repository(dangling_account_root, protector);
        CHECK(!dangling_account_repository.load(first.value(), now));
    }
    std::filesystem::remove_all(dangling_account_root, ec);
#endif

    AvatarAccountProfile invalid{"../other-account", "E", true, true, ""};
    CHECK(first && !repository.save(first.value(), invalid, now));
    if (first) {
        auto expired = repository.load(first.value(), TimePoint{} + std::chrono::hours(49));
        CHECK(!expired);
    }

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return EXIT_FAILURE;
    std::cout << "All avatar profile repository tests passed\n";
    return EXIT_SUCCESS;
}
