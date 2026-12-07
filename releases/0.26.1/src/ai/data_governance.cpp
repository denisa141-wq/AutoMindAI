#include "ai/data_governance.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace automind::ai {
namespace {
constexpr std::array<char, 8> kMagic{'A','M','D','G','O','V','1','\0'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMaxEntries = 100000;
constexpr std::uint32_t kMaxString = 4096;
constexpr std::uintmax_t kMaxFile = 16U * 1024U * 1024U;

void put_u32(std::vector<unsigned char>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<unsigned char>((value >> (i * 8U)) & 0xffU));
}
void put_u64(std::vector<unsigned char>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) out.push_back(static_cast<unsigned char>((value >> (i * 8U)) & 0xffU));
}
void put_string(std::vector<unsigned char>& out, const std::string& value) {
    put_u32(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}
std::uint64_t hash_bytes(const std::vector<unsigned char>& bytes) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto byte : bytes) { hash ^= byte; hash *= 1099511628211ULL; }
    return hash;
}
class Reader final {
public:
    explicit Reader(const std::vector<unsigned char>& data) : data_(data) {}
    bool u32(std::uint32_t& value) {
        if (remaining() < 4) return false;
        value = 0;
        for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool u64(std::uint64_t& value) {
        if (remaining() < 8) return false;
        value = 0;
        for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool string(std::string& value) {
        std::uint32_t size = 0;
        if (!u32(size) || size == 0 || size > kMaxString || remaining() < size) return false;
        value.assign(reinterpret_cast<const char*>(data_.data() + pos_), size);
        pos_ += size;
        return true;
    }
    std::size_t remaining() const { return data_.size() - pos_; }
private:
    const std::vector<unsigned char>& data_;
    std::size_t pos_{0};
};
} // namespace

DataGovernance::DataGovernance(std::filesystem::path file_path) : file_path_(std::move(file_path)) {}

bool DataGovernance::valid_permission(const PermissionGrant& grant, std::string& error) {
    if (grant.subject.empty() || grant.subject.size() > kMaxString ||
        grant.resource.empty() || grant.resource.size() > kMaxString) {
        error = "Permission subject and resource must contain 1..4096 bytes"; return false;
    }
    if (static_cast<unsigned>(grant.action) > static_cast<unsigned>(DataAction::Train)) {
        error = "Invalid permission action"; return false;
    }
    if (grant.expires_at_utc < 0) {
        error = "Permission expiry must be zero or a positive UTC timestamp"; return false;
    }
    return true;
}
bool DataGovernance::valid_consent(const ConsentRecord& consent, std::string& error) {
    if (consent.subject.empty() || consent.subject.size() > kMaxString) {
        error = "Consent subject must contain 1..4096 bytes"; return false;
    }
    if (static_cast<unsigned>(consent.purpose) > static_cast<unsigned>(ConsentPurpose::Telemetry)) {
        error = "Invalid consent purpose"; return false;
    }
    if (consent.changed_at_utc < 0) {
        error = "Consent timestamp must be a non-negative UTC timestamp"; return false;
    }
    return true;
}

GovernanceResult DataGovernance::load() {
    std::lock_guard lock(mutex_);
    if (file_path_.empty()) return {false, "Governance path must not be empty"};
    std::error_code ec;
    if (!std::filesystem::exists(file_path_, ec)) {
        if (ec) return {false, "Cannot inspect governance file: " + ec.message()};
        permissions_.clear(); consents_.clear(); return {true, {}};
    }
    const auto size = std::filesystem::file_size(file_path_, ec);
    if (ec || size < kMagic.size() + 16 || size > kMaxFile) return {false, "Invalid governance file size"};
    std::ifstream in(file_path_, std::ios::binary);
    if (!in) return {false, "Cannot open governance file"};
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) return {false, "Invalid governance header"};
    std::vector<unsigned char> payload(bytes.begin() + static_cast<std::ptrdiff_t>(kMagic.size()), bytes.end() - 8);
    std::vector<unsigned char> hash_data(bytes.end() - 8, bytes.end());
    Reader hash_reader(hash_data); std::uint64_t stored_hash = 0;
    if (!hash_reader.u64(stored_hash) || stored_hash != hash_bytes(payload)) return {false, "Governance checksum mismatch"};
    Reader reader(payload); std::uint32_t version = 0, permission_count = 0, consent_count = 0;
    if (!reader.u32(version) || version != kVersion || !reader.u32(permission_count) || permission_count > kMaxEntries ||
        !reader.u32(consent_count) || consent_count > kMaxEntries) return {false, "Unsupported governance format or entry count"};
    std::vector<PermissionGrant> permissions; std::vector<ConsentRecord> consents;
    permissions.reserve(permission_count); consents.reserve(consent_count);
    for (std::uint32_t i = 0; i < permission_count; ++i) {
        PermissionGrant item; std::uint32_t action = 0; std::uint64_t expiry = 0;
        if (!reader.string(item.subject) || !reader.string(item.resource) || !reader.u32(action) || action > 4 || !reader.u64(expiry))
            return {false, "Malformed permission entry"};
        if (expiry > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            return {false, "Permission expiry timestamp is out of range"};
        item.action = static_cast<DataAction>(action); item.expires_at_utc = static_cast<std::int64_t>(expiry);
        std::string error; if (!valid_permission(item, error)) return {false, error};
        permissions.push_back(std::move(item));
    }
    for (std::uint32_t i = 0; i < consent_count; ++i) {
        ConsentRecord item; std::uint32_t purpose = 0, granted = 0; std::uint64_t changed = 0;
        if (!reader.string(item.subject) || !reader.u32(purpose) || purpose > 4 || !reader.u32(granted) || granted > 1 || !reader.u64(changed))
            return {false, "Malformed consent entry"};
        if (changed > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            return {false, "Consent timestamp is out of range"};
        item.purpose = static_cast<ConsentPurpose>(purpose); item.granted = granted != 0;
        item.changed_at_utc = static_cast<std::int64_t>(changed);
        std::string error; if (!valid_consent(item, error)) return {false, error};
        consents.push_back(std::move(item));
    }
    if (reader.remaining() != 0) return {false, "Unexpected trailing governance data"};
    permissions_ = std::move(permissions); consents_ = std::move(consents); return {true, {}};
}

GovernanceResult DataGovernance::persist_locked() {
    if (file_path_.empty()) return {false, "Governance path must not be empty"};
    if (permissions_.size() > kMaxEntries || consents_.size() > kMaxEntries) return {false, "Governance entry limit exceeded"};
    std::vector<unsigned char> payload; put_u32(payload, kVersion);
    put_u32(payload, static_cast<std::uint32_t>(permissions_.size()));
    put_u32(payload, static_cast<std::uint32_t>(consents_.size()));
    for (const auto& item : permissions_) {
        put_string(payload, item.subject); put_string(payload, item.resource);
        put_u32(payload, static_cast<std::uint32_t>(item.action)); put_u64(payload, static_cast<std::uint64_t>(item.expires_at_utc));
    }
    for (const auto& item : consents_) {
        put_string(payload, item.subject); put_u32(payload, static_cast<std::uint32_t>(item.purpose));
        put_u32(payload, item.granted ? 1U : 0U); put_u64(payload, static_cast<std::uint64_t>(item.changed_at_utc));
    }
    std::vector<unsigned char> file(kMagic.begin(), kMagic.end());
    file.insert(file.end(), payload.begin(), payload.end());
    const auto hash = hash_bytes(payload); put_u64(file, hash);
    if (file.size() > kMaxFile) return {false, "Governance file exceeds 16 MiB"};
    std::error_code ec; const auto parent = file_path_.parent_path();
    if (!parent.empty()) { std::filesystem::create_directories(parent, ec); if (ec) return {false, "Cannot create governance directory"}; }
    auto temp = file_path_; temp += ".tmp";
    { std::ofstream out(temp, std::ios::binary | std::ios::trunc); if (!out) return {false, "Cannot create governance temporary file"};
      out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size())); out.flush();
      if (!out) { out.close(); std::filesystem::remove(temp, ec); return {false, "Cannot write governance file"}; } }
    std::filesystem::rename(temp, file_path_, ec);
    if (ec && std::filesystem::exists(file_path_)) {
        auto backup = file_path_; backup += ".bak"; std::error_code bec; std::filesystem::remove(backup, bec); bec.clear();
        std::filesystem::rename(file_path_, backup, bec);
        if (!bec) { ec.clear(); std::filesystem::rename(temp, file_path_, ec);
            if (ec) { std::error_code restore; std::filesystem::rename(backup, file_path_, restore); }
            else { std::error_code cleanup; std::filesystem::remove(backup, cleanup); } }
    }
    if (ec) { std::filesystem::remove(temp, ec); return {false, "Cannot publish governance file"}; }
    return {true, {}};
}

