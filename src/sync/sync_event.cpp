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
        } else if (!std::isxdigit(static_cast<unsigned char>(value[i]))) {
            return false;
        }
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
    return value == "knowledge.upsert" ||
           value == "knowledge.revoke" ||
           value == "knowledge.review" ||
           value == "attachment.manifest";
}

bool is_known_scope(const std::string& value) {
    return value == "private" ||
           value == "selected_devices" ||
           value == "all_paired_devices";
}

} // namespace

EventResult validate_event(const SyncEvent& event) {
    if (event.schema_version != kSchemaVersion)
        return {EventStatus::Invalid, "Unsupported sync schema version", 0};
    if (!is_uuid(event.event_id))
        return {EventStatus::Invalid, "event_id must be a UUID", 0};
    if (!is_safe_identifier(event.device_id))
        return {EventStatus::Invalid, "Invalid device_id", 0};
    if (event.device_sequence == 0U ||
        event.device_sequence > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return {EventStatus::Invalid, "Invalid device sequence", 0};
    if (!is_known_event_type(event.event_type))
        return {EventStatus::Invalid, "Unknown event type", 0};
    if (event.created_at_utc.empty() || event.created_at_utc.size() > 40U)
        return {EventStatus::Invalid, "Invalid created_at_utc", 0};
    if (!is_sha256_hex(event.content_hash))
        return {EventStatus::Invalid, "content_hash must be 64 hexadecimal characters", 0};
    if (!is_known_scope(event.scope))
        return {EventStatus::Invalid, "Unknown sharing scope", 0};
    if (event.scope != "private" && event.consent_ref.empty())
        return {EventStatus::Invalid, "Shared events require an explicit consent reference", 0};
    if (event.consent_ref.size() > 128U)
        return {EventStatus::Invalid, "consent_ref is too long", 0};
    if (event.payload_json.empty() || event.payload_json.size() > kMaxPayloadBytes)
        return {EventStatus::Invalid, "Payload is empty or exceeds the size limit", 0};

    return {EventStatus::Accepted, {}, 0};
}

EventResult SyncInbox::accept(const SyncEvent& event) {
    const auto validation = validate_event(event);
    if (validation.status != EventStatus::Accepted) return validation;

    std::lock_guard<std::mutex> lock(mutex_);
    if (event_ids_.contains(event.event_id))
        return {EventStatus::Duplicate, {}, 0};

    const auto found = last_sequences_.find(event.device_id);
    const std::uint64_t previous = found == last_sequences_.end() ? 0U : found->second;
    if (previous == std::numeric_limits<std::uint64_t>::max() ||
        event.device_sequence != previous + 1U) {
        return {EventStatus::SequenceGap, "Device sequence is not the next expected value", previous + 1U};
    }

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
