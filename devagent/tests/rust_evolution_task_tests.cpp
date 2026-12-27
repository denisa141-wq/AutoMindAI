#include "automindai/rust_evolution_task.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>

namespace {

void verify_accepts_only_canonical_v1_audit_payloads() {
    std::string error;
    const auto parsed = automindai::rust_evolution::parse_audit_task_payload(
        "v=1\nop=audit\nsnapshot=baseline-2026.12\n", error);
    assert(parsed);
    assert(parsed->version == 1);
    assert(parsed->snapshot_id == "baseline-2026.12");
    assert(error.empty());
}

void verify_rejects_malformed_and_unsupported_payloads() {
    const std::string invalid[] = {
        "",
        "v=2\nop=audit\nsnapshot=baseline\n",
        "v=1\nop=migrate\nsnapshot=baseline\n",
        "v=1\nop=audit\nsnapshot=../main\n",
        "v=1\nop=audit\nsnapshot=\n",
        "v=1\nop=audit\nsnapshot=baseline",
        "v=1\nop=audit\nsnapshot=baseline\nextra=value\n",
        "v=1\nop=audit\nop=audit\nsnapshot=baseline\n",
        "v=1\r\nop=audit\nsnapshot=baseline\n",
        std::string("v=1\nop=audit\nsnapshot=bad\0id\n", sizeof("v=1\nop=audit\nsnapshot=bad\0id\n") - 1)
    };

    for (const auto& payload : invalid) {
        std::string error;
        assert(!automindai::rust_evolution::parse_audit_task_payload(payload, error));
        assert(!error.empty());
    }
}

void verify_enforces_payload_and_snapshot_bounds() {
    std::string oversized(automindai::rust_evolution::kMaxAuditTaskPayloadBytes + 1, 'a');
    std::string error;
    assert(!automindai::rust_evolution::parse_audit_task_payload(oversized, error));
    assert(!error.empty());

    const std::string too_long_snapshot(
        automindai::rust_evolution::kMaxSnapshotIdBytes + 1, 'x');
    const auto payload = "v=1\nop=audit\nsnapshot=" + too_long_snapshot + "\n";
    error.clear();
    assert(!automindai::rust_evolution::parse_audit_task_payload(payload, error));
    assert(!error.empty());

    assert(automindai::rust_evolution::valid_snapshot_id("snapshot_01-A"));
    assert(!automindai::rust_evolution::valid_snapshot_id("../snapshot"));
    assert(!automindai::rust_evolution::valid_snapshot_id("-snapshot"));
}

} // namespace

int main() {
    verify_accepts_only_canonical_v1_audit_payloads();
    verify_rejects_malformed_and_unsupported_payloads();
    verify_enforces_payload_and_snapshot_bounds();
    return 0;
}
