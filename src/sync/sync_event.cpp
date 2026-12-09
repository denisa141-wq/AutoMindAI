#include "sync_event.hpp"
#include <algorithm>
#include <cctype>
#include <limits>

namespace automind::sync {
namespace {
bool is_uuid(const std::string& value) {
    if (value.size() != 36U) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8U || i == 13U || i == 18U || i == 23U) {
            if (value[i] != '-') return false;
        } else if (!std::isxdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
}
bool is_safe_identifier(const std::string& value) {
    if (value.empty() || value.size() > 128U) return false;
    return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.';
    });
}
bool is_sha256_hex(const std::string& value) {
    return value.size() == 64U &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return std::isxdigit(ch) != 0;
        });
}
bool is_known_event_type(const std::string& value) {
    return value == "knowledge.upsert" || value == "knowledge.revoke" ||
           value == "knowledge.review" || value == "attachment.manifest";
}
bool is_known_scope(const std::string& value) {
    return value == "private" || value == "selected_devices" ||
           value == "all_paired_devices";
}
EventResult invalid(const char* message) {
    return {EventStatus::Invalid, message, 0};
}
} // namespace

EventResult validate_event(const SyncEvent& event, const SyncEventSecurityVerifier* verifier) {
    if (event.schema_version != kSchemaVersion) return invalid("Unsupported sync schema version");
    if (!is_uuid(event.event_id)) return invalid("event_id must be a UUID");
    if (!is_safe_identifier(event.device_id)) return invalid("Invalid device_id");
    if (event.device_sequence == 0U ||
        event.device_sequence > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return invalid("Invalid device sequence");
    if (!is_known_event_type(event.event_type)) return invalid("Unknown event type");
    if (event.created_at_utc.empty() || event.created_at_utc.size() > 40U)
        return invalid("Invalid created_at_utc");
    if (!is_sha256_hex(event.content_hash))
        return invalid("content_hash must be 64 hexadecimal characters");
    if (!is_known_scope(event.scope)) return invalid("Unknown sharing scope");
    if (event.scope != "private" && event.consent_ref.empty())
        return invalid("Shared events require an explicit consent reference");
    if (event.consent_ref.size() > 128U) return invalid("consent_ref is too long");
    if (!is_safe_identifier(event.sender_key_id)) return invalid("Invalid sender_key_id");
    if (event.sender_signature.empty() || event.sender_signature.size() > 2048U)
        return invalid("Missing or oversized sender signature");
    if (event.payload_json.empty() || event.payload_json.size() > kMaxPayloadBytes)
        return invalid("Payload is empty or exceeds the size limit");
    if (verifier == nullptr) return invalid("No trusted sync security verifier is configured");
    // A verifier is part of the untrusted-input boundary: implementation or
    // crypto/parser failures must reject the event rather than escape accept().
    try {
        if (!verifier->is_valid_json(event.payload_json))
            return invalid("Payload is not valid JSON");
        if (!verifier->verify_payload_digest(event))
            return invalid("Payload SHA-256 digest mismatch");
        if (!verifier->verify_sender_signature(event))
            return invalid("Sender signature or device authentication failed");
        if (event.scope != "private" && !verifier->authorize_consent(event))
            return invalid("Sharing consent is missing, revoked, foreign or out of scope");
    } catch (...) {
        return invalid("Sync security verifier failed");
    }
    return {EventStatus::Accepted, {}, 0};
}

EventResult SyncInbox::accept(const SyncEvent& event) {
    const auto validation = validate_event(event, verifier_.get());
    if (validation.status != EventStatus::Accepted) return validation;
    std::lock_guard<std::mutex> lock(mutex_);
    if (event_ids_.contains(event.event_id)) return {EventStatus::Duplicate, {}, 0};
    const auto found = last_sequences_.find(event.device_id);
    const std::uint64_t previous = found == last_sequences_.end() ? 0U : found->second;
    if (previous == std::numeric_limits<std::uint64_t>::max() ||
        event.device_sequence != previous + 1U)
        return {EventStatus::SequenceGap, "Device sequence is not the next expected value", previous + 1U};
    event_ids_.insert(event.event_id);
    last_sequences_[event.device_id] = event.device_sequence;
    return {EventStatus::Accepted, {}, 0};
}
std::uint64_t SyncInbox::last_sequence(const std::string& device_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = last_sequences_.find(device_id);
    return found == last_sequences_.end() ? 0U : found->second;
}
std::size_t SyncInbox::event_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return event_ids_.size();
}
} // namespace automind::sync
