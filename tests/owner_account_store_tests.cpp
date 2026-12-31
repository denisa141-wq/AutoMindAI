#include "security/owner_account_store.hpp"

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
        std::span<const std::uint8_t> data) const override { return protect(data); }
};

class TestProvider final : public IAuthenticationProvider {
public:
    automind::common::Result<VerifiedAuthentication> verify(std::string_view) override {
        return automind::common::Result<VerifiedAuthentication>::success(
            {account, "session", TimePoint{} + std::chrono::hours(24)});
    }
    std::string account{"123e4567-e89b-12d3-a456-426614174000"};
};

class TestEnrollment final : public IInitialOwnerEnrollmentAuthorizer {
public:
    automind::common::Result<bool> authorize_initial_owner(
        const AuthenticatedPrincipal&, std::string_view proof) const override {
        return automind::common::Result<bool>::success(allow && proof == "trusted-setup-proof");
    }
    bool allow{true};
};
}

int main() {
    const auto now = TimePoint{} + std::chrono::hours(1);
    TestProvider provider;
    HostAuthenticationService auth(provider);
    auto owner = auth.authenticate("valid", now);
    CHECK(owner);
    TestProtector protector;
    TestEnrollment enrollment;
    const auto root = automindai::test_support::unique_temp_path("automindai-owner-store-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    ProtectedOwnerAccountStore store(root / "owner.bin", protector);

    auto empty = store.owner_account_id();
    CHECK(empty && !empty.value());
    if (owner) {
        auto denied = store.initialize_owner(owner.value(), "wrong-proof", enrollment, now);
        CHECK(!denied);
        CHECK(!store.owner_account_id().value());
        auto initialized = store.initialize_owner(owner.value(), "trusted-setup-proof", enrollment, now);
        CHECK(initialized);
        auto loaded = store.owner_account_id();
        CHECK(loaded && loaded.value() && *loaded.value() == owner.value().account_id());
        auto duplicate = store.initialize_owner(owner.value(), "trusted-setup-proof", enrollment, now);
        CHECK(!duplicate);
    }

    provider.account = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
    auto other = auth.authenticate("valid", now);
    CHECK(other);
    if (other) {
        auto cannot_replace = store.initialize_owner(other.value(), "trusted-setup-proof", enrollment, now);
        CHECK(!cannot_replace);
        auto still_owner = store.owner_account_id();
        CHECK(still_owner && still_owner.value() &&
              *still_owner.value() == "123e4567-e89b-12d3-a456-426614174000");
    }

#ifndef _WIN32
    // A dangling symlink is still an existing destination and must not be
    // treated as an empty owner store.
    const auto symlink_root = root.parent_path() / "automindai-owner-symlink-tests";
    std::filesystem::remove_all(symlink_root, ec);
    std::filesystem::create_directories(symlink_root, ec);
    const auto dangling_record = symlink_root / "owner.bin";
    std::filesystem::create_symlink(symlink_root / "missing-target", dangling_record, ec);
    if (!ec && owner) {
        ProtectedOwnerAccountStore symlink_store(dangling_record, protector);
        CHECK(!symlink_store.owner_account_id());
        CHECK(!symlink_store.initialize_owner(owner.value(), "trusted-setup-proof", enrollment, now));
        CHECK(std::filesystem::is_symlink(std::filesystem::symlink_status(dangling_record)));
    }
    std::filesystem::remove_all(symlink_root, ec);

    // Reject a symlinked parent before attempting to inspect the owner record.
    const auto parent_target = symlink_root / "target";
    std::filesystem::create_directories(parent_target, ec);
    const auto parent_link = symlink_root / "linked-parent";
    std::filesystem::create_directory_symlink(parent_target, parent_link, ec);
    if (!ec) {
        ProtectedOwnerAccountStore parent_link_store(parent_link / "owner.bin", protector);
        CHECK(!parent_link_store.owner_account_id());
    }
    std::filesystem::remove_all(symlink_root, ec);
#endif

    // Separate store objects model independent processes racing to enroll the first owner.
    if (owner) {
        const auto race_root = root.parent_path() / "automindai-owner-store-race-tests";
        std::filesystem::remove_all(race_root, ec);
        std::atomic<int> winners{0};
        std::vector<std::thread> enrollments;
        for (int i = 0; i < 8; ++i) {
            enrollments.emplace_back([&] {
                ProtectedOwnerAccountStore concurrent_store(race_root / "owner.bin", protector);
                if (concurrent_store.initialize_owner(owner.value(), "trusted-setup-proof", enrollment, now))
                    winners.fetch_add(1, std::memory_order_relaxed);
            });
        }
        for (auto& enrollment_thread : enrollments) enrollment_thread.join();
        CHECK(winners == 1);
        ProtectedOwnerAccountStore final_store(race_root / "owner.bin", protector);
        auto race_owner = final_store.owner_account_id();
        CHECK(race_owner && race_owner.value() &&
              *race_owner.value() == owner.value().account_id());
        std::filesystem::remove_all(race_root, ec);
    }

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return EXIT_FAILURE;
    std::cout << "All protected owner account store tests passed\n";
    return EXIT_SUCCESS;
}
