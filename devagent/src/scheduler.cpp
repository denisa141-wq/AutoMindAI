#include "automindai/scheduler.hpp"
#include <sqlite3.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <system_error>
#include <utility>
namespace automindai {
namespace {
constexpr std::size_t kMaxTaskPayloadBytes = 1024U * 1024U;

bool valid_task_id(const std::string& id) {
 if (id.empty() || id.size() > kMaxScheduledTaskIdBytes) return false;
 for (const unsigned char ch : id) {
  if (ch < 0x20U || ch == 0x7fU) return false;
 }
 return true;
}
bool valid_task_payload(const std::string& payload) {
 return payload.size() <= kMaxTaskPayloadBytes &&
        payload.find('\0') == std::string::npos;
}
bool valid_priority(TaskPriority p){return static_cast<std::uint8_t>(p)<=static_cast<std::uint8_t>(TaskPriority::Critical);}
bool is_background(TaskPriority p){return p==TaskPriority::Low||p==TaskPriority::Normal;}
bool terminal(TaskState s){
 return s==TaskState::Completed||s==TaskState::Cancelled||
        s==TaskState::Failed||s==TaskState::Quarantined;
}
bool parse_next_sequence(const std::string& value, std::uint64_t& result){
 if(value.empty())return false;
 const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),result);
 return error==std::errc{}&&end==value.data()+value.size()&&result>0&&
        result<=static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max());
}
bool exec_sql(sqlite3* db,const char* sql){char* msg=nullptr;int rc=sqlite3_exec(db,sql,nullptr,nullptr,&msg);sqlite3_free(msg);return rc==SQLITE_OK;}
std::int64_t unix_time_ms(){
 return std::chrono::duration_cast<std::chrono::milliseconds>(
     std::chrono::system_clock::now().time_since_epoch()).count();
}
bool has_column(sqlite3* db,const char* table,const char* column){
 const std::string sql="PRAGMA table_info("+std::string(table)+");";
 sqlite3_stmt* statement=nullptr;
 if(sqlite3_prepare_v2(db,sql.c_str(),-1,&statement,nullptr)!=SQLITE_OK)return false;
 bool found=false;
 while(sqlite3_step(statement)==SQLITE_ROW){
  const auto* name=reinterpret_cast<const char*>(sqlite3_column_text(statement,1));
  if(name&&std::string(name)==column){found=true;break;}
 }
 sqlite3_finalize(statement);
 return found;
}
sqlite3* open_database(const std::filesystem::path& path){
 if(path.empty())return nullptr;
 std::error_code ec;auto parent=path.parent_path();if(!parent.empty()){std::filesystem::create_directories(parent,ec);if(ec)return nullptr;}
 sqlite3* db=nullptr;if(sqlite3_open_v2(path.string().c_str(),&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_FULLMUTEX,nullptr)!=SQLITE_OK){sqlite3_close(db);return nullptr;}
 sqlite3_busy_timeout(db,5000);
 if(!exec_sql(db,"PRAGMA journal_mode=WAL;")||!exec_sql(db,"PRAGMA synchronous=FULL;")||!exec_sql(db,"PRAGMA foreign_keys=ON;")||
 !exec_sql(db,"CREATE TABLE IF NOT EXISTS scheduler_meta(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL);")||
 !exec_sql(db,"CREATE TABLE IF NOT EXISTS scheduled_tasks(id TEXT PRIMARY KEY NOT NULL,payload TEXT NOT NULL,priority INTEGER NOT NULL,state INTEGER NOT NULL,sequence INTEGER NOT NULL UNIQUE,attempts INTEGER NOT NULL,not_before_ms INTEGER NOT NULL DEFAULT 0);")){sqlite3_close(db);return nullptr;}
 if(!has_column(db,"scheduled_tasks","not_before_ms")&&
    !exec_sql(db,"ALTER TABLE scheduled_tasks ADD COLUMN not_before_ms INTEGER NOT NULL DEFAULT 0;")){
  sqlite3_close(db);return nullptr;
 }
 return db;
}
bool read_legacy_snapshot(const std::filesystem::path& path,
                         std::unordered_map<std::string,ScheduledTask>& tasks,
                         std::uint64_t& next_sequence,bool& paused){
 std::ifstream input(path);
 if(!input)return false;
 std::string magic;
 if(!(input>>magic>>next_sequence>>paused)||magic!="AUTOMINDAI_SCHEDULER_V1"||
    next_sequence==0||next_sequence>static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max()))return false;
 std::uint64_t max_sequence=0;
 std::string id;
 while(input>>std::quoted(id)){
  ScheduledTask task;unsigned int priority=0,state=0;
  if(!(input>>std::quoted(task.payload)>>priority>>state>>task.sequence>>task.attempts)||
     !valid_task_id(id)||!valid_task_payload(task.payload)||priority>static_cast<unsigned int>(TaskPriority::Critical)||
     state>static_cast<unsigned int>(TaskState::Failed)||task.sequence==0||
     task.sequence>static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max())||
     tasks.contains(id))return false;
  task.id=id;task.priority=static_cast<TaskPriority>(priority);
  task.state=static_cast<TaskState>(state);
  if(task.state==TaskState::Running)task.state=TaskState::Pending;
  max_sequence=std::max(max_sequence,task.sequence);
  tasks.emplace(task.id,std::move(task));
 }
 return input.eof()&&next_sequence>max_sequence;
}
bool write_meta(sqlite3* db,const char* key,const std::string& value){
 sqlite3_stmt* st=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO scheduler_meta(key,value) VALUES(?1,?2) ON CONFLICT(key) DO UPDATE SET value=excluded.value;",-1,&st,nullptr)!=SQLITE_OK)return false;
 sqlite3_bind_text(st,1,key,-1,SQLITE_STATIC);sqlite3_bind_text(st,2,value.c_str(),-1,SQLITE_TRANSIENT);bool ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);return ok;
}
}
bool Scheduler::QueueOrder::operator()(const QueueEntry& a,const QueueEntry& b)const noexcept{if(a.priority!=b.priority)return a.priority<b.priority;return a.sequence>b.sequence;}
Scheduler::Scheduler(std::filesystem::path file):persistence_file_(std::move(file)){}
void Scheduler::queue_locked(const ScheduledTask& t){ready_.push({t.priority,t.sequence,t.id});}
bool Scheduler::enqueue(ScheduledTask task){
 if (!valid_task_id(task.id) || !valid_task_payload(task.payload) ||
     !valid_priority(task.priority) || task.not_before_unix_ms < 0) {
  return false;
 }
 std::lock_guard lock(mutex_);
 if (tasks_.contains(task.id) ||
     next_sequence_ > static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max())) {
  return false;
 }
 const auto previous_next_sequence=next_sequence_;
 task.state=TaskState::Pending;task.sequence=next_sequence_++;task.attempts=0;
 auto [it,inserted]=tasks_.emplace(task.id,std::move(task));
 if(!inserted){next_sequence_=previous_next_sequence;return false;}
 if(!save_locked()){
  tasks_.erase(it);
  next_sequence_=previous_next_sequence;
  return false;
 }
 queue_locked(it->second);
 return true;
}
std::optional<ScheduledTask> Scheduler::take_next(){return take_next(std::numeric_limits<std::size_t>::max());}
std::optional<ScheduledTask> Scheduler::take_next(std::size_t max_background_jobs){
 std::lock_guard lock(mutex_);if(paused_)return std::nullopt;std::size_t active=0;
 for(const auto& [id,t]:tasks_){(void)id;if((t.state==TaskState::Running||t.state==TaskState::CancelRequested)&&is_background(t.priority))++active;}
 std::vector<QueueEntry> deferred;
 const auto now_ms=unix_time_ms();
 while(!ready_.empty()){auto e=ready_.top();ready_.pop();auto it=tasks_.find(e.id);
 if(it==tasks_.end()||it->second.state!=TaskState::Pending||it->second.sequence!=e.sequence)continue;
 if(it->second.not_before_unix_ms>now_ms){deferred.push_back(e);continue;}
 if(is_background(it->second.priority)&&
    (background_paused_||resource_background_paused_||active>=max_background_jobs)){deferred.push_back(e);continue;}
 if (it->second.attempts == std::numeric_limits<std::uint32_t>::max()) {
  it->second.state = TaskState::Failed;
  if (!save_locked()) {
   it->second.state = TaskState::Pending;
   ready_.push(e);
   for (const auto& x : deferred) ready_.push(x);
   return std::nullopt;
  }
  continue;
 }
 it->second.state=TaskState::Running;++it->second.attempts;if(!save_locked()){it->second.state=TaskState::Pending;--it->second.attempts;ready_.push(e);for(const auto& x:deferred)ready_.push(x);return std::nullopt;}
 for (const auto& x : deferred) {
  ready_.push(x);
 }
 return it->second;
 }
 for (const auto& x : deferred) {
  ready_.push(x);
 }
 return std::nullopt;
}
void Scheduler::set_background_paused(bool p){std::lock_guard lock(mutex_);background_paused_=p;}
void Scheduler::set_resource_background_paused(bool p){std::lock_guard lock(mutex_);resource_background_paused_=p;}
bool Scheduler::background_paused()const{std::lock_guard lock(mutex_);return background_paused_||resource_background_paused_;}
std::size_t Scheduler::active_background_jobs()const{std::lock_guard lock(mutex_);std::size_t n=0;for(const auto& [id,t]:tasks_){(void)id;if((t.state==TaskState::Running||t.state==TaskState::CancelRequested)&&is_background(t.priority))++n;}return n;}
std::size_t Scheduler::queued_background_jobs()const{std::lock_guard lock(mutex_);std::size_t n=0;for(const auto& [id,t]:tasks_){(void)id;if(t.state==TaskState::Pending&&is_background(t.priority))++n;}return n;}
bool Scheduler::cancel(const std::string& id){
 std::lock_guard lock(mutex_);
 auto it=tasks_.find(id);
 if(it==tasks_.end()||terminal(it->second.state)||it->second.state==TaskState::CancelRequested)return false;
 const auto previous=it->second.state;
 it->second.state=previous==TaskState::Running?TaskState::CancelRequested:TaskState::Cancelled;
 if(!save_locked()){it->second.state=previous;return false;}
 return true;
}
bool Scheduler::cancellation_requested(const std::string& id)const{
 std::lock_guard lock(mutex_);
 auto it=tasks_.find(id);
 return it!=tasks_.end()&&it->second.state==TaskState::CancelRequested;
}
bool Scheduler::acknowledge_cancel(const std::string& id){
 std::lock_guard lock(mutex_);
 auto it=tasks_.find(id);
 if(it==tasks_.end()||it->second.state!=TaskState::CancelRequested)return false;
 it->second.state=TaskState::Cancelled;
 if(!save_locked()){it->second.state=TaskState::CancelRequested;return false;}
 return true;
}
bool Scheduler::pause_task(const std::string& id){std::lock_guard lock(mutex_);auto it=tasks_.find(id);if(it==tasks_.end()||it->second.state!=TaskState::Pending)return false;it->second.state=TaskState::Paused;if(!save_locked()){it->second.state=TaskState::Pending;return false;}return true;}
bool Scheduler::resume_task(const std::string& id){std::lock_guard lock(mutex_);auto it=tasks_.find(id);if(it==tasks_.end()||it->second.state!=TaskState::Paused)return false;it->second.state=TaskState::Pending;queue_locked(it->second);if(!save_locked()){it->second.state=TaskState::Paused;return false;}return true;}
void Scheduler::pause(){std::lock_guard lock(mutex_);bool old=paused_;paused_=true;if(!save_locked())paused_=old;}
void Scheduler::resume(){std::lock_guard lock(mutex_);bool old=paused_;paused_=false;if(!save_locked())paused_=old;}
bool Scheduler::complete(const std::string& id){std::lock_guard lock(mutex_);auto it=tasks_.find(id);if(it==tasks_.end()||it->second.state!=TaskState::Running)return false;it->second.state=TaskState::Completed;if(!save_locked()){it->second.state=TaskState::Running;return false;}return true;}
bool Scheduler::fail(const std::string& id){std::lock_guard lock(mutex_);auto it=tasks_.find(id);if(it==tasks_.end()||it->second.state!=TaskState::Running)return false;it->second.state=TaskState::Failed;if(!save_locked()){it->second.state=TaskState::Running;return false;}return true;}
bool Scheduler::retry(const std::string& id,const std::chrono::milliseconds delay){
 if(delay< std::chrono::milliseconds::zero())return false;
 std::lock_guard lock(mutex_);
 auto it=tasks_.find(id);
 if(it==tasks_.end()||it->second.state!=TaskState::Running||
    next_sequence_>static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max()))return false;
 const auto now=unix_time_ms();
 if(delay.count()>0&&delay.count()>std::numeric_limits<std::int64_t>::max()-now)return false;
 const auto previous_state=it->second.state;
 const auto previous_sequence=it->second.sequence;
 const auto previous_deadline=it->second.not_before_unix_ms;
 const auto previous_next_sequence=next_sequence_;
 it->second.state=TaskState::Pending;
 it->second.sequence=next_sequence_++;
 it->second.not_before_unix_ms=delay.count()>0?now+delay.count():0;
 if(!save_locked()){
  it->second.state=previous_state;
  it->second.sequence=previous_sequence;
  it->second.not_before_unix_ms=previous_deadline;
  next_sequence_=previous_next_sequence;
  return false;
 }
 queue_locked(it->second);
 return true;
}
TaskFinalization Scheduler::finalize(const std::string& id,
                                               const bool succeeded,
                                               const bool retry_requested,
                                               const std::chrono::milliseconds retry_delay,
                                               const bool quarantine_on_exhaustion) {
 if (retry_delay < std::chrono::milliseconds::zero()) {
  return TaskFinalization::InvalidState;
 }
 std::lock_guard lock(mutex_);
 auto it = tasks_.find(id);
 if (it == tasks_.end()) {
  return TaskFinalization::InvalidState;
 }
 if (it->second.state == TaskState::CancelRequested) {
  it->second.state = TaskState::Cancelled;
  if (!save_locked()) {
   it->second.state = TaskState::CancelRequested;
   return TaskFinalization::PersistenceFailure;
  }
  return TaskFinalization::Cancelled;
 }
 if (it->second.state != TaskState::Running) {
  return TaskFinalization::InvalidState;
 }

 const auto previous_state = it->second.state;
 const auto previous_sequence = it->second.sequence;
 const auto previous_deadline = it->second.not_before_unix_ms;
 const auto previous_next_sequence = next_sequence_;
 TaskFinalization result = TaskFinalization::Failed;
 if (succeeded) {
  it->second.state = TaskState::Completed;
  result = TaskFinalization::Completed;
 } else if (retry_requested) {
  if (next_sequence_ > static_cast<std::uint64_t>(std::numeric_limits<sqlite3_int64>::max())) {
   return TaskFinalization::PersistenceFailure;
  }
  const auto now = unix_time_ms();
  if (retry_delay.count() > 0 &&
      retry_delay.count() > std::numeric_limits<std::int64_t>::max() - now) {
   return TaskFinalization::PersistenceFailure;
  }
  it->second.state = TaskState::Pending;
  it->second.sequence = next_sequence_++;
  it->second.not_before_unix_ms = retry_delay.count() > 0 ? now + retry_delay.count() : 0;
  result = TaskFinalization::Retried;
 } else if (quarantine_on_exhaustion) {
  it->second.state = TaskState::Quarantined;
  result = TaskFinalization::Quarantined;
 } else {
  it->second.state = TaskState::Failed;
 }

 if (!save_locked()) {
  it->second.state = previous_state;
  it->second.sequence = previous_sequence;
  it->second.not_before_unix_ms = previous_deadline;
  next_sequence_ = previous_next_sequence;
  return TaskFinalization::PersistenceFailure;
 }
 if (result == TaskFinalization::Retried) {
  queue_locked(it->second);
 }
 return result;
}
bool Scheduler::reconcile_completed(const std::string& id){
 std::lock_guard lock(mutex_);
 auto it=tasks_.find(id);
 if(it==tasks_.end())return false;
 if(it->second.state==TaskState::Completed)return true;
 if(it->second.state!=TaskState::Pending&&it->second.state!=TaskState::Running)return false;
 const auto previous=it->second.state;
 it->second.state=TaskState::Completed;
 if(!save_locked()){
  it->second.state=previous;
  return false;
 }
 return true;
}
bool Scheduler::load(){
 std::lock_guard lock(mutex_);
 // Reloading this in-memory scheduler while a handler is active would turn
 // its durable Running row back into Pending and could execute it twice.
 for (const auto& [id, task] : tasks_) {
  (void)id;
  if (task.state == TaskState::Running || task.state == TaskState::CancelRequested) {
   return false;
  }
 }
 sqlite3* db=open_database(persistence_file_);
 if(!db){
  std::unordered_map<std::string,ScheduledTask> legacy_tasks;
  std::uint64_t legacy_next=1;bool legacy_paused=false;
  if(!read_legacy_snapshot(persistence_file_,legacy_tasks,legacy_next,legacy_paused))return false;
  auto backup=persistence_file_;backup+=".legacy.bak";
  std::error_code ec;
  if(std::filesystem::exists(backup,ec)||ec)return false;
  std::filesystem::rename(persistence_file_,backup,ec);if(ec)return false;
  db=open_database(persistence_file_);
  if(!db){std::filesystem::rename(backup,persistence_file_,ec);return false;}
  sqlite3_close(db);

  // Keep the pre-migration in-memory state until the migrated snapshot has
  // been durably written. Failed migration must not erase a usable queue.
  auto previous_tasks = std::move(tasks_);
  auto previous_ready = std::move(ready_);
  const auto previous_next_sequence = next_sequence_;
  const auto previous_paused = paused_;
  const auto previous_background_paused = background_paused_;
  const auto previous_resource_background_paused = resource_background_paused_;

  tasks_=std::move(legacy_tasks);ready_={};next_sequence_=legacy_next;
  paused_=legacy_paused;background_paused_=false;resource_background_paused_=false;
  for(const auto& [id,task]:tasks_){(void)id;if(task.state==TaskState::Pending)queue_locked(task);}
  if(save_locked())return true;

  std::filesystem::remove(persistence_file_,ec);
  auto wal=persistence_file_;wal+="-wal";std::filesystem::remove(wal,ec);
  auto shm=persistence_file_;shm+="-shm";std::filesystem::remove(shm,ec);
  std::filesystem::rename(backup,persistence_file_,ec);

  tasks_=std::move(previous_tasks);
  ready_=std::move(previous_ready);
  next_sequence_=previous_next_sequence;
  paused_=previous_paused;
  background_paused_=previous_background_paused;
  resource_background_paused_=previous_resource_background_paused;
  return false;
 }
 std::unordered_map<std::string,ScheduledTask> loaded;std::uint64_t next=1,max_seq=0;bool paused=false,ok=true,has_metadata=false,has_next_sequence=false,has_paused=false;sqlite3_stmt* st=nullptr;
 ok=sqlite3_prepare_v2(db,"SELECT key,value FROM scheduler_meta;",-1,&st,nullptr)==SQLITE_OK;
 if(ok){int rc;while((rc=sqlite3_step(st))==SQLITE_ROW){
  const auto* key_text=reinterpret_cast<const char*>(sqlite3_column_text(st,0));
  const auto* value_text=reinterpret_cast<const char*>(sqlite3_column_text(st,1));
  const int key_bytes=sqlite3_column_bytes(st,0);
  const int value_bytes=sqlite3_column_bytes(st,1);
  if(!key_text||!value_text||key_bytes<=0||value_bytes<0||
     key_bytes>64||value_bytes>64){ok=false;break;}
  const std::string key(key_text,static_cast<std::size_t>(key_bytes));
  const std::string value(value_text,static_cast<std::size_t>(value_bytes));
  if(key.find('\0')!=std::string::npos||value.find('\0')!=std::string::npos){ok=false;break;}
  has_metadata=true;
  if(key=="next_sequence"){if(has_next_sequence||!parse_next_sequence(value,next)){ok=false;break;}has_next_sequence=true;}
  else if(key=="paused"){if(has_paused||(value!="0"&&value!="1")){ok=false;break;}paused=value=="1";has_paused=true;}
 }if(rc!=SQLITE_DONE&&ok)ok=false;}sqlite3_finalize(st);st=nullptr;
 ok=ok&&(!has_metadata||(has_next_sequence&&has_paused));
 if(ok)ok=sqlite3_prepare_v2(db,"SELECT id,payload,priority,state,sequence,attempts,not_before_ms FROM scheduled_tasks;",-1,&st,nullptr)==SQLITE_OK;
 if(ok){int rc;while((rc=sqlite3_step(st))==SQLITE_ROW){
 const auto* id_text=reinterpret_cast<const char*>(sqlite3_column_text(st,0));
 const auto* payload_text=reinterpret_cast<const char*>(sqlite3_column_text(st,1));
 const int id_bytes=sqlite3_column_bytes(st,0);
 const int payload_bytes=sqlite3_column_bytes(st,1);
 sqlite3_int64 p=sqlite3_column_int64(st,2),s=sqlite3_column_int64(st,3);
 auto seq=sqlite3_column_int64(st,4);
 const sqlite3_int64 attempts=sqlite3_column_int64(st,5);
 const sqlite3_int64 not_before=sqlite3_column_int64(st,6);
 if (!id_text || !payload_text || id_bytes < 0 || payload_bytes < 0 ||
     static_cast<std::size_t>(id_bytes) > kMaxScheduledTaskIdBytes ||
     static_cast<std::size_t>(payload_bytes) > kMaxTaskPayloadBytes ||
     p < 0 || p > 3 || s < 0 ||
     s > static_cast<sqlite3_int64>(TaskState::Quarantined) || seq <= 0 ||
     attempts < 0 || not_before < 0 ||
     attempts > static_cast<sqlite3_int64>(std::numeric_limits<std::uint32_t>::max())) {
  ok = false;
  break;
 }
 ScheduledTask t;
 t.id.assign(id_text, static_cast<std::size_t>(id_bytes));
 t.payload.assign(payload_text, static_cast<std::size_t>(payload_bytes));
 if (!valid_task_id(t.id) || !valid_task_payload(t.payload) ||
     loaded.contains(t.id)) {
  ok = false;
  break;
 }
 t.priority=static_cast<TaskPriority>(p);t.state=static_cast<TaskState>(s);
 t.sequence=static_cast<std::uint64_t>(seq);t.attempts=static_cast<std::uint32_t>(attempts);
 t.not_before_unix_ms=not_before;max_seq=std::max(max_seq,t.sequence);
 if(t.state==TaskState::Running)t.state=TaskState::Pending;
 else if(t.state==TaskState::CancelRequested)t.state=TaskState::Cancelled;
 loaded.emplace(t.id,std::move(t));
 }if(rc!=SQLITE_DONE&&ok)ok=false;}sqlite3_finalize(st);sqlite3_close(db);
 if (!has_metadata && !loaded.empty()) ok=false;
 if (!ok || next == 0 || next <= max_seq) {
  return false;
 }
 // Stage the recovered state and commit it to SQLite before replacing the
 // scheduler's current in-memory state. A persistence failure must not leave
 // callers observing a partially applied load.
 auto previous_tasks = std::move(tasks_);
 auto previous_ready = std::move(ready_);
 const auto previous_next_sequence = next_sequence_;
 const auto previous_paused = paused_;
 const auto previous_background_paused = background_paused_;
 const auto previous_resource_background_paused = resource_background_paused_;

 tasks_ = std::move(loaded);
 ready_ = {};
 next_sequence_ = next;
 paused_ = paused;
 background_paused_ = false;
 resource_background_paused_ = false;
 for (const auto& [id, task] : tasks_) {
  (void)id;
  if (task.state == TaskState::Pending) queue_locked(task);
 }
 if (save_locked()) return true;

 tasks_ = std::move(previous_tasks);
 ready_ = std::move(previous_ready);
 next_sequence_ = previous_next_sequence;
 paused_ = previous_paused;
 background_paused_ = previous_background_paused;
 resource_background_paused_ = previous_resource_background_paused;
 return false;
}
bool Scheduler::save()const{std::lock_guard lock(mutex_);return save_locked();}
bool Scheduler::save_locked()const{
 sqlite3* db=open_database(persistence_file_);if(!db)return false;bool ok=exec_sql(db,"BEGIN IMMEDIATE;")&&exec_sql(db,"DELETE FROM scheduled_tasks;");
 sqlite3_stmt* st=nullptr;if(ok)ok=sqlite3_prepare_v2(db,"INSERT INTO scheduled_tasks(id,payload,priority,state,sequence,attempts,not_before_ms) VALUES(?1,?2,?3,?4,?5,?6,?7);",-1,&st,nullptr)==SQLITE_OK;
 if(ok)for(const auto& [id,t]:tasks_){sqlite3_reset(st);sqlite3_clear_bindings(st);sqlite3_bind_text(st,1,id.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,t.payload.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int(st,3,static_cast<int>(t.priority));sqlite3_bind_int(st,4,static_cast<int>(t.state));sqlite3_bind_int64(st,5,static_cast<sqlite3_int64>(t.sequence));sqlite3_bind_int64(st,6,static_cast<sqlite3_int64>(t.attempts));sqlite3_bind_int64(st,7,static_cast<sqlite3_int64>(t.not_before_unix_ms));if(sqlite3_step(st)!=SQLITE_DONE){ok=false;break;}}
 sqlite3_finalize(st);if(ok)ok=write_meta(db,"next_sequence",std::to_string(next_sequence_))&&write_meta(db,"paused",paused_?"1":"0");
 if (ok) {
  ok = exec_sql(db, "COMMIT;");
 }
 if (!ok) {
  (void)exec_sql(db, "ROLLBACK;");
 }
 sqlite3_close(db);
 return ok;
}
std::optional<ScheduledTask> Scheduler::find(const std::string& id)const{std::lock_guard lock(mutex_);auto it=tasks_.find(id);if(it==tasks_.end())return std::nullopt;return it->second;}
std::vector<ScheduledTask> Scheduler::snapshot() const {
 std::lock_guard lock(mutex_);
 std::vector<ScheduledTask> result;
 result.reserve(tasks_.size());
 for(const auto& [id,task]:tasks_){(void)id;result.push_back(task);}
 return result;
}
bool Scheduler::is_paused()const{std::lock_guard lock(mutex_);return paused_;}
} // namespace automindai
