#include "sync/sync_event.hpp"

#include <cassert>
#include <string>

using automind::sync::EventStatus;
using automind::sync::SyncEvent;
using automind::sync::SyncInbox;

namespace {

SyncEvent make_event(const std::string& id, std::uint64_t sequence) {
    SyncEvent event;
    event.event_id = id;
    event.device_id = "workshop-pc";
    event.device_sequence = sequence;
    event.event_type = "knowledge.upsert";
    event.created_at_utc = "2026-12-09T17:00:00Z";
    event.content_hash = std::string(64, 'a');
    event.scope = "all_paired_devices";
    event.consent_ref = "consent-knowledge-sharing";
    event.payload_json = "{\"category\":\"diagnostic_case\"}";
    return event;
}

} // namespace

int main() {
    SyncInbox inbox;
    const auto first = make_event("00000000-0000-4000-8000-000000000001", 1);
    assert(inbox.accept(first).status == EventStatus::Accepted);
    assert(inbox.accept(first).status == EventStatus::Duplicate);
    assert(inbox.event_count() == 1U);
    assert(inbox.last_sequence("workshop-pc") == 1U);

    auto gap = make_event("00000000-0000-4000-8000-000000000003", 3);
    const auto gap_result = inbox.accept(gap);
    assert(gap_result.status == EventStatus::SequenceGap);
    assert(gap_result.expected_sequence == 2U);

    auto second = make_event("00000000-0000-4000-8000-000000000002", 2);
    assert(inbox.accept(second).status == EventStatus::Accepted);

    auto missing_consent = make_event("00000000-0000-4000-8000-000000000004", 3);
    missing_consent.consent_ref.clear();
    assert(inbox.accept(missing_consent).status == EventStatus::Invalid);

    auto bad_hash = make_event("00000000-0000-4000-8000-000000000005", 3);
    bad_hash.content_hash = "not-a-hash";
    assert(inbox.accept(bad_hash).status == EventStatus::Invalid);

    auto bad_version = make_event("00000000-0000-4000-8000-000000000006", 3);
    bad_version.schema_version = 99;
    assert(inbox.accept(bad_version).status == EventStatus::Invalid);

    auto oversized = make_event("00000000-0000-4000-8000-000000000007", 3);
    oversized.payload_json.assign(automind::sync::kMaxPayloadBytes + 1U, 'x');
    assert(inbox.accept(oversized).status == EventStatus::Invalid);

    auto private_event = make_event("00000000-0000-4000-8000-000000000008", 3);
    private_event.scope = "private";
    private_event.consent_ref.clear();
    assert(inbox.accept(private_event).status == EventStatus::Accepted);
    assert(inbox.last_sequence("workshop-pc") == 3U);
    assert(inbox.event_count() == 3U);
    return 0;
}
