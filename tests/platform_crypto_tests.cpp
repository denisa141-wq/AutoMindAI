#include "backup/platform_crypto.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include "test_temp_directory.hpp"
using namespace automind::backup;
static std::string read_all(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}
int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-aes-gcm-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);
    const auto source = root / "plain.bin";
    const auto encrypted = root / "payload.amenc";
    const auto restored = root / "restored.bin";
    const auto empty = root / "empty.bin";
    const auto empty_encrypted = root / "empty.amenc";
    const auto empty_restored = root / "empty-restored.bin";
    {
        std::ofstream out(source, std::ios::binary);
        for (int i = 0; i < 250000; ++i) out << "AutoMindAI authenticated backup payload\n";
    }
    { std::ofstream out(empty, std::ios::binary); }
    PlatformCryptoProvider crypto;
    const auto vector_file = root / "sha256-vector.txt";
    { std::ofstream out(vector_file, std::ios::binary); out << "abc"; }
    const auto known_digest = crypto.sha256_file(vector_file);
    assert(known_digest && *known_digest == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::vector<std::uint8_t> hmac_key(20U, 0x0bU);
    const auto known_mac = crypto.hmac_sha256("Hi There", hmac_key);
    assert(known_mac && *known_mac == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    const auto digest = crypto.sha256_file(source);
    assert(digest && digest->size() == 64U);
    const std::vector<std::uint8_t> key(32U, 0x4bU);
    assert(crypto.encrypt_file(source, encrypted, key));
    assert(read_all(encrypted).substr(0, 8) == "AMENC002");
    assert(read_all(encrypted) != read_all(source));
    assert(crypto.decrypt_file(encrypted, restored, key));
    assert(read_all(restored) == read_all(source));
    const auto restored_digest = crypto.sha256_file(restored);
    assert(restored_digest && *restored_digest == *digest);

    assert(crypto.encrypt_file(empty, empty_encrypted, key));
    assert(crypto.decrypt_file(empty_encrypted, empty_restored, key));
    assert(std::filesystem::file_size(empty_restored) == 0U);

    auto tampered = read_all(encrypted);
    assert(tampered.size() > 64U);
    tampered.back() = static_cast<char>(tampered.back() ^ 0x01);
    { std::ofstream out(encrypted, std::ios::binary | std::ios::trunc); out.write(tampered.data(), static_cast<std::streamsize>(tampered.size())); }
    assert(!crypto.decrypt_file(encrypted, root / "must-not-exist.bin", key));
    assert(!std::filesystem::exists(root / "must-not-exist.bin"));

    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    return 0;
}
