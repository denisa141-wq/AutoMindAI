#include "security/owner_account_store.hpp"

#include "common/error.hpp"

#include <array>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace automind::security {
namespace fs = std::filesystem;
namespace {
common::Error make_error(common::ErrorCode code, std::string message) {
    return common::Error::make(code, std::move(message));
}
bool valid_uuid(std::string_view value) noexcept {
    if (value.size() != 36U) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8U || i == 13U || i == 18U || i == 23U) {
            if (value[i] != '-') return false;
        } else {
            const char c = value[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F'))) return false;
        }
    }
    return true;
}
bool safe_directory(const fs::path& path) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    return !ec && !fs::is_symlink(status) && fs::is_directory(status);
}
}

ProtectedOwnerAccountStore::ProtectedOwnerAccountStore(
    fs::path file, const IAvatarProfileProtector& protector)
    : file_(std::move(file)), protector_(protector) {}

common::Result<std::optional<std::string>>
ProtectedOwnerAccountStore::owner_account_id() const {
    std::lock_guard lock(mutex_);
    std::error_code ec;
    if (!fs::exists(file_, ec)) {
        if (ec) return common::Result<std::optional<std::string>>::failure(
            make_error(common::ErrorCode::Io, "Cannot inspect protected owner record"));
        return common::Result<std::optional<std::string>>::success(std::nullopt);
    }
    const auto parent = file_.parent_path();
    if (!safe_directory(parent))
        return common::Result<std::optional<std::string>>::failure(
            make_error(common::ErrorCode::InvalidState, "Owner record directory is unsafe"));
    const auto status = fs::symlink_status(file_, ec);
    if (ec || fs::is_symlink(status) || !fs::is_regular_file(status))
        return common::Result<std::optional<std::string>>::failure(
            make_error(common::ErrorCode::InvalidState, "Owner record file is unsafe"));
    const auto size = fs::file_size(file_, ec);
    if (ec || size == 0U || size > 4096U)
        return common::Result<std::optional<std::string>>::failure(
            make_error(common::ErrorCode::Parse, "Owner record size is invalid"));
    std::ifstream input(file_, std::ios::binary);
    if (!input) return common::Result<std::optional<std::string>>::failure(
        make_error(common::ErrorCode::Io, "Cannot open protected owner record"));
    std::vector<std::uint8_t> encrypted((std::istreambuf_iterator<char>(input)), {});
    if (input.bad()) return common::Result<std::optional<std::string>>::failure(
        make_error(common::ErrorCode::Io, "Cannot read protected owner record"));
    auto plain = protector_.unprotect(encrypted);
    if (!plain) return common::Result<std::optional<std::string>>::failure(plain.error());
    const std::string payload(plain.value().begin(), plain.value().end());
    constexpr std::string_view prefix = "AUTOMINDAI_OWNER_1\n";
    if (!payload.starts_with(prefix)) return common::Result<std::optional<std::string>>::failure(
        make_error(common::ErrorCode::Parse, "Owner record format is invalid"));
    const std::string_view id(payload.data() + prefix.size(), payload.size() - prefix.size());
    if (!valid_uuid(id)) return common::Result<std::optional<std::string>>::failure(
        make_error(common::ErrorCode::Parse, "Owner account UUID is invalid"));
    return common::Result<std::optional<std::string>>::success(std::string(id));
}

common::Result<void> ProtectedOwnerAccountStore::initialize_owner(
    const AuthenticatedPrincipal& principal, std::string_view enrollment_proof,
    const IInitialOwnerEnrollmentAuthorizer& authorizer, TimePoint now) const {
    if (!principal.active_at(now) || !valid_uuid(principal.account_id()))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::InvalidState, "Active authenticated account required"));
    if (enrollment_proof.empty() || enrollment_proof.size() > 4096U)
        return common::Result<void>::failure(
            make_error(common::ErrorCode::InvalidArgument, "Owner enrollment proof is invalid"));
    auto authorized = authorizer.authorize_initial_owner(principal, enrollment_proof);
    if (!authorized) return common::Result<void>::failure(authorized.error());
    if (!authorized.value()) return common::Result<void>::failure(
        make_error(common::ErrorCode::InvalidState, "Initial owner enrollment was not authorized"));

    std::lock_guard lock(mutex_);
    std::error_code ec;
    fs::create_directories(file_.parent_path(), ec);
    if (ec || !safe_directory(file_.parent_path()))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot create a safe owner record directory"));
#ifndef _WIN32
    fs::permissions(file_.parent_path(), fs::perms::owner_all, fs::perm_options::replace, ec);
    if (ec) return common::Result<void>::failure(
        make_error(common::ErrorCode::Io, "Cannot restrict owner record directory permissions"));
#endif
    if (fs::exists(file_, ec) || ec)
        return common::Result<void>::failure(
            make_error(common::ErrorCode::AlreadyExists, "Owner account has already been initialized"));

    const std::string payload = "AUTOMINDAI_OWNER_1\n" + principal.account_id();
    const auto* begin = reinterpret_cast<const std::uint8_t*>(payload.data());
    auto encrypted = protector_.protect(std::span<const std::uint8_t>(begin, payload.size()));
    if (!encrypted) return common::Result<void>::failure(encrypted.error());

    const fs::path temporary = file_.parent_path() / (file_.filename().string() + ".pending");
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot create temporary owner record"));
        output.write(reinterpret_cast<const char*>(encrypted.value().data()),
                     static_cast<std::streamsize>(encrypted.value().size()));
        output.flush();
        if (!output.good()) {
            output.close();
            fs::remove(temporary, ec);
            return common::Result<void>::failure(
                make_error(common::ErrorCode::Io, "Cannot write temporary owner record"));
        }
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temporary, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::AlreadyExists,
                       "Owner record already exists or could not be published atomically"));
    }
#else
    // link() is an atomic create-if-absent operation: it cannot replace an
    // owner record created concurrently by another process.
    fs::create_hard_link(temporary, file_, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::AlreadyExists,
                       "Owner record already exists or could not be published atomically"));
    }
    fs::remove(temporary, ec);
#endif
    return common::Result<void>::success();
}

} // namespace automind::security
