#include "automindai/rust_evolution_task.hpp"

namespace automindai::rust_evolution {

bool valid_snapshot_id(const std::string_view value) noexcept {
    if (value.empty() || value.size() > kMaxSnapshotIdBytes) {
        return false;
    }

    for (const char raw : value) {
        const auto character = static_cast<unsigned char>(raw);
        const bool lower = character >= 'a' && character <= 'z';
        const bool upper = character >= 'A' && character <= 'Z';
        const bool digit = character >= '0' && character <= '9';
        const bool punctuation = character == '.' || character == '_' || character == '-';
        if (!lower && !upper && !digit && !punctuation) {
            return false;
        }
    }

    const auto first = static_cast<unsigned char>(value.front());
    return (first >= 'a' && first <= 'z') ||
           (first >= 'A' && first <= 'Z') ||
           (first >= '0' && first <= '9');
}

std::optional<AuditTaskPayload> parse_audit_task_payload(
    const std::string_view payload,
    std::string& error) {
    error.clear();
    if (payload.empty() || payload.size() > kMaxAuditTaskPayloadBytes) {
        error = "audit task payload size is outside the allowed range";
        return std::nullopt;
    }

    // Reject NUL, CR, and non-ASCII bytes before parsing the canonical lines.
    for (const char raw : payload) {
        const auto character = static_cast<unsigned char>(raw);
        if (character == 0 || character == '\r' || character > 0x7f) {
            error = "audit task payload contains a forbidden byte";
            return std::nullopt;
        }
    }

    constexpr std::string_view prefix = "v=1\nop=audit\nsnapshot=";
    if (payload.size() <= prefix.size() || payload.substr(0, prefix.size()) != prefix ||
        payload.back() != '\n') {
        error = "audit task payload does not match the supported v1 audit format";
        return std::nullopt;
    }

    const auto snapshot = payload.substr(prefix.size(), payload.size() - prefix.size() - 1);
    if (snapshot.find('\n') != std::string_view::npos ||
        !valid_snapshot_id(snapshot)) {
        error = "audit task snapshot identifier is invalid";
        return std::nullopt;
    }

    return AuditTaskPayload{1, std::string(snapshot)};
}

} // namespace automindai::rust_evolution
