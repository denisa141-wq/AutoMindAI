#include "backup/backup_rotation_coordinator.hpp"
#include "backup/platform_crypto.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

using namespace automind::backup;
namespace fs = std::filesystem;

class TestKeyStore final : public BackupKeyStore {
public:
    std::optional<std::vector<std::uint8_t>> load_or_create(
        const fs::path& path, std::string& error) const override {
        auto existing = load_existing(path, error);
        if (existing) return existing;
        error.clear();
        std::vector<std::uint8_t> key(32U, 0x11U);
        return store_protected(path, key, error)
            ? std::optional<std::vector<std::uint8_t>>(key) : std::nullopt;
    }

    std::optional<std::vector<std::uint8_t>> load_existing(
        const fs::path& path, std::string& error) const override {
        error.clear();
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            error = "Key file does not exist";
            return std::nullopt;
        }
        std::vector<std::uint8_t> key((std::istreambuf_iterator<char>(input)), {});
        if (input.bad() || key.size() != 32U) {
            error = "Key file is malformed";
            return std::nullopt;
        }
        return key;
    }

    bool store_protected(const fs::path& path, std::span<const std::uint8_t> key,
        std::string& error) const override {
        error.clear();
        if (key.size() != 32U || fs::exists(path)) {
            error = "Invalid key or destination already exists";
            return false;
        }
        std::ofstream output(path, std::ios::binary | std::ios::out);
        if (!output) {
            error = "Cannot create key file";
            return false;
        }
        output.write(reinterpret_cast<const char*>(key.data()),
            static_cast<std::streamsize>(key.size()));
        output.flush();
        if (!output.good()) {
            error = "Cannot write key file";
            return false;
        }
#ifndef _WIN32
        std::error_code ec;
        fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write,
            fs::perm_options::replace, ec);
        if (ec) {
            error = "Cannot secure key file";
            return false;
        }
#endif
        return true;
    }
};

int main() {
    const auto root = fs::temp_directory_path() / "automindai-rotation-coordinator-tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "source");
    fs::create_directories(root / "backups");
    fs::create_directories(root / "keys");
#ifndef _WIN32
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
    fs::permissions(root / "keys", fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif
    {
        std::ofstream source(root / "source" / "ecu.bin", std::ios::binary);
        source << "sample ecu flash payload";
        assert(source.good());
    }

    PlatformCryptoProvider crypto;
    TestKeyStore keys;
    const std::vector<std::uint8_t> old_key(32U, 0x31U);
    const std::vector<std::uint8_t> new_key(32U, 0x72U);
    std::string error;
    assert(keys.store_protected(root / "keys" / "master.key", old_key, error));

    auto gate = std::make_shared<BackupOperationGate>();
    BackupManager manager(root / "source", root / "backups", crypto, old_key, gate);
    const auto snapshot = manager.create_snapshot({"ecu.bin"});
    assert(snapshot.success);

    BackupRotationCoordinator coordinator(manager, keys, crypto, root / "backups",
        root / "keys" / "master.key", root / "rotation.journal", root / "rotation.lock");
    assert(coordinator.rotate(old_key, new_key, error));
    assert(error.empty());
    assert(!fs::exists(root / "rotation.journal"));
    assert(!fs::exists(root / "backups.rotation-rollback"));
    assert(!fs::exists(root / "keys" / "master.key.rotation-rollback"));

    BackupManager rotated_manager(root / "source", root / "backups", crypto, new_key, gate);
    const auto verified = rotated_manager.verify_snapshot(snapshot.snapshot_id);
    assert(verified.valid && verified.files.size() == 1U);
    assert(coordinator.recover(error));
    assert(error.empty());

    fs::remove_all(root, ec);
    return 0;
}
