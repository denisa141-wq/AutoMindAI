#include "backup/platform_crypto.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>
#ifndef _WIN32
#include <openssl/rand.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
#endif
namespace automind::backup {
namespace {
std::string to_hex(const unsigned char* data,std::size_t size){
 std::ostringstream out; out<<std::hex<<std::setfill('0');
 for(std::size_t i=0;i<size;++i) out<<std::setw(2)<<static_cast<unsigned int>(data[i]);
 return out.str();
}
}
#ifdef _WIN32
namespace {
bool object_size(BCRYPT_ALG_HANDLE alg,ULONG& size){
 ULONG written=0;
 return BCRYPT_SUCCESS(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&size),sizeof(size),&written,0))&&written==sizeof(size);
}
}
std::optional<std::string> PlatformCryptoProvider::sha256_file(const std::filesystem::path& path) const{
 std::ifstream in(path,std::ios::binary); if(!in)return std::nullopt;
 BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr; std::vector<UCHAR> object;
 std::array<UCHAR,32> digest{}; ULONG object_bytes=0;
 bool ok=BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0))&&object_size(alg,object_bytes);
 if(ok){object.resize(object_bytes);ok=BCRYPT_SUCCESS(BCryptCreateHash(alg,&hash,object.data(),object_bytes,nullptr,0,0));}
 std::array<char,65536> buffer{};
 while(ok&&in){in.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));auto count=in.gcount();
  if(count>0){std::streamsize offset=0;while(offset<count&&ok){
   auto chunk=static_cast<ULONG>(std::min<std::streamsize>(count-offset,static_cast<std::streamsize>(std::numeric_limits<ULONG>::max())));
   ok=BCRYPT_SUCCESS(BCryptHashData(hash,reinterpret_cast<PUCHAR>(buffer.data()+offset),chunk,0));offset+=chunk;
  }}
 }
 ok=ok&&in.eof()&&BCRYPT_SUCCESS(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0));
 if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);
 if(!ok)return std::nullopt;return to_hex(digest.data(),digest.size());
}
std::optional<std::string> PlatformCryptoProvider::hmac_sha256(std::string_view message,std::span<const std::uint8_t> key) const{
 if(key.empty()||key.size()>std::numeric_limits<ULONG>::max())return std::nullopt;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;std::vector<UCHAR> object;
 std::array<UCHAR,32> digest{};ULONG object_bytes=0;
 bool ok=BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG))&&object_size(alg,object_bytes);
 if(ok){object.resize(object_bytes);ok=BCRYPT_SUCCESS(BCryptCreateHash(alg,&hash,object.data(),object_bytes,
  const_cast<PUCHAR>(reinterpret_cast<const UCHAR*>(key.data())),static_cast<ULONG>(key.size()),0));}
 std::size_t offset=0;
 while(ok&&offset<message.size()){
  auto chunk=static_cast<ULONG>(std::min<std::size_t>(message.size()-offset,std::numeric_limits<ULONG>::max()));
  ok=BCRYPT_SUCCESS(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(message.data()+offset)),chunk,0));offset+=chunk;
 }
 ok=ok&&BCRYPT_SUCCESS(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0));
 if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);
 if(!ok)return std::nullopt;return to_hex(digest.data(),digest.size());
}
#else
std::optional<std::string> PlatformCryptoProvider::sha256_file(const std::filesystem::path& path) const{
 std::ifstream in(path,std::ios::binary);if(!in)return std::nullopt;
 EVP_MD_CTX* ctx=EVP_MD_CTX_new();if(!ctx)return std::nullopt;
 bool ok=EVP_DigestInit_ex(ctx,EVP_sha256(),nullptr)==1;std::array<char,65536> buffer{};
 while(ok&&in){in.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));auto count=in.gcount();
  if(count>0)ok=EVP_DigestUpdate(ctx,buffer.data(),static_cast<std::size_t>(count))==1;
 }
 std::array<unsigned char,EVP_MAX_MD_SIZE> digest{};unsigned int length=0;
 ok=ok&&in.eof()&&EVP_DigestFinal_ex(ctx,digest.data(),&length)==1;EVP_MD_CTX_free(ctx);
 if (!ok || length != 32U) return std::nullopt;
 return to_hex(digest.data(), length);
}
std::optional<std::string> PlatformCryptoProvider::hmac_sha256(std::string_view message,std::span<const std::uint8_t> key) const{
 if(key.empty()||key.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))return std::nullopt;
 std::array<unsigned char,EVP_MAX_MD_SIZE> digest{};unsigned int length=0;
 const auto* result=HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),
  reinterpret_cast<const unsigned char*>(message.data()),message.size(),digest.data(),&length);
 if (!result || length != 32U) return std::nullopt;
 return to_hex(digest.data(), length);
}
#endif

