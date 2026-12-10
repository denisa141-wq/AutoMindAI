#include "backup/platform_crypto.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <vector>
using namespace automind::backup;
int main(){
 const auto file=std::filesystem::temp_directory_path()/"automindai-sha256-vector.txt";
 {std::ofstream out(file,std::ios::binary|std::ios::trunc);out<<"abc";}
 PlatformCryptoProvider crypto;
 const auto digest=crypto.sha256_file(file);
 assert(digest&&*digest=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 const std::vector<std::uint8_t> key(20U,0x0bU);
 const auto mac=crypto.hmac_sha256("Hi There",key);
 assert(mac&&*mac=="b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
 std::error_code ignored;std::filesystem::remove(file,ignored);return 0;
}
