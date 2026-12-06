#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace automind::ai {

enum class DataAction : std::uint8_t { Read = 0, Write = 1, Export = 2, Delete = 3, Train = 4 };
enum class ConsentPurpose : std::uint8_t { Memory = 0, Knowledge = 1, ModelTraining = 2, VoiceProcessing = 3, Telemetry = 4 };

struct PermissionGrant {
    std::string subject;
    std::string resource;
    DataAction action{DataAction::Read};
    std::int64_t expires_at_utc{0}; // 0 means no expiry
};

struct ConsentRecord {
    std::string subject;
    ConsentPurpose purpose{ConsentPurpose::Memory};
    bool granted{false};
    std::int64_t changed_at_utc{0};
};

struct GovernanceResult {
    bool success{false};
    std::string error;
};

class DataGovernance final {
public:
    explicit DataGovernance(std::filesystem::path file_path);

    GovernanceResult load();
    GovernanceResult grant(PermissionGrant grant);
    GovernanceResult revoke(const std::string& subject, const std::string& resource, DataAction action);
    bool authorize(const std::string& subject, const std::string& resource,
                   DataAction action, std::int64_t now_utc) const;

    GovernanceResult set_consent(ConsentRecord consent);
    bool has_consent(const std::string& subject, ConsentPurpose purpose) const;
    GovernanceResult revoke_consent(const std::string& subject, ConsentPurpose purpose,
                                   std::int64_t changed_at_utc);
    std::vector<PermissionGrant> permissions() const;
    std::vector<ConsentRecord> consents() const;

private:
    GovernanceResult persist_locked();
    static bool valid_permission(const PermissionGrant& grant, std::string& error);
    static bool valid_consent(const ConsentRecord& consent, std::string& error);

    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<PermissionGrant> permissions_;
    std::vector<ConsentRecord> consents_;
};

} // namespace automind::ai