namespace {
constexpr std::array<unsigned char, 8> kEncryptedMagic{'A','M','E','N','C','0','0','2'};
constexpr std::size_t kChunkBytes = 1024U * 1024U;
constexpr std::size_t kNonceBytes = 12U;
constexpr std::size_t kTagBytes = 16U;

std::array<unsigned char, 20> make_aad(std::uint64_t index, std::uint32_t length) {
    std::array<unsigned char, 20> aad{};
    std::copy(kEncryptedMagic.begin(), kEncryptedMagic.end(), aad.begin());
    for (unsigned int i = 0; i < 8U; ++i)
        aad[8U + i] = static_cast<unsigned char>((index >> (i * 8U)) & 0xffU);
    for (unsigned int i = 0; i < 4U; ++i)
        aad[16U + i] = static_cast<unsigned char>((length >> (i * 8U)) & 0xffU);
    return aad;
}

#ifdef _WIN32
bool cng_crypt_chunk(bool encrypt, std::span<const std::uint8_t> input,
                     std::span<const std::uint8_t> key,
                     std::span<const unsigned char> nonce,
                     std::span<const unsigned char> aad,
                     std::array<unsigned char, kTagBytes>& tag,
                     std::vector<std::uint8_t>& output) {
    if (key.size() != 32U || input.size() > kChunkBytes) return false;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_KEY_HANDLE symmetric_key = nullptr;
    std::vector<UCHAR> key_object;
    ULONG object_size = 0, written = 0;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, nullptr, 0));
    if (ok) ok = BCRYPT_SUCCESS(BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE,
        reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
        static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0));
    if (ok) {
        ok = BCRYPT_SUCCESS(BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&object_size), sizeof(object_size), &written, 0)) &&
            written == sizeof(object_size);
    }
    if (ok) {
        key_object.resize(object_size);
        ok = BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(algorithm, &symmetric_key,
            key_object.data(), object_size,
            reinterpret_cast<PUCHAR>(const_cast<std::uint8_t*>(key.data())),
            static_cast<ULONG>(key.size()), 0));
    }
    if (ok) {
        output.resize(input.size());
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO auth;
        BCRYPT_INIT_AUTH_MODE_INFO(auth);
        auth.pbNonce = const_cast<PUCHAR>(nonce.data());
        auth.cbNonce = static_cast<ULONG>(nonce.size());
        auth.pbAuthData = const_cast<PUCHAR>(aad.data());
        auth.cbAuthData = static_cast<ULONG>(aad.size());
        auth.pbTag = tag.data();
        auth.cbTag = static_cast<ULONG>(tag.size());
        ULONG output_bytes = 0;
        auto* source = input.empty() ? nullptr :
            reinterpret_cast<PUCHAR>(const_cast<std::uint8_t*>(input.data()));
        auto* destination = output.empty() ? nullptr : output.data();
        if (encrypt) {
            ok = BCRYPT_SUCCESS(BCryptEncrypt(symmetric_key, source,
                static_cast<ULONG>(input.size()), &auth, nullptr, 0, destination,
                static_cast<ULONG>(output.size()), &output_bytes, 0));
        } else {
            ok = BCRYPT_SUCCESS(BCryptDecrypt(symmetric_key, source,
                static_cast<ULONG>(input.size()), &auth, nullptr, 0, destination,
                static_cast<ULONG>(output.size()), &output_bytes, 0));
        }
        ok = ok && output_bytes == input.size();
    }
    if (symmetric_key) BCryptDestroyKey(symmetric_key);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) output.clear();
    return ok;
}
bool random_nonce(std::array<unsigned char, kNonceBytes>& nonce) {
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, nonce.data(),
        static_cast<ULONG>(nonce.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}
#else
bool openssl_crypt_chunk(bool encrypt, std::span<const std::uint8_t> input,
                         std::span<const std::uint8_t> key,
                         std::span<const unsigned char> nonce,
                         std::span<const unsigned char> aad,
                         std::array<unsigned char, kTagBytes>& tag,
                         std::vector<std::uint8_t>& output) {
    if (key.size() != 32U || input.size() > kChunkBytes) return false;
    EVP_CIPHER_CTX* context = EVP_CIPHER_CTX_new();
    if (!context) return false;
    output.resize(input.size() + 16U);
    int count = 0, total = 0;
    bool ok = false;
    if (encrypt) {
        ok = EVP_EncryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
             EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN,
                                 static_cast<int>(nonce.size()), nullptr) == 1 &&
             EVP_EncryptInit_ex(context, nullptr, nullptr, key.data(), nonce.data()) == 1 &&
             EVP_EncryptUpdate(context, nullptr, &count, aad.data(),
                               static_cast<int>(aad.size())) == 1;
        if (ok && !input.empty()) {
            ok = EVP_EncryptUpdate(context, output.data(), &count, input.data(),
                                   static_cast<int>(input.size())) == 1;
            total = count;
        }
        if (ok) { ok = EVP_EncryptFinal_ex(context, output.data() + total, &count) == 1; total += count; }
        if (ok) ok = EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_GET_TAG,
                                          static_cast<int>(tag.size()), tag.data()) == 1;
    } else {
        ok = EVP_DecryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
             EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN,
                                 static_cast<int>(nonce.size()), nullptr) == 1 &&
             EVP_DecryptInit_ex(context, nullptr, nullptr, key.data(), nonce.data()) == 1 &&
             EVP_DecryptUpdate(context, nullptr, &count, aad.data(),
                               static_cast<int>(aad.size())) == 1;
        if (ok && !input.empty()) {
            ok = EVP_DecryptUpdate(context, output.data(), &count, input.data(),
                                   static_cast<int>(input.size())) == 1;
            total = count;
        }
        if (ok) ok = EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_TAG,
                                          static_cast<int>(tag.size()), tag.data()) == 1;
        if (ok) { ok = EVP_DecryptFinal_ex(context, output.data() + total, &count) == 1; total += count; }
    }
    EVP_CIPHER_CTX_free(context);
    if (!ok) { output.clear(); return false; }
    output.resize(static_cast<std::size_t>(total));
    return true;
}
bool random_nonce(std::array<unsigned char, kNonceBytes>& nonce) {
    return RAND_bytes(nonce.data(), static_cast<int>(nonce.size())) == 1;
}
#endif

