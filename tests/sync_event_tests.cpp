#include "sync/sync_event.hpp"
#include <cassert>
#include <memory>
#include <string>
#include <stdexcept>
#include <type_traits>
using automind::sync::EventStatus;
using automind::sync::SyncEvent;
using automind::sync::SyncEventSecurityVerifier;
using automind::sync::SyncInbox;
namespace {
constexpr const char* kPayload = "{\\"category\\":\\"diagnostic_case\\"}";
class TestVerifier final : public SyncEventSecurityVerifier {
public:
    bool digest_valid{true}, json_valid{true}, signature_valid{true}, consent_valid{true};
    bool throw_on_json{false};
    bool verify_payload_digest(const SyncEvent& e) const override {
        return digest_valid && e.payload_json == kPayload && e.content_hash == std::string(64, 'a');
    }
    bool is_valid_json(const std::string& p) const override {
        if (throw_on_json) throw std::runtime_error("test verifier failure");
        return json_valid && p == kPayload;
    }
    bool verify_sender_signature(const SyncEvent& e) const override {
        return signature_valid && e.sender_key_id == "workshop-key-1" && e.sender_signature == "test-signature";
    }
    bool authorize_consent(const SyncEvent& e) const override {
        return consent_valid && e.consent_ref == "consent-knowledge-sharing";
    }
};
static_assert(!std::is_constructible_v<SyncInbox, TestVerifier&>);
static_assert(std::is_constructible_v<SyncInbox, std::shared_ptr<const TestVerifier>>);
SyncEvent make_event(const std::string& id, std::uint64_t seq) {
    SyncEvent e;
    e.event_id=id; e.device_id="workshop-pc"; e.device_sequence=seq;
    e.event_type="knowledge.upsert"; e.created_at_utc="2026-12-09T17:00:00Z";
    e.content_hash=std::string(64,'a'); e.scope="all_paired_devices";
    e.consent_ref="consent-knowledge-sharing"; e.sender_key_id="workshop-key-1";
    e.sender_signature="test-signature"; e.payload_json=kPayload;
    return e;
}
}
int main() {
    auto verifier = std::make_shared<TestVerifier>();
    SyncInbox unconfigured;
    auto first=make_event("00000000-0000-4000-8000-000000000001",1);
    assert(unconfigured.accept(first).status==EventStatus::Invalid);
    assert(unconfigured.event_count()==0U);

    auto throwing_verifier = std::make_shared<TestVerifier>();
    throwing_verifier->throw_on_json = true;
    SyncInbox throwing_inbox(throwing_verifier);
    assert(throwing_inbox.accept(first).status == EventStatus::Invalid);
    assert(throwing_inbox.event_count() == 0U);

    // The inbox retains the verifier after the caller releases its reference.
    SyncInbox lifetime_inbox(std::make_shared<TestVerifier>());
    assert(lifetime_inbox.accept(first).status == EventStatus::Accepted);

    SyncInbox inbox(verifier);
    first=make_event("00000000-0000-4000-8000-000000000011",1);
    assert(inbox.accept(first).status==EventStatus::Accepted);
    assert(inbox.accept(first).status==EventStatus::Duplicate);
    assert(inbox.event_count()==1U && inbox.last_sequence("workshop-pc")==1U);
    auto gap=make_event("00000000-0000-4000-8000-000000000013",3);
    auto gr=inbox.accept(gap);
    assert(gr.status==EventStatus::SequenceGap && gr.expected_sequence==2U);
    auto second=make_event("00000000-0000-4000-8000-000000000012",2);
    assert(inbox.accept(second).status==EventStatus::Accepted);
    auto tampered=make_event("00000000-0000-4000-8000-000000000014",3);
    tampered.payload_json="{\\"category\\":\\"changed\\"}";
    assert(inbox.accept(tampered).status==EventStatus::Invalid);
    auto malformed=make_event("00000000-0000-4000-8000-000000000015",3);
    malformed.payload_json="{not-json}"; verifier->json_valid=false;
    assert(inbox.accept(malformed).status==EventStatus::Invalid); verifier->json_valid=true;
    auto revoked=make_event("00000000-0000-4000-8000-000000000016",3);
    verifier->consent_valid=false;
    assert(inbox.accept(revoked).status==EventStatus::Invalid); verifier->consent_valid=true;
    auto foreign=make_event("00000000-0000-4000-8000-000000000017",3);
    foreign.consent_ref="another-users-consent";
    assert(inbox.accept(foreign).status==EventStatus::Invalid);
    auto badsig=make_event("00000000-0000-4000-8000-000000000018",3);
    verifier->signature_valid=false;
    assert(inbox.accept(badsig).status==EventStatus::Invalid); verifier->signature_valid=true;
    auto no_consent=make_event("00000000-0000-4000-8000-000000000019",3);
    no_consent.consent_ref.clear();
    assert(inbox.accept(no_consent).status==EventStatus::Invalid);
    auto badhash=make_event("00000000-0000-4000-8000-000000000020",3);
    badhash.content_hash="not-a-hash";
    assert(inbox.accept(badhash).status==EventStatus::Invalid);
    auto badversion=make_event("00000000-0000-4000-8000-000000000021",3);
    badversion.schema_version=99;
    assert(inbox.accept(badversion).status==EventStatus::Invalid);
    auto large=make_event("00000000-0000-4000-8000-000000000022",3);
    large.payload_json.assign(automind::sync::kMaxPayloadBytes+1U,'x');
    assert(inbox.accept(large).status==EventStatus::Invalid);
    auto private_event=make_event("00000000-0000-4000-8000-000000000023",3);
    private_event.scope="private"; private_event.consent_ref.clear();
    assert(inbox.accept(private_event).status==EventStatus::Accepted);
    assert(inbox.last_sequence("workshop-pc")==3U && inbox.event_count()==3U);
}
