#include "sync/durable_sync_queue.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
using namespace automind::sync;
namespace {
constexpr const char* payload = R"({"category":"diagnostic_case"})";
class Verifier final : public SyncEventSecurityVerifier {
public:
    bool verify_payload_digest(const SyncEvent& event) const override {
        return event.payload_json == payload && event.content_hash == std::string(64, 'a');
    }
    bool is_valid_json(const std::string& value) const override { return value == payload; }
    bool verify_sender_signature(const SyncEvent& event) const override {
        return event.sender_key_id == "pc-key" && event.sender_signature == "signature";
    }
    bool authorize_consent(const SyncEvent& event) const override {
        return event.consent_ref == "knowledge-share";
    }
};
SyncEvent event(std::uint64_t sequence, const std::string& id) {
    SyncEvent result;
    result.event_id = id;
    result.device_id = "local-pc";
    result.device_sequence = sequence;
    result.event_type = "knowledge.upsert";
    result.created_at_utc = "2026-12-24T12:00:00Z";
    result.content_hash = std::string(64, 'a');
    result.scope = "all_paired_devices";
    result.consent_ref = "knowledge-share";
    result.sender_key_id = "pc-key";
    result.sender_signature = "signature";
    result.payload_json = payload;
    return result;
}
}

int main() {
    const auto root = std::filesystem::temp_directory_path() / "automindai_sync_queue_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto path = root / "outbox.bin";
    const auto verifier = std::make_shared<Verifier>();

    {
        DurableSyncQueue queue(path, "local-pc", verifier);
        assert(queue.load().success);
        assert(queue.enqueue(event(1, "00000000-0000-4000-8000-000000000001")).success);
        assert(queue.enqueue(event(2, "00000000-0000-4000-8000-000000000002")).success);
        assert(queue.pending_count() == 2 && queue.last_sequence() == 2);
        assert(!queue.enqueue(event(4, "00000000-0000-4000-8000-000000000004")).success);
    }
    {
        DurableSyncQueue queue(path, "local-pc", verifier);
        assert(queue.load().success);
        assert(queue.pending_count() == 2);
        assert(queue.pending(1).front().device_sequence == 1);
        assert(queue.acknowledge({"00000000-0000-4000-8000-000000000001"}).success);
        assert(queue.pending_count() == 1 && queue.last_sequence() == 2);
    }
    {
        DurableSyncQueue queue(path, "local-pc", verifier);
        assert(queue.load().success);
        assert(queue.pending_count() == 1 && queue.last_sequence() == 2);
        assert(queue.enqueue(event(3, "00000000-0000-4000-8000-000000000003")).success);
        assert(!queue.acknowledge({"unknown"}).success);
    }
    {
        DurableSyncQueue queue(path, "other-device", verifier);
        assert(!queue.load().success);
    }
    std::filesystem::remove_all(root, ec);

    // A pre-created predictable .tmp symlink must never redirect queue writes.
    const auto symlink_root = std::filesystem::temp_directory_path() /
                              "automindai_sync_queue_symlink_test";
    std::filesystem::remove_all(symlink_root, ec);
    std::filesystem::create_directories(symlink_root, ec);
    assert(!ec);
    const auto sentinel = symlink_root / "sentinel.txt";
    const auto symlink_queue_path = symlink_root / "outbox.bin";
    const auto predictable_temp = std::filesystem::path(symlink_queue_path.string() + ".tmp");
    {
        std::ofstream output(sentinel, std::ios::binary);
        output << "do-not-overwrite";
        assert(output.good());
    }
    bool symlink_created = false;
    try {
        std::filesystem::create_symlink(sentinel, predictable_temp);
        symlink_created = true;
    } catch (const std::filesystem::filesystem_error&) {
        // Some Windows runners do not grant the privilege required for symlinks.
    }
    if (symlink_created) {
        DurableSyncQueue queue(symlink_queue_path, "local-pc", verifier);
        assert(queue.load().success);
        assert(queue.enqueue(event(1, "00000000-0000-4000-8000-000000000011")).success);
        std::ifstream input(sentinel, std::ios::binary);
        const std::string contents((std::istreambuf_iterator<char>(input)), {});
        assert(contents == "do-not-overwrite");
        assert(std::filesystem::is_symlink(predictable_temp));
        DurableSyncQueue symlink_reader(predictable_temp, "local-pc", verifier);
        assert(!symlink_reader.load().success);
    }
    // A symlink in an ancestor directory must not redirect a queue write.
    // Checking only symlink_status(parent/subdirectory) follows the ancestor
    // and incorrectly reports the final directory as a regular directory.
    const auto ancestor_root = std::filesystem::temp_directory_path() /
                               "automindai_sync_queue_ancestor_symlink_test";
    std::filesystem::remove_all(ancestor_root, ec);
    std::filesystem::create_directories(ancestor_root / "real" / "existing", ec);
    assert(!ec);
    const auto alias = ancestor_root / "alias";
    bool directory_symlink_created = false;
    try {
        std::filesystem::create_directory_symlink(ancestor_root / "real", alias);
        directory_symlink_created = true;
    } catch (const std::filesystem::filesystem_error&) {
        // Some Windows runners do not grant directory-symlink privilege.
    }
    if (directory_symlink_created) {
        const auto existing_parent_queue_path = alias / "existing" / "outbox.bin";
        DurableSyncQueue existing_parent_queue(existing_parent_queue_path, "local-pc", verifier);
        assert(!existing_parent_queue.load().success);
        assert(!existing_parent_queue.enqueue(
            event(1, "00000000-0000-4000-8000-000000000021")).success);
        assert(!std::filesystem::exists(ancestor_root / "real" / "existing" / "outbox.bin"));

        // The missing tail must not hide a symlink earlier in the path.
        const auto missing_parent_queue_path = alias / "not-created" / "nested" / "outbox.bin";
        DurableSyncQueue missing_parent_queue(missing_parent_queue_path, "local-pc", verifier);
        assert(!missing_parent_queue.load().success);
        assert(!missing_parent_queue.enqueue(
            event(1, "00000000-0000-4000-8000-000000000022")).success);
        assert(!std::filesystem::exists(ancestor_root / "real" / "not-created"));
    }
    std::filesystem::remove_all(ancestor_root, ec);
    std::filesystem::remove_all(symlink_root, ec);
}
