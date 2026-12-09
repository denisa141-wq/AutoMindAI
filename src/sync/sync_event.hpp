#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace automind::sync {
inline constexpr std::uint32_t kSchemaVersion = 1;
inline constexpr std::size_t kMaxPayloadBytes = 256U * 1024U;

struct SyncEvent {
    std::uint32_t schema_version{kSchemaVersion};
    std::string event_id, device_id;
    std::uint64_t device_sequence{0};
    std::string event_type, created_at_utc, content_hash, scope, consent_ref;
    std::string sender_key_id, sender_signature, payload_json;
};

// Production implementations must use trusted crypto, JSON and authorization services.
class SyncEventSecurityVerifier {
public:
    virtual ~SyncEventSecurityVerifier() = default;
    [[nodiscard]] virtual bool verify_payload_digest(const SyncEvent&) const = 0;
    [[nodiscard]] virtual bool is_valid_json(const std::string&) const = 0;
    [[nodiscard]] virtual bool verify_sender_signature(const SyncEvent&) const = 0;
    [[nodiscard]] virtual bool authorize_consent(const SyncEvent&) const = 0;
};

enum class EventStatus { Accepted, Duplicate, Invalid, SequenceGap };
struct EventResult {
    EventStatus status{EventStatus::Invalid};
    std::string error;
    std::uint64_t expected_sequence{0};
};

// Fail-closed: absent verifier rejects the event.
[[nodiscard]] EventResult validate_event(
    const SyncEvent& event, const SyncEventSecurityVerifier* verifier = nullptr);

class SyncInbox final {
public:
    SyncInbox() = default;
    explicit SyncInbox(const SyncEventSecurityVerifier& verifier) : verifier_(&verifier) {}
    // Prevent storing a pointer to a temporary verifier that would immediately dangle.
    SyncInbox(SyncEventSecurityVerifier&&) = delete;
    SyncInbox(const SyncEventSecurityVerifier&&) = delete;
    [[nodiscard]] EventResult accept(const SyncEvent& event);
    [[nodiscard]] std::uint64_t last_sequence(const std::string& device_id) const;
    [[nodiscard]] std::size_t event_count() const;
private:
    const SyncEventSecurityVerifier* verifier_{nullptr}; // non-owning; outlive inbox
    mutable std::mutex mutex_;
    std::unordered_set<std::string> event_ids_;
    std::unordered_map<std::string, std::uint64_t> last_sequences_;
};
} // namespace automind::sync