bool crypt_file(bool encrypt, const std::filesystem::path& input_path,
                const std::filesystem::path& output_path,
                std::span<const std::uint8_t> key) {
    if (key.size() != 32U) return false;
    std::ifstream input(input_path, std::ios::binary);
    if (!input) return false;
    std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
    if (!output) return false;

    bool ok = true;
    if (encrypt) {
        output.write(reinterpret_cast<const char*>(kEncryptedMagic.data()),
                     static_cast<std::streamsize>(kEncryptedMagic.size()));
        std::vector<std::uint8_t> buffer(kChunkBytes);
        std::uint64_t index = 0;
        while (ok && input) {
            input.read(reinterpret_cast<char*>(buffer.data()),
                       static_cast<std::streamsize>(buffer.size()));
            const auto count = input.gcount();
            if (count < 0 || static_cast<std::size_t>(count) > kChunkBytes) { ok = false; break; }
            if (count == 0) break;
            const auto length = static_cast<std::uint32_t>(count);
            std::array<unsigned char, kNonceBytes> nonce{};
            std::array<unsigned char, kTagBytes> tag{};
            std::vector<std::uint8_t> encrypted;
            const auto aad = make_aad(index, length);
            ok = random_nonce(nonce);
#ifdef _WIN32
            if (ok) ok = cng_crypt_chunk(true,
                std::span<const std::uint8_t>(buffer.data(), static_cast<std::size_t>(count)),
                key, nonce, aad, tag, encrypted);
#else
            if (ok) ok = openssl_crypt_chunk(true,
                std::span<const std::uint8_t>(buffer.data(), static_cast<std::size_t>(count)),
                key, nonce, aad, tag, encrypted);
#endif
            const std::array<unsigned char, 4> encoded_length{
                static_cast<unsigned char>(length & 0xffU),
                static_cast<unsigned char>((length >> 8U) & 0xffU),
                static_cast<unsigned char>((length >> 16U) & 0xffU),
                static_cast<unsigned char>((length >> 24U) & 0xffU)};
            if (ok) {
                output.write(reinterpret_cast<const char*>(encoded_length.data()), 4);
                output.write(reinterpret_cast<const char*>(nonce.data()), static_cast<std::streamsize>(nonce.size()));
                output.write(reinterpret_cast<const char*>(tag.data()), static_cast<std::streamsize>(tag.size()));
                output.write(reinterpret_cast<const char*>(encrypted.data()), static_cast<std::streamsize>(encrypted.size()));
                ok = output.good();
            }
            ++index;
        }
        ok = ok && input.eof();
    } else {
        std::array<unsigned char, kEncryptedMagic.size()> magic{};
        input.read(reinterpret_cast<char*>(magic.data()), static_cast<std::streamsize>(magic.size()));
        ok = input.gcount() == static_cast<std::streamsize>(magic.size()) && magic == kEncryptedMagic;
        std::uint64_t index = 0;
        while (ok) {
            std::array<unsigned char, 4> encoded_length{};
            input.read(reinterpret_cast<char*>(encoded_length.data()), 4);
            const auto got = input.gcount();
            if (got == 0 && input.eof()) break;
            if (got != 4) { ok = false; break; }
            const auto length = static_cast<std::uint32_t>(encoded_length[0]) |
                (static_cast<std::uint32_t>(encoded_length[1]) << 8U) |
                (static_cast<std::uint32_t>(encoded_length[2]) << 16U) |
                (static_cast<std::uint32_t>(encoded_length[3]) << 24U);
            if (length == 0U || length > kChunkBytes) { ok = false; break; }
            std::array<unsigned char, kNonceBytes> nonce{};
            std::array<unsigned char, kTagBytes> tag{};
            std::vector<std::uint8_t> ciphertext(length), plain;
            input.read(reinterpret_cast<char*>(nonce.data()), static_cast<std::streamsize>(nonce.size()));
            ok = input.gcount() == static_cast<std::streamsize>(nonce.size());
            if (ok) {
                input.read(reinterpret_cast<char*>(tag.data()), static_cast<std::streamsize>(tag.size()));
                ok = input.gcount() == static_cast<std::streamsize>(tag.size());
            }
            if (ok) {
                input.read(reinterpret_cast<char*>(ciphertext.data()), static_cast<std::streamsize>(ciphertext.size()));
                ok = input.gcount() == static_cast<std::streamsize>(ciphertext.size());
            }
            const auto aad = make_aad(index, length);
#ifdef _WIN32
            if (ok) ok = cng_crypt_chunk(false, ciphertext, key, nonce, aad, tag, plain);
#else
            if (ok) ok = openssl_crypt_chunk(false, ciphertext, key, nonce, aad, tag, plain);
#endif
            if (ok) {
                output.write(reinterpret_cast<const char*>(plain.data()), static_cast<std::streamsize>(plain.size()));
                ok = output.good() && plain.size() == length;
            }
            ++index;
        }
        ok = ok && input.eof();
    }
    output.flush();
    ok = ok && output.good();
    output.close();
    if (!ok) {
        std::error_code ignored;
        std::filesystem::remove(output_path, ignored);
    }
    return ok;
}
} // namespace

bool PlatformCryptoProvider::encrypt_file(const std::filesystem::path& input,
    const std::filesystem::path& output, std::span<const std::uint8_t> key) const {
    return crypt_file(true, input, output, key);
}
bool PlatformCryptoProvider::decrypt_file(const std::filesystem::path& input,
    const std::filesystem::path& output, std::span<const std::uint8_t> key) const {
    return crypt_file(false, input, output, key);
}

} // namespace automind::backup
