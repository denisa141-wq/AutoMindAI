#include "backup/backup_key_migration.hpp"
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "test_temp_directory.hpp"
using namespace automind::backup;
namespace fs=std::filesystem;

int main(){
    const auto root=automindai::test_support::unique_temp_path("automindai-key-migration-tests");
    std::error_code ec;fs::remove_all(root,ec);fs::create_directories(root);
    PlatformCryptoProvider crypto;
    PlatformBackupKeyStore store;
    BackupKeyMigration migration(crypto);
    std::vector<std::uint8_t> original(32U);
    for(std::size_t i=0;i<original.size();++i)original[i]=static_cast<std::uint8_t>(i*7U+3U);
    const std::string passphrase="correct horse battery staple 2026";
    const auto envelope=root/"transfer"/"master.amkey";
    std::string error;
    assert(migration.export_key(original,envelope,passphrase,error));
    assert(error.empty()&&fs::exists(envelope));
    const auto envelope_bytes=[&](){std::ifstream in(envelope,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});}();
    assert(envelope_bytes.find("AMKEXP01")==0);
    assert(envelope_bytes.find(std::string(reinterpret_cast<const char*>(original.data()),original.size()))==std::string::npos);

    const auto destination=root/"destination"/"private"/"backup.key";
    const auto validator=[&](std::span<const std::uint8_t> candidate){return std::equal(candidate.begin(),candidate.end(),original.begin(),original.end());};
    assert(migration.import_key(envelope,destination,passphrase,store,validator,error));
    assert(error.empty());
    auto loaded=store.load_or_create(destination,error);
    assert(loaded&&*loaded==original);
    secure_clear_key(*loaded);

    assert(!migration.import_key(envelope,root/"wrong"/"backup.key","wrong passphrase value",store,validator,error));
    assert(!fs::exists(root/"wrong"/"backup.key"));
    assert(!migration.import_key(envelope,root/"rejected"/"backup.key",passphrase,store,
        [](std::span<const std::uint8_t>){return false;},error));
    assert(!fs::exists(root/"rejected"/"backup.key"));
    assert(!migration.import_key(envelope,destination,passphrase,store,validator,error));

    auto tampered=envelope_bytes;tampered.back()=static_cast<char>(tampered.back()^0x40);
    const auto damaged=root/"damaged.amkey";
    {std::ofstream out(damaged,std::ios::binary);out.write(tampered.data(),static_cast<std::streamsize>(tampered.size()));}
    assert(!migration.import_key(damaged,root/"damaged-destination"/"backup.key",passphrase,store,validator,error));
    assert(!fs::exists(root/"damaged-destination"/"backup.key"));

    const auto truncated=root/"truncated.amkey";
    {std::ofstream out(truncated,std::ios::binary);out<<"AMKEXP01";}
    assert(!migration.import_key(truncated,root/"truncated-destination"/"backup.key",passphrase,store,validator,error));
    assert(!migration.export_key(original,root/"weak.amkey","short",error));
    assert(!migration.export_key(std::span<const std::uint8_t>(original.data(),16U),root/"short-key.amkey",passphrase,error));
    fs::remove_all(root,ec);
    return 0;
}
