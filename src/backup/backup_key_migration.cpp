#include "backup/backup_key_migration.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sys/stat.h>
#endif

namespace automind::backup {
namespace {
constexpr std::array<unsigned char,8> kMagic{'A','M','K','E','X','P','0','1'};
constexpr std::uint32_t kIterations=600000U;
constexpr std::uint32_t kMinIterations=600000U;
constexpr std::uint32_t kMaxIterations=2000000U;
constexpr std::size_t kSaltBytes=16U;
constexpr std::size_t kKeyBytes=32U;
constexpr std::size_t kMaxEnvelopeBytes=4096U;
std::atomic<unsigned long long> sequence{0};

struct TempDirectory {
    std::filesystem::path path;
    ~TempDirectory(){std::error_code ec;std::filesystem::remove_all(path,ec);}
};
struct Secret {
    std::vector<std::uint8_t> bytes;
    ~Secret(){volatile std::uint8_t* p=bytes.data();for(std::size_t i=0;i<bytes.size();++i)p[i]=0;}
};
bool random_bytes(std::span<unsigned char> bytes) {
#ifdef _WIN32
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(bytes.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG));
#else
    return RAND_bytes(bytes.data(),static_cast<int>(bytes.size()))==1;
#endif
}
bool derive(std::string_view passphrase,std::span<const unsigned char> salt,
            std::uint32_t iterations,std::span<std::uint8_t> output) {
    if(passphrase.size()<12U||passphrase.size()>1024U||salt.size()!=kSaltBytes||output.size()!=kKeyBytes||
       iterations<kMinIterations||iterations>kMaxIterations)return false;
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg=nullptr;
    if(!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)))return false;
    const auto status=BCryptDeriveKeyPBKDF2(alg,
        reinterpret_cast<PUCHAR>(const_cast<char*>(passphrase.data())),static_cast<ULONG>(passphrase.size()),
        const_cast<PUCHAR>(salt.data()),static_cast<ULONG>(salt.size()),iterations,
        output.data(),static_cast<ULONG>(output.size()),0);
    BCryptCloseAlgorithmProvider(alg,0);
    return BCRYPT_SUCCESS(status);
#else
    return PKCS5_PBKDF2_HMAC(passphrase.data(),static_cast<int>(passphrase.size()),
        salt.data(),static_cast<int>(salt.size()),static_cast<int>(iterations),
        EVP_sha256(),static_cast<int>(output.size()),output.data())==1;
#endif
}
TempDirectory make_temp(std::string& error) {
    TempDirectory result;
    result.path=std::filesystem::temp_directory_path()/("automindai-key-migration-"+std::to_string(++sequence));
    std::error_code ec;
    if(!std::filesystem::create_directory(result.path,ec)||ec){error="Cannot create private key migration staging directory";result.path.clear();return result;}
#ifndef _WIN32
    std::filesystem::permissions(result.path,std::filesystem::perms::owner_all,std::filesystem::perm_options::replace,ec);
    if(ec){std::filesystem::remove_all(result.path,ec);result.path.clear();error="Cannot secure key migration staging directory";}
#endif
    return result;
}
void put_u32(std::ostream& out,std::uint32_t value){
    const std::array<unsigned char,4> b{static_cast<unsigned char>(value),static_cast<unsigned char>(value>>8U),
        static_cast<unsigned char>(value>>16U),static_cast<unsigned char>(value>>24U)};
    out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
}
std::uint32_t get_u32(const unsigned char* b){
    return static_cast<std::uint32_t>(b[0])|(static_cast<std::uint32_t>(b[1])<<8U)|
        (static_cast<std::uint32_t>(b[2])<<16U)|(static_cast<std::uint32_t>(b[3])<<24U);
}
bool publish_private(const std::filesystem::path& temporary,const std::filesystem::path& destination,std::string& error){
    std::error_code ec;
    if(std::filesystem::exists(destination,ec)||ec){error="Export destination already exists or cannot be inspected";return false;}
    auto adjacent=destination;
    adjacent += ".tmp-" + std::to_string(++sequence);
    if(!std::filesystem::copy_file(temporary,adjacent,std::filesystem::copy_options::none,ec)||ec){
        error="Cannot stage encrypted envelope beside destination";return false;
    }
#ifndef _WIN32
    std::filesystem::permissions(adjacent,std::filesystem::perms::owner_read|std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace,ec);
    if(ec){std::filesystem::remove(adjacent,ec);error="Cannot restrict exported envelope permissions";return false;}
#endif
    std::filesystem::rename(adjacent,destination,ec);
    if(ec){std::filesystem::remove(adjacent,ec);error="Cannot atomically publish encrypted key envelope";return false;}
    return true;
}
}

