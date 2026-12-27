#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace automindai::rust_evolution {

inline constexpr std::size_t kMaxAuditTaskPayloadBytes = 256;
inline constexpr std::size_t kMaxSnapshotIdBytes = 64;

struct AuditTaskPayload {
    unsigned version{1};
    std::string snapshot_id;
};

// The wire format is deliberately small and canonical:
// v=1\nop=audit\nsnapshot=<stable-id>\n
// No paths, commands, source text, or execution options are accepted.
[[nodiscard]] std::optional<AuditTaskPayload> parse_audit_task_payload(
    std::string_view payload,
    std::string& error);

[[nodiscard]] bool valid_snapshot_id(std::string_view value) noexcept;

} // namespace automindai::rust_evolution
