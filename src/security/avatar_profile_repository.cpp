#include "security/avatar_profile_repository.hpp"

#include "common/error.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

namespace automind::security {
namespace fs = std::filesystem;
namespace {
common::Error make_error(common::ErrorCode code, std::string message) {
    return common::Error::make(code, std::move(message));
}
common::Result<std::vector<std::uint8_t>> failure(common::ErrorCode code, std::string message) {
    return common::Result<std::vector<std::uint8_t>>::failure(make_error(code, std::move(message)));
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
bool safe_id(std::string_view value) noexcept {
    return value.size() <= 96U && std::all_of(value.begin(), value.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    });
}
void append_field(std::string& out, std::string_view field) {
    out += std::to_string(field.size());
    out += ':';
    out.append(field);
    out += '\n';
}
std::optional<std::string> read_field(std::string_view bytes, std::size_t& offset) {
    const auto colon = bytes.find(':', offset);
    if (colon == std::string_view::npos) return std::nullopt;
    std::size_t length = 0;
    const auto parsed = std::from_chars(bytes.data() + offset, bytes.data() + colon, length);
    if (parsed.ec != std::errc{} || parsed.ptr != bytes.data() + colon || length > 4096U)
        return std::nullopt;
    offset = colon + 1U;
    if (length > bytes.size() - offset || offset + length >= bytes.size() ||
        bytes[offset + length] != '\n') return std::nullopt;
    std::string result(bytes.substr(offset, length));
    offset += length + 1U;
    return result;
}
std::string serialize(const AvatarAccountProfile& profile) {
    std::string out = "AUTOMINDAI_AVATAR_PROFILE_1\n";
    append_field(out, profile.selected_avatar_id);
    append_field(out, profile.capability_preference);
    append_field(out, profile.expressions_enabled ? "1" : "0");
    append_field(out, profile.animations_enabled ? "1" : "0");
    append_field(out, profile.last_known_good_avatar_id);
    return out;
}
std::optional<AvatarAccountProfile> deserialize(std::string_view bytes) {
    constexpr std::string_view magic = "AUTOMINDAI_AVATAR_PROFILE_1\n";
    if (!bytes.starts_with(magic)) return std::nullopt;
    std::size_t offset = magic.size();
    auto selected = read_field(bytes, offset);
    auto capability = read_field(bytes, offset);
    auto expressions = read_field(bytes, offset);
    auto animations = read_field(bytes, offset);
    auto last_good = read_field(bytes, offset);
    if (!selected || !capability || !expressions || !animations || !last_good ||
        offset != bytes.size() || (*expressions != "0" && *expressions != "1") ||
        (*animations != "0" && *animations != "1")) return std::nullopt;
    AvatarAccountProfile result{*selected, *capability, *expressions == "1",
                                *animations == "1", *last_good};
    if (!result.validate()) return std::nullopt;
    return result;
}
bool safe_account_directory(const fs::path& path) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    return !ec && !fs::is_symlink(status) && fs::is_directory(status);
}
} // namespace

bool AvatarAccountProfile::validate() const noexcept {
    const bool capability_ok = capability_preference == "A" || capability_preference == "B" ||
        capability_preference == "C" || capability_preference == "D" || capability_preference == "E";
    return !selected_avatar_id.empty() && safe_id(selected_avatar_id) && capability_ok &&
           (last_known_good_avatar_id.empty() || safe_id(last_known_good_avatar_id));
}

common::Result<std::vector<std::uint8_t>> PlatformAvatarProfileProtector::protect(
    std::span<const std::uint8_t> plaintext) const {
#ifdef _WIN32
    if (plaintext.empty() || plaintext.size() > 1024U * 1024U)
        return failure(common::ErrorCode::InvalidArgument, "Avatar profile payload size is invalid");
    DATA_BLOB input{static_cast<DWORD>(plaintext.size()),
        const_cast<BYTE*>(reinterpret_cast<const BYTE*>(plaintext.data()))};
    DATA_BLOB output{};
    if (!CryptProtectData(&input, L"AutoMindAI avatar profile", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &output))
        return failure(common::ErrorCode::Io, "Windows DPAPI could not protect avatar profile");
    std::vector<std::uint8_t> result(output.pbData, output.pbData + output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return common::Result<std::vector<std::uint8_t>>::success(std::move(result));
#else
    (void)plaintext;
    return failure(common::ErrorCode::InvalidState,
                   "No native secure avatar-profile protector is implemented for this platform");
#endif
}

common::Result<std::vector<std::uint8_t>> PlatformAvatarProfileProtector::unprotect(
    std::span<const std::uint8_t> ciphertext) const {
#ifdef _WIN32
    if (ciphertext.empty() || ciphertext.size() > 1024U * 1024U)
        return failure(common::ErrorCode::InvalidArgument, "Encrypted avatar profile size is invalid");
    DATA_BLOB input{static_cast<DWORD>(ciphertext.size()),
        const_cast<BYTE*>(reinterpret_cast<const BYTE*>(ciphertext.data()))};
    DATA_BLOB output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output))
        return failure(common::ErrorCode::InvalidState, "Windows DPAPI could not unlock avatar profile");
    std::vector<std::uint8_t> result(output.pbData, output.pbData + output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return common::Result<std::vector<std::uint8_t>>::success(std::move(result));
#else
    (void)ciphertext;
    return failure(common::ErrorCode::InvalidState,
                   "No native secure avatar-profile protector is implemented for this platform");
#endif
}

