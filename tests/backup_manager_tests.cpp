#include "backup/backup_manager.hpp"

#include <cassert>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>

namespace fs = std::filesystem;
using namespace automind::backup;

class TestDigest final : public Sha256Provider {
public:
    std::optional<std::string> sha256_file(const fs::path& path) const override {
        std::ifstream in(path, std::ios::binary);
        if (!in) return std::nullopt;
        unsigned long long hash = 1469598103934665603ULL;
        char value{};
        while (in.get(value)) {
            hash ^= static_cast<unsigned char>(value);
            hash *= 1099511628211ULL;
        }
        std::ostringstream out;
        out << std::hex << std::setfill('0') << std::setw(16) << hash;
        const auto block = out.str();
        return block + block + block + block; // Test double, not cryptographic SHA-256.
    }
};

static void write_file(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << value;
}

int main() {
    const auto temp = fs::temp_directory_path() / "automindai-backup-manager-tests";
    fs::remove_all(temp);
    const auto source = temp / "source";
    const auto backup = temp / "backups";
    fs::create_directories(source);
    write_file(source / "config" / "assistant.ini", "voice=ru\n");
    write_file(source / "knowledge" / "notes.db", "sample-data");

    TestDigest digest;
    BackupManager manager(source, backup, digest);
    const auto created = manager.create_snapshot({"config/assistant.ini", "knowledge/notes.db"});
    assert(created.success && !created.snapshot_id.empty());
    const auto verified = manager.verify_snapshot(created.snapshot_id);
    assert(verified.valid && verified.files.size() == 2U);

    write_file(source / "config" / "assistant.ini", "voice=en\n");
    fs::remove(source / "knowledge" / "notes.db");
    fs::remove(source / "knowledge");
    const auto restored = manager.restore_snapshot(created.snapshot_id);
    assert(restored.success);
    {
        std::ifstream in(source / "config" / "assistant.ini", std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        assert(text == "voice=ru\n");
    }
    {
        std::ifstream in(source / "knowledge" / "notes.db", std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        assert(text == "sample-data");
    }

    const auto manifest = backup / created.snapshot_id / "manifest.txt";
    std::string original_manifest;
    {
        std::ifstream in(manifest, std::ios::binary);
        original_manifest.assign(std::istreambuf_iterator<char>(in), {});
    }
    {
        std::ofstream out(manifest, std::ios::binary | std::ios::app);
        out << "truncated malformed manifest record";
    }
    assert(!manager.verify_snapshot(created.snapshot_id).valid);
    {
        std::ofstream out(manifest, std::ios::binary | std::ios::trunc);
        out << original_manifest;
    }

    write_file(backup / created.snapshot_id / "files" / "knowledge" / "notes.db", "tampered");
    assert(!manager.verify_snapshot(created.snapshot_id).valid);
    assert(!manager.restore_snapshot(created.snapshot_id).success);
    assert(!manager.create_snapshot({"../outside.txt"}).success);
    assert(!manager.create_snapshot({"..\\outside.txt"}).success);
    assert(!manager.create_snapshot({"config:alternate-stream"}).success);
    assert(!manager.create_snapshot({}).success);
    assert(!manager.create_snapshot({"config/assistant.ini", "config/assistant.ini"}).success);

    BackupManager nested(source, source / "nested-backups", digest);
    assert(!nested.create_snapshot({"config/assistant.ini"}).success);
    fs::remove_all(temp);
    return 0;
}
