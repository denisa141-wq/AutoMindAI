#include "backup/backup_manager.hpp"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <vector>
#include "test_temp_directory.hpp"
namespace fs=std::filesystem;
using namespace automind::backup;
class TestDigest final:public Sha256Provider{
public:
 std::optional<std::string> sha256_file(const fs::path& path)const override{
  std::ifstream in(path,std::ios::binary);if(!in)return std::nullopt;
  unsigned long long hash=1469598103934665603ULL;char value{};
  while(in.get(value)){hash^=static_cast<unsigned char>(value);hash*=1099511628211ULL;}
  std::ostringstream out;out<<std::hex<<std::setfill('0')<<std::setw(16)<<hash;
  const auto block=out.str();return block+block+block+block;
 }
 std::optional<std::string> hmac_sha256(std::string_view message,std::span<const std::uint8_t> key)const override{
  unsigned long long hash=1469598103934665603ULL;
  for(const auto value:key){hash^=value;hash*=1099511628211ULL;}
  for(const auto value:message){hash^=static_cast<unsigned char>(value);hash*=1099511628211ULL;}
  std::ostringstream out;out<<std::hex<<std::setfill('0')<<std::setw(16)<<hash;
  const auto block=out.str();return block+block+block+block;
 }
 bool encrypt_file(const fs::path& input,const fs::path& output,std::span<const std::uint8_t> key)const override{
  if (key.size() != 32U) return false;
  std::ifstream in(input, std::ios::binary);
  std::ofstream out(output, std::ios::binary | std::ios::trunc);
  if (!in || !out) return false;
  char value{};
  std::size_t index = 0;
  while(in.get(value)){out.put(static_cast<char>(static_cast<unsigned char>(value)^key[index%key.size()]));++index;}
  return in.eof()&&out.good();
 }
 bool decrypt_file(const fs::path& input,const fs::path& output,std::span<const std::uint8_t> key)const override{
  return encrypt_file(input,output,key);
 }
};
static void write_file(const fs::path& path,const std::string& value){
 fs::create_directories(path.parent_path());std::ofstream out(path,std::ios::binary);out<<value;
}
int main(){
 const auto temp=automindai::test_support::unique_temp_path("automindai-backup-manager-tests");fs::remove_all(temp);
 const auto source=temp/"source";const auto backup=temp/"backups";fs::create_directories(source);
 write_file(source/"config"/"assistant.ini","voice=ru\n");write_file(source/"knowledge"/"notes.db","sample-data");
 TestDigest digest;const std::vector<std::uint8_t> manifest_key(32U,0x5aU);
 BackupManager manager(source,backup,digest,manifest_key);
 const auto created=manager.create_snapshot({"config/assistant.ini","knowledge/notes.db"});
 assert(created.success&&!created.snapshot_id.empty());
 assert(fs::exists(backup/created.snapshot_id/"files"/"config"/"assistant.ini.amenc"));
 {std::ifstream stored(backup/created.snapshot_id/"files"/"config"/"assistant.ini.amenc",std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(stored)),{});assert(bytes!="voice=ru\n");}
 const auto verified=manager.verify_snapshot(created.snapshot_id);assert(verified.valid&&verified.files.size()==2U);
 const fs::path unicode_path(u8"knowledge/\u043f\u0430\u043c\u044f\u0442\u044c.txt");
 write_file(source/unicode_path,"unicode-content");
 const auto unicode_snapshot=manager.create_snapshot({unicode_path});
 assert(unicode_snapshot.success&&manager.verify_snapshot(unicode_snapshot.snapshot_id).valid);
 write_file(source/unicode_path,"changed");
 assert(manager.restore_snapshot(unicode_snapshot.snapshot_id).success);
 {std::ifstream in(source/unicode_path,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});assert(text=="unicode-content");}
 fs::copy(backup/created.snapshot_id,backup/"moved-snapshot",fs::copy_options::recursive);
 assert(!manager.verify_snapshot("moved-snapshot").valid);
 fs::remove_all(backup/"moved-snapshot");
 write_file(source/"config"/"assistant.ini","voice=en\n");fs::remove(source/"knowledge"/"notes.db");fs::remove_all(source/"knowledge");
 const auto restored=manager.restore_snapshot(created.snapshot_id);assert(restored.success);
 {std::ifstream in(source/"config"/"assistant.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});assert(text=="voice=ru\n");}
 {std::ifstream in(source/"knowledge"/"notes.db",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});assert(text=="sample-data");}
 const auto legacy_file=backup/"0000000000000001-1"/"files"/"config"/"legacy.ini";
 write_file(legacy_file,"legacy-v2-data");
 const auto legacy_digest=digest.sha256_file(legacy_file);
 assert(legacy_digest);
 std::ostringstream legacy_body;
 legacy_body<<"AUTOMINDAI_BACKUP_V2\n"<<*legacy_digest<<' '<<fs::file_size(legacy_file)<<' '<<std::quoted(std::string("config/legacy.ini"))<<'\n';
 const auto legacy_mac=digest.hmac_sha256(legacy_body.str(),manifest_key);
 assert(legacy_mac);
 write_file(backup/"0000000000000001-1"/"manifest.txt",legacy_body.str()+"HMAC-SHA256 "+*legacy_mac+"\n");
 const auto legacy_verified=manager.verify_snapshot("0000000000000001-1");
 assert(legacy_verified.valid&&legacy_verified.format_version==2U);
 write_file(source/"config"/"legacy.ini","overwritten");
 assert(manager.restore_snapshot("0000000000000001-1").success);
 {std::ifstream in(source/"config"/"legacy.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});assert(text=="legacy-v2-data");}

 const std::vector<std::uint8_t> rotated_key(32U,0x3cU);
 const auto rotated_store=temp/"rotated-backups";
 const auto rotation=manager.rekey_snapshot_store(rotated_store,rotated_key);
 assert(rotation.success&&rotation.snapshot_id=="rotated-3");
 BackupManager rotated_manager(source,rotated_store,digest,rotated_key);
 for(const auto& item:manager.list_snapshots()){
  assert(item.valid&&rotated_manager.verify_snapshot(item.id).valid);
 }
 assert(manager.verify_snapshot(created.snapshot_id).valid);
 assert(rotated_manager.verify_snapshot(created.snapshot_id).valid);
 const auto manifest=backup/created.snapshot_id/"manifest.txt";std::string original_manifest;
 {std::ifstream in(manifest,std::ios::binary);original_manifest.assign(std::istreambuf_iterator<char>(in),{});}
 {std::ofstream out(manifest,std::ios::binary|std::ios::app);out<<"truncated malformed manifest record";}
 assert(!manager.verify_snapshot(created.snapshot_id).valid);

 const auto rejected_rotation=temp/"rejected-rotated-store";
 assert(!manager.rekey_snapshot_store(rejected_rotation,rotated_key).success);
 assert(!fs::exists(rejected_rotation));
 {std::ofstream out(manifest,std::ios::binary|std::ios::trunc);out<<original_manifest;}
 {auto altered=original_manifest;const auto pos=altered.find("assistant.ini");assert(pos!=std::string::npos);altered[pos]='V';
  std::ofstream out(manifest,std::ios::binary|std::ios::trunc);out<<altered;}
 assert(!manager.verify_snapshot(created.snapshot_id).valid);
 {std::ofstream out(manifest,std::ios::binary|std::ios::trunc);out<<original_manifest;}
 write_file(backup/created.snapshot_id/"files"/"knowledge"/"notes.db.amenc","tampered");
 assert(!manager.verify_snapshot(created.snapshot_id).valid);
 assert(!manager.restore_snapshot(created.snapshot_id).success);
 assert(!manager.create_snapshot({"../outside.txt"}).success);
 assert(!manager.create_snapshot({"..\\outside.txt"}).success);
 assert(!manager.create_snapshot({"config:alternate-stream"}).success);
 assert(!manager.create_snapshot({}).success);
 assert(!manager.create_snapshot({"config/assistant.ini","config/assistant.ini"}).success);
 const std::vector<std::uint8_t> short_key(16U,0x5aU);
 BackupManager no_key(source,backup,digest,short_key);
 assert(!no_key.create_snapshot({"config/assistant.ini"}).success);
 const std::vector<std::uint8_t> wrong_key(32U,0xa5U);
 BackupManager wrong_key_manager(source,backup,digest,wrong_key);
 assert(!wrong_key_manager.verify_snapshot(created.snapshot_id).valid);
 const auto second=manager.create_snapshot({"config/assistant.ini"});
 assert(second.success);
 write_file(source/"config"/"assistant.ini","voice=fr\n");
 const auto third=manager.create_snapshot({"config/assistant.ini"});
 assert(third.success);
 const auto listing=manager.list_snapshots();
 assert(listing.size()>=3U);
 const auto dry=manager.prune_snapshots(1U,true);
 assert(dry.removed.empty());
 assert(std::find(dry.candidates.begin(),dry.candidates.end(),second.snapshot_id)!=dry.candidates.end());
 const auto pruned=manager.prune_snapshots(1U,false);
 assert(std::find(pruned.removed.begin(),pruned.removed.end(),second.snapshot_id)!=pruned.removed.end());
 assert(manager.verify_snapshot(third.snapshot_id).valid);
 assert(!manager.verify_snapshot(second.snapshot_id).valid);
 assert(!manager.prune_snapshots(0U,false).errors.empty());
 BackupManager nested(source,source/"nested-backups",digest,manifest_key);
 assert(!nested.create_snapshot({"config/assistant.ini"}).success);
 fs::remove_all(temp);return 0;
}