GovernanceResult DataGovernance::grant(PermissionGrant grant_value) {
    std::string error; if (!valid_permission(grant_value, error)) return {false, error};
    std::lock_guard lock(mutex_); auto next = permissions_;
    const auto it = std::find_if(next.begin(), next.end(), [&](const auto& item) {
        return item.subject == grant_value.subject && item.resource == grant_value.resource && item.action == grant_value.action;
    });
    if (it == next.end()) next.push_back(std::move(grant_value)); else *it = std::move(grant_value);
    auto old = std::move(permissions_); permissions_ = std::move(next); auto result = persist_locked();
    if (!result.success) { permissions_ = std::move(old); }
    return result;
}
GovernanceResult DataGovernance::revoke(const std::string& subject, const std::string& resource, DataAction action) {
    std::lock_guard lock(mutex_); auto next = permissions_;
    const auto old_size = next.size();
    next.erase(std::remove_if(next.begin(), next.end(), [&](const auto& item) {
        return item.subject == subject && item.resource == resource && item.action == action;
    }), next.end());
    if (next.size() == old_size) return {false, "Permission not found"};
    auto old = std::move(permissions_); permissions_ = std::move(next); auto result = persist_locked();
    if (!result.success) { permissions_ = std::move(old); }
    return result;
}
bool DataGovernance::authorize(const std::string& subject, const std::string& resource,
                                DataAction action, std::int64_t now_utc) const {
    std::lock_guard lock(mutex_);
    return std::any_of(permissions_.begin(), permissions_.end(), [&](const auto& item) {
        const bool subject_match = item.subject == subject || item.subject == "*";
        const bool resource_match = item.resource == resource || item.resource == "*";
        return subject_match && resource_match && item.action == action &&
               (item.expires_at_utc == 0 || now_utc < item.expires_at_utc);
    });
}
GovernanceResult DataGovernance::set_consent(ConsentRecord consent) {
    std::string error; if (!valid_consent(consent, error)) return {false, error};
    std::lock_guard lock(mutex_); auto next = consents_;
    const auto it = std::find_if(next.begin(), next.end(), [&](const auto& item) {
        return item.subject == consent.subject && item.purpose == consent.purpose;
    });
    if (it == next.end()) next.push_back(std::move(consent)); else *it = std::move(consent);
    auto old = std::move(consents_); consents_ = std::move(next); auto result = persist_locked();
    if (!result.success) { consents_ = std::move(old); }
    return result;
}
bool DataGovernance::has_consent(const std::string& subject, ConsentPurpose purpose) const {
    std::lock_guard lock(mutex_);
    const auto it = std::find_if(consents_.begin(), consents_.end(), [&](const auto& item) {
        return item.subject == subject && item.purpose == purpose;
    });
    return it != consents_.end() && it->granted;
}
GovernanceResult DataGovernance::revoke_consent(const std::string& subject, ConsentPurpose purpose,
                                                 std::int64_t changed_at_utc) {
    return set_consent({subject, purpose, false, changed_at_utc});
}
std::vector<PermissionGrant> DataGovernance::permissions() const { std::lock_guard lock(mutex_); return permissions_; }
std::vector<ConsentRecord> DataGovernance::consents() const { std::lock_guard lock(mutex_); return consents_; }

} // namespace automind::ai
