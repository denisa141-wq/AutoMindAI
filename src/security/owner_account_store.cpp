#include "security/owner_account_store.hpp"

#include "common/error.hpp"
#include "security/secure_file_io.hpp"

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
    const auto parent = file_.parent_path().empty() ? fs::current_path() : file_.parent_path();
    const auto parent_status = fs::symlink_status(parent, ec);
    if (ec == std::errc::no_such_file_or_directory ||
        (!ec && parent_status.type() == fs::file_type::not_found))
        return common::Result<std::optional<std::string>>::success(std::nullopt);
    if (ec || fs::is_symlink(parent_status) || !fs::is_directory(parent_status))
        return common::Result<std::optional<std::string>>::failure(
            make_error(common::ErrorCode::InvalidState, "Owner record directory is unsafe"));

    // Inspect the parent before touching the record path. symlink_status on
    // the record alone does not protect a record reached through a symlinked
    // parent directory.
    const auto status = fs::symlink_status(file_, ec);
    if (ec == std::errc::no_such_file_or_directory ||
        (!ec && status.type() == fs::file_type::not_found))
        return common::Result<std::optional<std::string>>::success(std::nullopt);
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
    constexpr std::string_view prefix = "AUTOMINDAI_OWNER_1\\n";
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
    const auto parent = file_.parent_path().empty() ? fs::current_path() : file_.parent_path();
    fs::create_directories(parent, ec);
    if (ec || !safe_directory(parent))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot create a safe owner record directory"));
    auto directory_acl = detail::restrict_private_directory(parent);
    if (!directory_acl) return directory_acl;
    const auto existing_status = fs::symlink_status(file_, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot inspect owner record destination"));
    if (!ec && existing_status.type() != fs::file_type::not_found)
        return common::Result<void>::failure(
            make_error(common::ErrorCode::AlreadyExists,
                       "Owner record destination already exists or is a symbolic link"));
    ec.clear();

    const std::string payload = "AUTOMINDAI_OWNER_1\\n" + principal.account_id();
    const auto* begin = reinterpret_cast<const std::uint8_t*>(payload.data());
    auto encrypted = protector_.protect(std::span<const std::uint8_t>(begin, payload.size()));
    if (!encrypted) return common::Result<void>::failure(encrypted.error());

#ifdef _WIN32
    auto temporary_result = detail::write_unique_temporary(
        parent, file_.filename().string() + ".owner", encrypted.value());
    if (!temporary_result) return common::Result<void>::failure(temporary_result.error());
    const auto temporary = temporary_result.value();
    if (!MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temporary, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::AlreadyExists,
                       "Owner record already exists or could not be published atomically"));
    }
#else
    // O_EXCL makes creation atomic across independent processes and refuses
    // to replace an existing file or symbolic link. Writing directly avoids
    // relying on hard-link support, which is not guaranteed by every Android
    // app-private filesystem or storage backend.
    const int fd = ::open(file_.c_str(), O_WRONLY | O_CREAT | O_EXCL
#ifdef O_CLOEXEC
                          | O_CLOEXEC
#endif
                          , S_IRUSR | S_IWUSR);
    if (fd < 0)
        return common::Result<void>::failure(
            make_error(errno == EEXIST ? common::ErrorCode::AlreadyExists : common::ErrorCode::Io,
                       "Cannot exclusively create protected owner record"));

    bool ok = true;
    std::size_t offset = 0;
    while (offset < encrypted.value().size()) {
        const auto written = ::write(fd, encrypted.value().data() + offset,
                                     encrypted.value().size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            ok = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (ok && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (!ok) {
        fs::remove(file_, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot persist protected owner record"));
    }
#endif
    return common::Result<void>::success();
}

} // namespace automind::security
