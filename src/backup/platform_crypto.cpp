#include "backup/platform_crypto.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>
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
 if(!ok||length!=32U)return std::nullopt;return to_hex(digest.data(),length);
}
std::optional<std::string> PlatformCryptoProvider::hmac_sha256(std::string_view message,std::span<const std::uint8_t> key) const{
 if(key.empty()||key.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))return std::nullopt;
 std::array<unsigned char,EVP_MAX_MD_SIZE> digest{};unsigned int length=0;
 const auto* result=HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),
  reinterpret_cast<const unsigned char*>(message.data()),message.size(),digest.data(),&length);
 if(!result||length!=32U)return std::nullopt;return to_hex(digest.data(),length);
}
#endif
} // namespace automind::backup
