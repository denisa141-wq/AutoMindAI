#include "backup/backup_manager.hpp"
#include "backup/backup_operation_gate.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <system_error>
#include <utility>
#include <unordered_set>
#include <array>
namespace automind::backup {
namespace fs=std::filesystem;
namespace {
std::string path_to_utf8(const fs::path& path) {
 const auto encoded=path.generic_u8string();
 return std::string(reinterpret_cast<const char*>(encoded.data()),encoded.size());
}
fs::path path_from_utf8(const std::string& value) {
 std::u8string encoded;
 encoded.reserve(value.size());
 for(const unsigned char byte:value)encoded.push_back(static_cast<char8_t>(byte));
 try { return fs::path(encoded); }
 catch (...) { return fs::path(value); }
}
struct SecretBuffer {
 std::vector<std::uint8_t> bytes;
 ~SecretBuffer() {
  volatile std::uint8_t* data=bytes.data();
  for(std::size_t i=0;i<bytes.size();++i)data[i]=0;
 }
};
struct ManifestData { unsigned int version{2U}; std::vector<BackupFile> files; };
std::atomic<unsigned long long> sequence{0};

std::optional<std::vector<std::uint8_t>> derive_encryption_key(
    const Sha256Provider& crypto, std::span<const std::uint8_t> master_key,
    std::string_view snapshot_id) {
    const std::string label = "AutoMindAI backup file encryption key v1:" + std::string(snapshot_id);
    const auto hex = crypto.hmac_sha256(label, master_key);
    if (!hex || hex->size() != 64U) return std::nullopt;
    std::vector<std::uint8_t> result;
    result.reserve(32U);
    for (std::size_t i = 0; i < hex->size(); i += 2U) {
        const auto digit = [](char value) -> int {
            if (value >= '0' && value <= '9') return value - '0';
            if (value >= 'a' && value <= 'f') return value - 'a' + 10;
            if (value >= 'A' && value <= 'F') return value - 'A' + 10;
            return -1;
        };
        const int high = digit((*hex)[i]), low = digit((*hex)[i + 1U]);
        if (high < 0 || low < 0) return std::nullopt;
        result.push_back(static_cast<std::uint8_t>((high << 4) | low));
    }
    return result;
}
bool valid_digest(const std::string& value){
 return value.size()==64U&&std::all_of(value.begin(),value.end(),[](unsigned char c){return std::isxdigit(c)!=0;});
}
bool valid_id(const std::string& id){
 return !id.empty()&&id.size()<=80U&&std::all_of(id.begin(),id.end(),[](unsigned char c){return std::isalnum(c)||c=='-'||c=='_';});
}
bool safe_relative(const fs::path& path){
 if(path.empty()||path.is_absolute()||path.has_root_name()||path.has_root_directory())return false;
 for(const auto& part:path)if(part==".."||part=="."||part.empty())return false;
 const auto text=path_to_utf8(path);
 return text.find('\n')==std::string::npos&&text.find('\r')==std::string::npos&&
  text.find('\\')==std::string::npos&&text.find(':')==std::string::npos&&text.find('\0')==std::string::npos;
}
bool has_symlink(const fs::path& root,const fs::path& relative){
 fs::path current=root;
 for(const auto& part:relative){current/=part;std::error_code ec;const auto status=fs::symlink_status(current,ec);
  if(ec==std::errc::no_such_file_or_directory)return false;
  if(ec||fs::is_symlink(status))return true;
 }
 return false;
}
std::string new_id(){
 const auto ticks=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
 return std::to_string(ticks)+"-"+std::to_string(++sequence);
}
bool constant_time_equal(const std::string& left,const std::string& right){
 if(left.size()!=right.size())return false;
 unsigned char diff=0;
 for(std::size_t i=0;i<left.size();++i){
  const auto a=static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(left[i])));
  const auto b=static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(right[i])));
  diff=static_cast<unsigned char>(diff|(a^b));
 }
 return diff==0;
}
bool write_manifest(const fs::path& path,const std::vector<BackupFile>& entries,
 const Sha256Provider& crypto,std::span<const std::uint8_t> key){
 std::ostringstream body;
 body<<"AUTOMINDAI_BACKUP_V3\n";
 for(const auto& item:entries)body<<item.sha256<<' '<<item.size_bytes<<' '<<std::quoted(path_to_utf8(item.relative_path))<<'\n';
 const auto canonical=body.str();
 const auto mac=crypto.hmac_sha256(canonical,key);
 if(!mac||!valid_digest(*mac))return false;
 std::ofstream out(path,std::ios::binary|std::ios::trunc);
 if(!out)return false;
 out<<canonical<<"HMAC-SHA256 "<<*mac<<'\n';
 out.flush();
 return out.good();
}
std::optional<ManifestData> read_manifest(const fs::path& path,
 const Sha256Provider& crypto,std::span<const std::uint8_t> key){
 std::error_code ec;const auto bytes=fs::file_size(path,ec);
 if(ec||bytes>16U*1024U*1024U)return std::nullopt;
 std::ifstream file(path,std::ios::binary);if(!file)return std::nullopt;
 const std::string raw((std::istreambuf_iterator<char>(file)),{});
 if(file.bad())return std::nullopt;
 const auto marker=raw.rfind("HMAC-SHA256 ");
 if(marker==std::string::npos||marker==0U||raw[marker-1U]!='\n')return std::nullopt;
 const auto body=raw.substr(0,marker);
 auto mac_line=raw.substr(marker+12U);
 if(!mac_line.empty()&&mac_line.back()=='\n')mac_line.pop_back();
 if(mac_line.find('\n')!=std::string::npos||!valid_digest(mac_line))return std::nullopt;
 const auto expected=crypto.hmac_sha256(body,key);
 if(!expected||!valid_digest(*expected)||!constant_time_equal(mac_line,*expected))return std::nullopt;
 std::istringstream in(body);std::string magic;
 if(!std::getline(in,magic))return std::nullopt;
 ManifestData result;
 if(magic=="AUTOMINDAI_BACKUP_V2")result.version=2U;
 else if(magic=="AUTOMINDAI_BACKUP_V3")result.version=3U;
 else return std::nullopt;
 std::unordered_set<std::string> seen;std::string line;
 while(std::getline(in,line)){
  if(line.empty())return std::nullopt;
  std::istringstream row(line);std::string digest,name;std::uintmax_t size=0;
  if(!(row>>digest>>size>>std::quoted(name)))return std::nullopt;
  row>>std::ws;if(!row.eof())return std::nullopt;
  fs::path relative=path_from_utf8(name);
  if(!valid_digest(digest)||!safe_relative(relative)||!seen.insert(path_to_utf8(relative)).second||result.files.size()>=100000U)return std::nullopt;
  result.files.push_back({relative,size,digest});
 }
 if(in.bad()||result.files.empty())return std::nullopt;
 return result;
}
}
BackupManager::BackupManager(fs::path source_root,fs::path backup_root,const Sha256Provider& crypto_provider,
 std::span<const std::uint8_t> manifest_key,
 std::shared_ptr<BackupOperationGate> operation_gate)
 :source_root_(std::move(source_root)),backup_root_(std::move(backup_root)),
  crypto_provider_(crypto_provider),manifest_key_(manifest_key),
  operation_gate_(operation_gate ? std::move(operation_gate) : std::make_shared<BackupOperationGate>()){}
