#include "sync/durable_sync_queue.hpp"
#include <cassert>
#include <filesystem>
#include <memory>
#include <string>
using namespace automind::sync;
namespace {
constexpr const char* payload=R"({"category":"diagnostic_case"})";
class Verifier final:public SyncEventSecurityVerifier{
public:
 bool verify_payload_digest(const SyncEvent& e)const override{return e.payload_json==payload&&e.content_hash==std::string(64,'a');}
 bool is_valid_json(const std::string& p)const override{return p==payload;}
 bool verify_sender_signature(const SyncEvent& e)const override{return e.sender_key_id=="pc-key"&&e.sender_signature=="signature";}
 bool authorize_consent(const SyncEvent& e)const override{return e.consent_ref=="knowledge-share";}
};
SyncEvent event(std::uint64_t seq,const std::string& id){SyncEvent e;e.event_id=id;e.device_id="local-pc";e.device_sequence=seq;e.event_type="knowledge.upsert";e.created_at_utc="2026-12-24T12:00:00Z";e.content_hash=std::string(64,'a');e.scope="all_paired_devices";e.consent_ref="knowledge-share";e.sender_key_id="pc-key";e.sender_signature="signature";e.payload_json=payload;return e;}
}
int main(){
 auto root=std::filesystem::temp_directory_path()/"automindai_sync_queue_test";std::error_code ec;std::filesystem::remove_all(root,ec);auto path=root/"outbox.bin";auto verifier=std::make_shared<Verifier>();
 {DurableSyncQueue q(path,"local-pc",verifier);assert(q.load().success);assert(q.enqueue(event(1,"00000000-0000-4000-8000-000000000001")).success);assert(q.enqueue(event(2,"00000000-0000-4000-8000-000000000002")).success);assert(q.pending_count()==2&&q.last_sequence()==2);assert(!q.enqueue(event(4,"00000000-0000-4000-8000-000000000004")).success);}
 {DurableSyncQueue q(path,"local-pc",verifier);assert(q.load().success);assert(q.pending_count()==2);assert(q.pending(1).front().device_sequence==1);assert(q.acknowledge({"00000000-0000-4000-8000-000000000001"}).success);assert(q.pending_count()==1&&q.last_sequence()==2);}
 {DurableSyncQueue q(path,"local-pc",verifier);assert(q.load().success);assert(q.pending_count()==1&&q.last_sequence()==2);assert(q.enqueue(event(3,"00000000-0000-4000-8000-000000000003")).success);assert(!q.acknowledge({"unknown"}).success);}
 {DurableSyncQueue q(path,"other-device",verifier);assert(!q.load().success);}
 std::filesystem::remove_all(root,ec);
}
