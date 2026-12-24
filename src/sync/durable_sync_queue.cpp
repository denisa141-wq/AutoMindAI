#include "sync/durable_sync_queue.hpp"
#include <algorithm>
#include <fstream>
#include <limits>
#include <system_error>
#include <unordered_set>
namespace automind::sync {
namespace {
constexpr char kMagic[]="AUTOMINDAI_SYNC_QUEUE_V1";
constexpr std::uint64_t kMaxBytes=64ULL*1024ULL*1024ULL, kMaxEvents=100000ULL;
constexpr std::uint64_t kMaxString=kMaxPayloadBytes+4096ULL;
bool w64(std::ostream& o,std::uint64_t v){for(unsigned i=0;i<8;++i)o.put(static_cast<char>((v>>(i*8U))&255U));return bool(o);}
bool r64(std::istream& i,std::uint64_t& v){v=0;for(unsigned n=0;n<8;++n){int b=i.get();if(b==std::char_traits<char>::eof())return false;v|=std::uint64_t(static_cast<unsigned char>(b))<<(n*8U);}return true;}
bool ws(std::ostream& o,const std::string& s){if(s.size()>kMaxString)return false;if(!w64(o,s.size()))return false;o.write(s.data(),static_cast<std::streamsize>(s.size()));return bool(o);}
bool rs(std::istream& i,std::string& s){std::uint64_t n=0;if(!r64(i,n)||n>kMaxString)return false;s.assign(static_cast<std::size_t>(n),'\0');if(n){i.read(s.data(),static_cast<std::streamsize>(n));if(!i)return false;}return true;}
bool we(std::ostream& o,const SyncEvent& e){return w64(o,e.schema_version)&&ws(o,e.event_id)&&ws(o,e.device_id)&&w64(o,e.device_sequence)&&ws(o,e.event_type)&&ws(o,e.created_at_utc)&&ws(o,e.content_hash)&&ws(o,e.scope)&&ws(o,e.consent_ref)&&ws(o,e.sender_key_id)&&ws(o,e.sender_signature)&&ws(o,e.payload_json);}
bool re(std::istream& i,SyncEvent& e){std::uint64_t v=0;if(!r64(i,v)||v>std::numeric_limits<std::uint32_t>::max())return false;e.schema_version=static_cast<std::uint32_t>(v);return rs(i,e.event_id)&&rs(i,e.device_id)&&r64(i,e.device_sequence)&&rs(i,e.event_type)&&rs(i,e.created_at_utc)&&rs(i,e.content_hash)&&rs(i,e.scope)&&rs(i,e.consent_ref)&&rs(i,e.sender_key_id)&&rs(i,e.sender_signature)&&rs(i,e.payload_json);}
}
DurableSyncQueue::DurableSyncQueue(std::filesystem::path p,std::string d,std::shared_ptr<const SyncEventSecurityVerifier> v):file_path_(std::move(p)),device_id_(std::move(d)),verifier_(std::move(v)){}
SyncQueueResult DurableSyncQueue::load(){
 std::lock_guard lock(mutex_);
 if(file_path_.empty()||device_id_.empty()||!verifier_)return{false,"Queue path, device identity and trusted verifier are required"};
 std::error_code ec;if(!std::filesystem::exists(file_path_,ec)){if(ec)return{false,"Cannot inspect sync queue: "+ec.message()};last_sequence_=0;pending_.clear();return{true,{}};}
 auto size=std::filesystem::file_size(file_path_,ec);if(ec||size>kMaxBytes)return{false,ec?"Cannot inspect sync queue size":"Sync queue exceeds 64 MiB"};
 std::ifstream in(file_path_,std::ios::binary);if(!in)return{false,"Cannot open sync queue"};
 std::string magic(sizeof(kMagic)-1,'\0');in.read(magic.data(),static_cast<std::streamsize>(magic.size()));if(!in||magic!=kMagic)return{false,"Invalid sync queue header"};
 std::string device;std::uint64_t seq=0,count=0;if(!rs(in,device)||device!=device_id_||!r64(in,seq)||!r64(in,count)||count>kMaxEvents)return{false,"Invalid sync queue metadata"};
 std::vector<SyncEvent> loaded;loaded.reserve(static_cast<std::size_t>(count));std::unordered_set<std::string> ids;std::uint64_t previous=0;
 for(std::uint64_t n=0;n<count;++n){SyncEvent e;if(!re(in,e)||e.device_id!=device_id_||e.device_sequence<=previous||e.device_sequence>seq||validate_event(e,verifier_.get()).status!=EventStatus::Accepted||!ids.insert(e.event_id).second)return{false,"Corrupt, untrusted or out-of-order sync queue event"};previous=e.device_sequence;loaded.push_back(std::move(e));}
 if(in.peek()!=std::char_traits<char>::eof())return{false,"Unexpected trailing bytes in sync queue"};last_sequence_=seq;pending_=std::move(loaded);return{true,{}};
}
SyncQueueResult DurableSyncQueue::enqueue(SyncEvent e){
 std::lock_guard lock(mutex_);if(!verifier_)return{false,"No trusted sync verifier is configured"};if(e.device_id!=device_id_)return{false,"Event belongs to a different device"};
 if(last_sequence_==std::numeric_limits<std::uint64_t>::max()||e.device_sequence!=last_sequence_+1U)return{false,"Event sequence is not the next local sequence"};
 if(validate_event(e,verifier_.get()).status!=EventStatus::Accepted)return{false,"Event failed sync security validation"};
 if(std::any_of(pending_.begin(),pending_.end(),[&](const SyncEvent& x){return x.event_id==e.event_id;}))return{false,"Event identifier already exists in pending queue"};
 pending_.push_back(std::move(e));++last_sequence_;auto result=save_locked();if(!result.success){--last_sequence_;pending_.pop_back();}return result;
}
SyncQueueResult DurableSyncQueue::acknowledge(const std::vector<std::string>& ids){
 std::lock_guard lock(mutex_);if(ids.empty())return{true,{}};std::unordered_set<std::string> requested;
 for(const auto& id:ids)if(id.empty()||!requested.insert(id).second)return{false,"Acknowledgement contains empty or duplicate event id"};
 for(const auto& id:requested)if(std::none_of(pending_.begin(),pending_.end(),[&](const SyncEvent& e){return e.event_id==id;}))return{false,"Acknowledgement references an event not pending locally"};
 auto previous=pending_;pending_.erase(std::remove_if(pending_.begin(),pending_.end(),[&](const SyncEvent& e){return requested.contains(e.event_id);}),pending_.end());
 auto result=save_locked();if(!result.success)pending_=std::move(previous);return result;
}
std::vector<SyncEvent> DurableSyncQueue::pending(std::size_t limit)const{std::lock_guard lock(mutex_);auto n=std::min(limit,pending_.size());return{pending_.begin(),pending_.begin()+static_cast<std::ptrdiff_t>(n)};}
std::uint64_t DurableSyncQueue::last_sequence()const{std::lock_guard lock(mutex_);return last_sequence_;}
std::size_t DurableSyncQueue::pending_count()const{std::lock_guard lock(mutex_);return pending_.size();}
SyncQueueResult DurableSyncQueue::save_locked()const{
 if(file_path_.empty()||device_id_.empty())return{false,"Queue path and device identity are required"};std::error_code ec;auto parent=file_path_.parent_path();if(!parent.empty()){std::filesystem::create_directories(parent,ec);if(ec)return{false,"Cannot create sync queue directory: "+ec.message()};}
 auto tmp=file_path_;tmp+=".tmp";{std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return{false,"Cannot create temporary sync queue"};out.write(kMagic,static_cast<std::streamsize>(sizeof(kMagic)-1));if(!ws(out,device_id_)||!w64(out,last_sequence_)||!w64(out,pending_.size())){out.close();std::filesystem::remove(tmp,ec);return{false,"Cannot write sync queue metadata"};}for(const auto& e:pending_)if(!we(out,e)){out.close();std::filesystem::remove(tmp,ec);return{false,"Cannot write sync queue event"};}out.flush();if(!out){out.close();std::filesystem::remove(tmp,ec);return{false,"Failed while flushing sync queue"};}}
 auto bytes=std::filesystem::file_size(tmp,ec);if(ec||bytes>kMaxBytes){std::filesystem::remove(tmp,ec);return{false,"Sync queue would exceed 64 MiB"};}
 std::filesystem::rename(tmp,file_path_,ec);if(ec&&std::filesystem::exists(file_path_)){auto bak=file_path_;bak+=".bak";std::error_code ignored;std::filesystem::remove(bak,ignored);ec.clear();std::filesystem::rename(file_path_,bak,ec);if(!ec){std::filesystem::rename(tmp,file_path_,ec);if(ec){std::error_code restore;std::filesystem::rename(bak,file_path_,restore);}else std::filesystem::remove(bak,ignored);}}
 if(ec){std::error_code ignored;std::filesystem::remove(tmp,ignored);return{false,"Cannot atomically replace sync queue"};}return{true,{}};
}
} // namespace automind::sync