BackupResult BackupManager::create_snapshot(const std::vector<fs::path>& files)const{
 auto operation_guard = operation_gate_->acquire();
 if(manifest_key_.size()<32U)return {false,{},"Manifest key must contain at least 32 bytes"};
 std::error_code ec;const auto source=fs::weakly_canonical(source_root_,ec);
 if(ec||!fs::is_directory(source))return {false,{},"Source root unavailable"};
 fs::create_directories(backup_root_,ec);if(ec)return {false,{},"Cannot create backup root"};
 const auto backup=fs::weakly_canonical(backup_root_,ec);if(ec)return {false,{},"Cannot resolve backup root"};
 auto s=source.begin();auto b=backup.begin();bool nested=true;
 for(;s!=source.end();++s){if(b==backup.end()||*s!=*b){nested=false;break;}++b;}
 if(nested)return {false,{},"Backup root must be outside source root"};
 if(files.empty())return {false,{},"No files selected"};
 const auto id=new_id();const auto stage=backup/(".staging-"+id);const auto published=backup/id;
 fs::create_directory(stage,ec);if(ec)return {false,{},"Cannot create staging directory"};
#ifndef _WIN32
 fs::permissions(stage,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(ec){std::error_code ignored;fs::remove_all(stage,ignored);return {false,{},"Cannot restrict staging directory permissions"};}
#endif
 const auto cleanup=[&]{std::error_code ignored;fs::remove_all(stage,ignored);};
 auto derived_key=derive_encryption_key(crypto_provider_,manifest_key_,id);
 if(!derived_key){cleanup();return {false,{},"Cannot derive encryption key"};}
 SecretBuffer encryption_key{std::move(*derived_key)};
 std::vector<BackupFile> entries;
 for(const auto& relative:files){
  if(!safe_relative(relative)||has_symlink(source,relative)){cleanup();return {false,{},"Unsafe path or symbolic link"};}
  const auto input=source/relative;const auto status=fs::symlink_status(input,ec);
  if(ec||!fs::is_regular_file(status)){cleanup();return {false,{},"Input is not a regular file"};}
  if(std::any_of(entries.begin(),entries.end(),[&](const BackupFile& item){return item.relative_path==relative;})){
   cleanup();return {false,{},"Duplicate input path"};
  }
  const auto digest=crypto_provider_.sha256_file(input);
  if(!digest||!valid_digest(*digest)){cleanup();return {false,{},"SHA-256 provider failed"};}
  const auto size=fs::file_size(input,ec);if(ec){cleanup();return {false,{},"Cannot read input size"};}
  auto encrypted_relative=relative;
  encrypted_relative+=fs::path(".amenc");
  const auto output=stage/"files"/encrypted_relative;
  fs::create_directories(output.parent_path(),ec);
  if(ec){cleanup();return {false,{},"Cannot create encrypted snapshot tree"};}
  const bool encrypted=crypto_provider_.encrypt_file(input,output,encryption_key.bytes);
  if(!encrypted){cleanup();return {false,{},"AES-256-GCM encryption failed"};}
  const auto verify_dir=stage/".verify";fs::create_directories(verify_dir,ec);
  if(ec){cleanup();return {false,{},"Cannot create verification staging directory"};}
  const auto plaintext_check=verify_dir/relative;
  fs::create_directories(plaintext_check.parent_path(),ec);
  if(ec||!crypto_provider_.decrypt_file(output,plaintext_check,encryption_key.bytes)){
   cleanup();return {false,{},"Encrypted snapshot authentication failed"};
  }
  const auto copied_size=fs::file_size(plaintext_check,ec);
  const auto copied_digest=crypto_provider_.sha256_file(plaintext_check);
  fs::remove(plaintext_check,ec);
  if(ec||copied_size!=size||!copied_digest||*copied_digest!=*digest){
   cleanup();return {false,{},"Encrypted snapshot integrity check failed"};
  }
  entries.push_back({relative,size,*digest});
 }
 fs::remove_all(stage/".verify",ec);
 if(ec){cleanup();return {false,{},"Cannot remove plaintext verification staging"};}
 if(!write_manifest(stage/"manifest.txt",entries,crypto_provider_,manifest_key_)){cleanup();return {false,{},"Cannot write authenticated manifest"};}
 fs::rename(stage,published,ec);if(ec){cleanup();return {false,{},"Cannot publish snapshot atomically"};}
 return {true,id,{}};
}
VerificationResult BackupManager::verify_snapshot(const std::string& id)const{
 auto operation_guard = operation_gate_->acquire();
 VerificationResult result;
 if(manifest_key_.size()<32U){result.errors.push_back("Manifest key must contain at least 32 bytes");return result;}
 if(!valid_id(id)){result.errors.push_back("Invalid snapshot ID");return result;}
 std::error_code ec;
 const auto snapshot=backup_root_/id;
 if(has_symlink(backup_root_,id)){result.errors.push_back("Snapshot path contains a symbolic link");return result;}
 if(has_symlink(snapshot,"manifest.txt")){result.errors.push_back("Manifest path contains a symbolic link");return result;}
 const auto manifest_status=fs::symlink_status(snapshot/"manifest.txt",ec);
 if(ec||!fs::is_regular_file(manifest_status)){result.errors.push_back("Manifest is missing or not a regular file");return result;}
 const auto manifest=read_manifest(snapshot/"manifest.txt",crypto_provider_,manifest_key_);
 if(!manifest){result.errors.push_back("Manifest missing, unauthenticated or malformed");return result;}
 result.format_version=manifest->version;
 const auto verify_root=fs::temp_directory_path(ec)/("automindai-verify-"+new_id());
 if(ec){result.errors.push_back("Cannot locate temporary verification directory");return result;}
 fs::create_directory(verify_root,ec);
 if(ec){result.errors.push_back("Cannot create temporary verification directory");return result;}
#ifndef _WIN32
 fs::permissions(verify_root,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(ec){std::error_code ignored;fs::remove_all(verify_root,ignored);result.errors.push_back("Cannot secure temporary verification directory");return result;}
#endif
 const auto cleanup=[&]{std::error_code ignored;fs::remove_all(verify_root,ignored);};
 SecretBuffer encryption_key;
 if(manifest->version==3U){
  auto derived=derive_encryption_key(crypto_provider_,manifest_key_,id);
  if(!derived){cleanup();result.errors.push_back("Cannot derive encryption key");return result;}
  encryption_key.bytes=std::move(*derived);
 }
 for(const auto& item:manifest->files){
  auto stored_relative=item.relative_path;
  if(manifest->version==3U)stored_relative+=fs::path(".amenc");
  const auto stored=snapshot/"files"/stored_relative;
  if(has_symlink(snapshot,fs::path("files")/stored_relative)||
     !fs::is_regular_file(fs::symlink_status(stored,ec))||ec){
   ec.clear();result.errors.push_back("Missing or unsafe snapshot file: "+path_to_utf8(item.relative_path));continue;
  }
  fs::path content=stored;
  if(manifest->version==3U){
   content=verify_root/item.relative_path;
   fs::create_directories(content.parent_path(),ec);
   if(ec||!crypto_provider_.decrypt_file(stored,content,encryption_key.bytes)){
    ec.clear();result.errors.push_back("Encrypted file authentication failed: "+path_to_utf8(item.relative_path));continue;
   }
  }
  const auto size=fs::file_size(content,ec);const auto digest=crypto_provider_.sha256_file(content);
  if(ec||size!=item.size_bytes||!digest||*digest!=item.sha256){
   ec.clear();result.errors.push_back("Integrity mismatch: "+path_to_utf8(item.relative_path));
  }else result.files.push_back(item);
 }
 cleanup();
 result.valid=result.errors.empty()&&result.files.size()==manifest->files.size();
 return result;
}
BackupResult BackupManager::restore_snapshot(const std::string& id)const{
 auto operation_guard = operation_gate_->acquire();
 const auto verified=verify_snapshot(id);if(!verified.valid)return {false,id,"Snapshot verification failed"};
 std::error_code ec;const auto source=fs::weakly_canonical(source_root_,ec);
 if(ec||!fs::is_directory(source))return {false,id,"Source root unavailable"};
 const auto stage=source/(".automindai-restore-"+id);const auto rollback=source/(".automindai-rollback-"+id);
 if(fs::exists(stage)||fs::exists(rollback))return {false,id,"Restore staging path exists"};
 fs::create_directory(stage,ec);if(ec)return {false,id,"Cannot create restore stage"};
 fs::create_directory(rollback,ec);if(ec){fs::remove_all(stage);return {false,id,"Cannot create rollback directory"};}
#ifndef _WIN32
 fs::permissions(stage,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(!ec)fs::permissions(rollback,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(ec){std::error_code ignored;fs::remove_all(stage,ignored);fs::remove_all(rollback,ignored);return {false,id,"Cannot secure restore staging directories"};}
#endif
 const auto cleanup=[&]{std::error_code ignored;fs::remove_all(stage,ignored);fs::remove_all(rollback,ignored);};
 const auto snapshot_files=backup_root_/id/"files";
 SecretBuffer encryption_key;
 if(verified.format_version==3U){
  auto derived=derive_encryption_key(crypto_provider_,manifest_key_,id);
  if(!derived){cleanup();return {false,id,"Cannot derive encryption key"};}
  encryption_key.bytes=std::move(*derived);
 }
 for(const auto& item:verified.files){
  const auto staged=stage/item.relative_path;fs::create_directories(staged.parent_path(),ec);
  if(ec){cleanup();return {false,id,"Cannot prepare restore tree"};}
  if(verified.format_version==3U){
   auto encrypted_relative=item.relative_path;
   encrypted_relative+=fs::path(".amenc");
   if(!crypto_provider_.decrypt_file(snapshot_files/encrypted_relative,staged,encryption_key.bytes)){
    cleanup();return {false,id,"Cannot authenticate/decrypt snapshot file"};
   }
  }else{
   fs::copy_file(snapshot_files/item.relative_path,staged,fs::copy_options::none,ec);
   if(ec){cleanup();return {false,id,"Cannot stage legacy snapshot file"};}
  }
  const auto digest=crypto_provider_.sha256_file(staged);
  const auto size=fs::file_size(staged,ec);
  if(ec||size!=item.size_bytes||!digest||*digest!=item.sha256){
   cleanup();return {false,id,"Staged restore integrity failure"};
  }
 }
 std::vector<fs::path> committed;bool immediate_rollback_failed=false;
 for(const auto& item:verified.files){
  const auto target=source/item.relative_path;const auto staged=stage/item.relative_path;const auto old=rollback/item.relative_path;
  if(has_symlink(source,item.relative_path))ec=std::make_error_code(std::errc::permission_denied);
  else fs::create_directories(target.parent_path(),ec);
  if(ec)break;
  const bool existed=fs::exists(target,ec);if(ec)break;
  if(existed){
   if(!fs::is_regular_file(target,ec)||ec){if(!ec)ec=std::make_error_code(std::errc::invalid_argument);break;}
   fs::create_directories(old.parent_path(),ec);if(ec)break;
   fs::rename(target,old,ec);if(ec)break;
  }
  fs::rename(staged,target,ec);
  if(ec){if(existed){std::error_code re;fs::rename(old,target,re);if(re)immediate_rollback_failed=true;}break;}
  committed.push_back(item.relative_path);
 }
 if(ec){
  bool rollback_ok=!immediate_rollback_failed;
  for(auto it=committed.rbegin();it!=committed.rend();++it){
   std::error_code re;fs::remove(source/ *it,re);if(re)rollback_ok=false;
   const auto old=rollback/ *it;re.clear();
   if(fs::exists(old,re)&&!re){fs::rename(old,source/ *it,re);if(re)rollback_ok=false;}
   else if(re)rollback_ok=false;
  }
  std::error_code ignored;fs::remove_all(stage,ignored);
  if(rollback_ok){fs::remove_all(rollback,ignored);return {false,id,"Restore failed; original files rolled back"};}
  return {false,id,"Rollback incomplete; recovery data preserved at "+rollback.string()};
 }
 cleanup();return {true,id,{}};
}


BackupResult BackupManager::rekey_snapshot_store(const fs::path& destination_root,
    std::span<const std::uint8_t> new_master_key) const {
 auto operation_guard = operation_gate_->acquire();
 if(manifest_key_.size()!=32U||new_master_key.size()!=32U)
  return {false,{},"Old and new master keys must be exactly 32 bytes"};
 if(destination_root.empty()||destination_root.filename().empty())
  return {false,{},"A dedicated destination directory is required"};
 std::error_code ec;
 const auto source_root=fs::weakly_canonical(backup_root_,ec);
 if(ec||!fs::is_directory(source_root))
  return {false,{},"Source snapshot store is unavailable"};
 const auto parent=destination_root.parent_path().empty()?fs::current_path(ec):destination_root.parent_path();
 if(ec)return {false,{},"Cannot resolve destination parent"};
 fs::create_directories(parent,ec);
 if(ec)return {false,{},"Cannot create destination parent"};
 const auto canonical_parent=fs::weakly_canonical(parent,ec);
 if(ec)return {false,{},"Cannot resolve destination parent"};
 const auto target=(canonical_parent/destination_root.filename()).lexically_normal();
 const auto is_within=[](const fs::path& outer,const fs::path& inner){
  auto a=outer.begin(),b=inner.begin();
  for(;a!=outer.end();++a,++b)if(b==inner.end()||*a!=*b)return false;
  return true;
 };
 if(target==source_root||is_within(source_root,target)||is_within(target,source_root))
  return {false,{},"Destination store must be separate from the source store"};
 if(fs::exists(target,ec)||ec)
  return {false,{},"Destination store already exists or cannot be inspected"};

 for(fs::directory_iterator it(source_root,ec),end;!ec&&it!=end;it.increment(ec)){
  const auto name=it->path().filename().string();
  if(!valid_id(name))continue;
  const auto status=it->symlink_status(ec);
  if(ec||fs::is_symlink(status)||!fs::is_directory(status))
   return {false,name,"Rotation aborted: unsafe snapshot-store entry"};
 }
 if(ec)return {false,{},"Cannot enumerate source snapshot store"};
 const auto snapshots=list_snapshots();
 if(snapshots.empty())return {false,{},"No snapshots are available to rotate"};
 for(const auto& item:snapshots)
  if(!item.valid)return {false,item.id,"Rotation aborted: an existing snapshot is invalid"};
 if(!fs::create_directory(target,ec)||ec)
  return {false,{},"Cannot create destination snapshot store"};
#ifndef _WIN32
 fs::permissions(target,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(ec){std::error_code ignored;fs::remove_all(target,ignored);return {false,{},"Cannot secure destination snapshot store"};}
#endif
 const auto cleanup=[&]{std::error_code ignored;fs::remove_all(target,ignored);};
 const auto work=target/".rekey-work";
 if(!fs::create_directory(work,ec)||ec){cleanup();return {false,{},"Cannot create private rekey workspace"};}
#ifndef _WIN32
 fs::permissions(work,fs::perms::owner_all,fs::perm_options::replace,ec);
 if(ec){cleanup();return {false,{},"Cannot secure rekey workspace"};}
#endif
 std::size_t converted=0U;
 for(const auto& snapshot_info:snapshots){
  const auto id=snapshot_info.id;
  const auto old_snapshot=source_root/id;
  const auto new_snapshot=target/id;
  if(!fs::create_directory(new_snapshot,ec)||ec){cleanup();return {false,id,"Cannot stage rotated snapshot"};}
  const auto manifest=read_manifest(old_snapshot/"manifest.txt",crypto_provider_,manifest_key_);
  if(!manifest){cleanup();return {false,id,"Cannot authenticate source snapshot manifest"};}
  SecretBuffer old_file_key;
  if(manifest->version==3U){
   auto derived=derive_encryption_key(crypto_provider_,manifest_key_,id);
   if(!derived){cleanup();return {false,id,"Cannot derive source snapshot key"};}
   old_file_key.bytes=std::move(*derived);
  }
  auto new_derived=derive_encryption_key(crypto_provider_,new_master_key,id);
  if(!new_derived){cleanup();return {false,id,"Cannot derive destination snapshot key"};}
  SecretBuffer new_file_key{std::move(*new_derived)};
  std::vector<BackupFile> entries;
  entries.reserve(manifest->files.size());
  for(const auto& item:manifest->files){
   auto old_relative=item.relative_path;
   if(manifest->version==3U)old_relative+=fs::path(".amenc");
   const auto old_file=old_snapshot/"files"/old_relative;
   if(has_symlink(old_snapshot,fs::path("files")/old_relative)){
    cleanup();return {false,id,"Source snapshot contains a symbolic link"};
   }
   const auto old_status=fs::symlink_status(old_file,ec);
   if(ec||!fs::is_regular_file(old_status)){
    cleanup();return {false,id,"Source snapshot file is missing or unsafe"};
   }
   const auto plaintext=work/item.relative_path;
   fs::create_directories(plaintext.parent_path(),ec);
   if(ec){cleanup();return {false,id,"Cannot prepare private plaintext staging"};}
   bool recovered=false;
   if(manifest->version==3U)recovered=crypto_provider_.decrypt_file(old_file,plaintext,old_file_key.bytes);
   else {recovered=fs::copy_file(old_file,plaintext,fs::copy_options::none,ec)&&!ec;}
   if(!recovered){cleanup();return {false,id,"Cannot authenticate or stage source snapshot payload"};}
   const auto plain_size=fs::file_size(plaintext,ec);
   const auto plain_digest=crypto_provider_.sha256_file(plaintext);
   if(ec||plain_size!=item.size_bytes||!plain_digest||*plain_digest!=item.sha256){
    cleanup();return {false,id,"Source snapshot payload integrity check failed"};
   }
   auto new_relative=item.relative_path;
   new_relative+=fs::path(".amenc");
   const auto encrypted_output=new_snapshot/"files"/new_relative;
   fs::create_directories(encrypted_output.parent_path(),ec);
   if(ec||!crypto_provider_.encrypt_file(plaintext,encrypted_output,new_file_key.bytes)){
    cleanup();return {false,id,"Cannot encrypt rotated snapshot payload"};
   }
   const auto checked=work/"verify-new"/item.relative_path;
   fs::create_directories(checked.parent_path(),ec);
   if(ec||!crypto_provider_.decrypt_file(encrypted_output,checked,new_file_key.bytes)){
    cleanup();return {false,id,"Rotated payload authentication check failed"};
   }
   const auto checked_size=fs::file_size(checked,ec);
   const auto checked_digest=crypto_provider_.sha256_file(checked);
   std::error_code remove_error;
   fs::remove(checked,remove_error);
   fs::remove(plaintext,remove_error);
   if(ec||remove_error||checked_size!=item.size_bytes||!checked_digest||*checked_digest!=item.sha256){
    cleanup();return {false,id,"Rotated payload integrity check failed"};
   }
   entries.push_back(item);
  }
  if(!write_manifest(new_snapshot/"manifest.txt",entries,crypto_provider_,new_master_key)){
   cleanup();return {false,id,"Cannot write rotated authenticated manifest"};
  }
  ++converted;
 }
 fs::remove_all(work,ec);
 if(ec){cleanup();return {false,{},"Cannot remove plaintext rekey workspace"};}
 BackupManager verifier(source_root_,target,crypto_provider_,new_master_key,operation_gate_);
 for(const auto& item:snapshots){
  const auto checked=verifier.verify_snapshot(item.id);
  if(!checked.valid){cleanup();return {false,item.id,"Post-rotation snapshot verification failed"};}
 }
 return {true,"rotated-"+std::to_string(converted),{}};
}


std::vector<SnapshotInfo> BackupManager::list_snapshots() const {
 auto operation_guard = operation_gate_->acquire();
 std::vector<SnapshotInfo> snapshots;
 std::error_code ec;
 if(!fs::exists(backup_root_,ec)||ec)return snapshots;
 for(fs::directory_iterator it(backup_root_,ec),end;!ec&&it!=end;it.increment(ec)){
  const auto name=it->path().filename().string();
  if(!valid_id(name))continue;
  const auto status=it->symlink_status(ec);
  if(ec){ec.clear();continue;}
  if(fs::is_symlink(status)||!fs::is_directory(status))continue;
  const auto verified=verify_snapshot(name);
  snapshots.push_back({name,verified.valid,verified.format_version,verified.errors});
 }
 std::sort(snapshots.begin(),snapshots.end(),[](const SnapshotInfo& a,const SnapshotInfo& b){
  return a.id>b.id;
 });
 return snapshots;
}

PruneResult BackupManager::prune_snapshots(std::size_t keep_last,bool dry_run) const {
 auto operation_guard = operation_gate_->acquire();
 PruneResult result;
 if(keep_last==0U){result.errors.push_back("Retention must preserve at least one verified snapshot");return result;}
 const auto snapshots=list_snapshots();
 std::size_t valid_kept=0;
 for(const auto& snapshot:snapshots){
  if(!snapshot.valid){result.preserved.push_back(snapshot.id);continue;}
  if(valid_kept<keep_last){result.preserved.push_back(snapshot.id);++valid_kept;}
  else result.candidates.push_back(snapshot.id);
 }
 if(dry_run)return result;
 for(const auto& id:result.candidates){
  const auto check=verify_snapshot(id);
  if(!check.valid){result.preserved.push_back(id);result.errors.push_back("Snapshot changed during prune; preserved: "+id);continue;}
  std::error_code ec;
  const auto path=backup_root_/id;
  const auto status=fs::symlink_status(path,ec);
  if(ec||fs::is_symlink(status)||!fs::is_directory(status)){
   result.preserved.push_back(id);result.errors.push_back("Unsafe snapshot path; preserved: "+id);continue;
  }
  fs::remove_all(path,ec);
  if(ec){result.preserved.push_back(id);result.errors.push_back("Cannot remove snapshot "+id+": "+ec.message());}
  else result.removed.push_back(id);
 }
 return result;
}

} // namespace automind::backup
