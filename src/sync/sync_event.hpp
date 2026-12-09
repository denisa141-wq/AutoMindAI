#pragma once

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
    std::string event_id;
    std::string device_id;
    std::uint64_t device_sequence{0};
    std::string event_type;
    std::string created_at_utc;
    std::string content_hash;
    std::string scope;
    std::string consent_ref;
    std::string payload_json;
};

enum class EventStatus {
    Accepted,
    Duplicate,
    Invalid,
    SequenceGap
};

struct EventResult {
    EventStatus status{EventStatus::Invalid};
    std::string error;
    std::uint64_t expected_sequence{0};
};

[[nodiscard]] EventResult validate_event(const SyncEvent& event);

class SyncInbox final {
public:
    [[nodiscard]] EventResult accept(const SyncEvent& event);
    [[nodiscard]] std::uint64_t last_sequence(const std::string& device_id) const;
    [[nodiscard]] std::size_t event_count() const;

private:
    mutable std::mutex mutex_;
    std::unordered_set<std::string> event_ids_;
    std::unordered_map<std::string, std::uint64_t> last_sequences_;
};

} // namespace automind::sync