AvatarProfileRepository::AvatarProfileRepository(fs::path root,
    const IAvatarProfileProtector& protector)
    : root_(std::move(root)), protector_(protector) {}

fs::path AvatarProfileRepository::profile_path(const std::string& account_id) const {
    return root_ / account_id / "avatar-profile.bin";
}

common::Result<std::optional<AvatarAccountProfile>> AvatarProfileRepository::load(
    const AuthenticatedPrincipal& principal, TimePoint now) const {
    if (!principal.active_at(now) || !valid_uuid(principal.account_id()))
        return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::InvalidState, "Active authenticated account required"));
    std::lock_guard lock(mutex_);
    std::error_code ec;
    if (!fs::exists(root_, ec)) {
        if (ec) return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::Io, "Cannot inspect avatar profile root"));
        return common::Result<std::optional<AvatarAccountProfile>>::success(std::nullopt);
    }
    const auto root_status = fs::symlink_status(root_, ec);
    if (ec || fs::is_symlink(root_status) || !fs::is_directory(root_status))
        return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::InvalidState, "Avatar profile root is unsafe"));
    const auto directory = root_ / principal.account_id();
    if (!fs::exists(directory, ec)) {
        if (ec) return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::Io, "Cannot inspect account profile directory"));
        return common::Result<std::optional<AvatarAccountProfile>>::success(std::nullopt);
    }
    if (!safe_account_directory(directory))
        return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::InvalidState, "Account profile directory is unsafe"));
    const auto path = profile_path(principal.account_id());
    const auto status = fs::symlink_status(path, ec);
    if (ec == std::errc::no_such_file_or_directory)
        return common::Result<std::optional<AvatarAccountProfile>>::success(std::nullopt);
    if (ec || fs::is_symlink(status) || !fs::is_regular_file(status))
        return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::InvalidState, "Avatar profile file is unsafe"));
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0U || size > 1024U * 1024U)
        return common::Result<std::optional<AvatarAccountProfile>>::failure(
            make_error(common::ErrorCode::Parse, "Avatar profile file size is invalid"));
    std::ifstream input(path, std::ios::binary);
    if (!input) return common::Result<std::optional<AvatarAccountProfile>>::failure(
        make_error(common::ErrorCode::Io, "Cannot open avatar profile"));
    std::vector<std::uint8_t> encrypted((std::istreambuf_iterator<char>(input)), {});
    if (input.bad()) return common::Result<std::optional<AvatarAccountProfile>>::failure(
        make_error(common::ErrorCode::Io, "Cannot read avatar profile"));
    auto plain = protector_.unprotect(encrypted);
    if (!plain) return common::Result<std::optional<AvatarAccountProfile>>::failure(plain.error());
    const std::string payload(plain.value().begin(), plain.value().end());
    auto profile = deserialize(payload);
    if (!profile) return common::Result<std::optional<AvatarAccountProfile>>::failure(
        make_error(common::ErrorCode::Parse, "Avatar profile is malformed or unsupported"));
    return common::Result<std::optional<AvatarAccountProfile>>::success(std::move(profile));
}

common::Result<void> AvatarProfileRepository::save(
    const AuthenticatedPrincipal& principal, const AvatarAccountProfile& profile, TimePoint now) const {
    if (!principal.active_at(now) || !valid_uuid(principal.account_id()))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::InvalidState, "Active authenticated account required"));
    if (!profile.validate())
        return common::Result<void>::failure(
            make_error(common::ErrorCode::InvalidArgument, "Avatar profile fields are invalid"));
    std::lock_guard lock(mutex_);
    std::error_code ec;
    fs::create_directories(root_, ec);
    if (ec || !fs::is_directory(root_, ec) || fs::is_symlink(fs::symlink_status(root_, ec)))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Avatar profile root is unavailable or unsafe"));
    const auto directory = root_ / principal.account_id();
    fs::create_directories(directory, ec);
    if (ec || !safe_account_directory(directory))
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot create a safe account profile directory"));
#ifndef _WIN32
    fs::permissions(directory, fs::perms::owner_all, fs::perm_options::replace, ec);
    if (ec) return common::Result<void>::failure(
        make_error(common::ErrorCode::Io, "Cannot restrict account profile directory permissions"));
#endif
    const auto payload = serialize(profile);
    const auto* begin = reinterpret_cast<const std::uint8_t*>(payload.data());
    auto encrypted = protector_.protect(std::span<const std::uint8_t>(begin, payload.size()));
    if (!encrypted) return common::Result<void>::failure(encrypted.error());
    const auto destination = profile_path(principal.account_id());
    const auto temporary = directory / "avatar-profile.tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot create temporary avatar profile"));
        output.write(reinterpret_cast<const char*>(encrypted.value().data()),
                     static_cast<std::streamsize>(encrypted.value().size()));
        output.flush();
        if (!output.good()) {
            output.close();
            fs::remove(temporary, ec);
            return common::Result<void>::failure(
                make_error(common::ErrorCode::Io, "Cannot write temporary avatar profile"));
        }
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temporary, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot atomically publish avatar profile"));
    }
#else
    fs::rename(temporary, destination, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return common::Result<void>::failure(
            make_error(common::ErrorCode::Io, "Cannot atomically publish avatar profile"));
    }
#endif
    return common::Result<void>::success();
}

} // namespace automind::security