bool BackupKeyMigration::export_key(std::span<const std::uint8_t> master_key,
    const std::filesystem::path& envelope_file,std::string_view passphrase,std::string& error) const {
    error.clear();
    if(master_key.size()!=kKeyBytes||passphrase.size()<12U||passphrase.size()>1024U||
       envelope_file.empty()||envelope_file.filename().empty()){
        error="A 32-byte key, a passphrase of at least 12 characters, and a valid destination are required";return false;
    }
    auto temp=make_temp(error);if(temp.path.empty())return false;
    std::array<unsigned char,kSaltBytes> salt{};
    if(!random_bytes(salt)){error="Cryptographic random generator failed";return false;}
    Secret transfer;transfer.bytes.resize(kKeyBytes);
    if(!derive(passphrase,salt,kIterations,transfer.bytes)){error="PBKDF2 key derivation failed";return false;}
    const auto plain=temp.path/"master.key";
    const auto encrypted=temp.path/"master.key.amenc";
    {std::ofstream out(plain,std::ios::binary|std::ios::trunc);if(!out){error="Cannot stage master key";return false;}
     out.write(reinterpret_cast<const char*>(master_key.data()),static_cast<std::streamsize>(master_key.size()));out.flush();
     if(!out.good()){error="Cannot write staged master key";return false;}}
    if(!crypto_.encrypt_file(plain,encrypted,transfer.bytes)){error="Authenticated encryption failed";return false;}
    const auto payload_size=std::filesystem::file_size(encrypted);
    if(payload_size>kMaxEnvelopeBytes){error="Encrypted key envelope exceeded size limit";return false;}
    auto output_temp=temp.path/"export.tmp";
    {std::ifstream in(encrypted,std::ios::binary);std::ofstream out(output_temp,std::ios::binary|std::ios::trunc);
     if(!in||!out){error="Cannot create encrypted export envelope";return false;}
     out.write(reinterpret_cast<const char*>(kMagic.data()),static_cast<std::streamsize>(kMagic.size()));
     put_u32(out,kIterations);out.write(reinterpret_cast<const char*>(salt.data()),static_cast<std::streamsize>(salt.size()));
     put_u32(out,static_cast<std::uint32_t>(payload_size));
     out<<in.rdbuf();out.flush();if(!out.good()||in.bad()){error="Cannot assemble encrypted export envelope";return false;}}
    std::error_code ec;
    if(!envelope_file.parent_path().empty())std::filesystem::create_directories(envelope_file.parent_path(),ec);
    if(ec){error="Cannot create export directory";return false;}
    return publish_private(output_temp,envelope_file,error);
}

bool BackupKeyMigration::import_key(const std::filesystem::path& envelope_file,
    const std::filesystem::path& destination_key_file,std::string_view passphrase,
    const BackupKeyStore& key_store,const KeyValidator& validator,std::string& error) const {
    error.clear();
    if(passphrase.size()<12U||passphrase.size()>1024U||!validator){
        error="A valid passphrase and snapshot authentication validator are required";return false;
    }
    std::error_code ec;const auto size=std::filesystem::file_size(envelope_file,ec);
    if(ec||size<8U+4U+kSaltBytes+4U+8U||size>kMaxEnvelopeBytes){error="Key envelope size is invalid";return false;}
    std::ifstream in(envelope_file,std::ios::binary);if(!in){error="Cannot open key envelope";return false;}
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    if(in.gcount()!=static_cast<std::streamsize>(bytes.size())||in.bad()){error="Cannot read complete key envelope";return false;}
    if(!std::equal(kMagic.begin(),kMagic.end(),bytes.begin())){error="Unsupported key envelope format";return false;}
    const auto iterations=get_u32(bytes.data()+8U);
    if(iterations<kMinIterations||iterations>kMaxIterations){error="Key envelope KDF parameters are outside accepted limits";return false;}
    std::array<unsigned char,kSaltBytes> salt{};
    std::copy_n(bytes.begin()+12U,kSaltBytes,salt.begin());
    const auto payload_size=get_u32(bytes.data()+12U+kSaltBytes);
    const auto header_size=8U+4U+kSaltBytes+4U;
    if(payload_size==0U||payload_size!=bytes.size()-header_size){error="Key envelope is truncated or contains trailing data";return false;}
    auto temp=make_temp(error);if(temp.path.empty())return false;
    Secret transfer;transfer.bytes.resize(kKeyBytes);
    if(!derive(passphrase,salt,iterations,transfer.bytes)){error="PBKDF2 key derivation failed";return false;}
    const auto encrypted=temp.path/"master.key.amenc";
    const auto plain=temp.path/"master.key";
    {std::ofstream out(encrypted,std::ios::binary|std::ios::trunc);if(!out){error="Cannot stage encrypted key payload";return false;}
     out.write(reinterpret_cast<const char*>(bytes.data()+header_size),static_cast<std::streamsize>(payload_size));out.flush();
     if(!out.good()){error="Cannot write encrypted key payload";return false;}}
    if(!crypto_.decrypt_file(encrypted,plain,transfer.bytes)){error="Wrong passphrase or damaged key envelope";return false;}
    Secret master;
    {std::ifstream key_in(plain,std::ios::binary);if(!key_in){error="Cannot read decrypted key";return false;}
     master.bytes.assign(std::istreambuf_iterator<char>(key_in),{});
     if(key_in.bad()||master.bytes.size()!=kKeyBytes){error="Decrypted master key has invalid length";return false;}}
    bool accepted=false;
    try{accepted=validator(master.bytes);}catch(...){accepted=false;}
    if(!accepted){error="Imported key did not authenticate an existing backup snapshot";return false;}
    return key_store.store_protected(destination_key_file,master.bytes,error);
}
} // namespace automind::backup
