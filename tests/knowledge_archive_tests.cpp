#include "ai/knowledge_archive.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "test_temp_directory.hpp"
using namespace automind::ai;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai_022_tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);
    LocalKnowledgeStore batch_store(root / "batch.bin");
    const auto batch_result = batch_store.upsert_many({
        {"batch-good", RecordKind::Knowledge, "Valid", "valid content", {}, "", ""},
        {"batch-bad", RecordKind::Knowledge, "", "invalid content", {}, "", ""}
    });
    assert(!batch_result.success);
    assert(batch_store.size() == 0); // failed batch must not partially commit

    LocalKnowledgeStore source(root / "source.bin");
    assert(source.upsert({"m1", RecordKind::Memory, "Preference", "prefers concise answers", {"style", "user"}, "chat", "2026-12-07T10:00:00Z"}).success);
    assert(source.upsert({"k1", RecordKind::Knowledge, "C++", "C++20", {"programming"}, "manual", "2026-12-07T10:01:00Z"}).success);

    KnowledgeArchive archive;
    const auto archive_path = root / "knowledge.amk";
    auto exported = archive.export_store(source, archive_path);
    assert(exported.success && exported.records_processed == 2);
    assert(!archive.export_store(source, archive_path).success); // no silent overwrite

    LocalKnowledgeStore restored(root / "restored.bin");
    auto imported = archive.import_store(archive_path, restored);
    assert(imported.success && imported.records_processed == 2);
    assert(restored.size() == 2);
    assert(restored.records()[0].tags.size() == 2);

    auto skipped = archive.import_store(archive_path, restored, ArchiveImportMode::InsertOnly);
    assert(skipped.success && skipped.records_processed == 0);

    LocalKnowledgeStore target(root / "target.bin");
    assert(target.upsert({"m1", RecordKind::Memory, "Existing", "keep me", {}, "", ""}).success);
    auto insert_only = archive.import_store(archive_path, target, ArchiveImportMode::InsertOnly);
    assert(insert_only.success && insert_only.records_processed == 1);
    assert(target.size() == 2);
    auto replace = archive.import_store(archive_path, target, ArchiveImportMode::Upsert);
    assert(replace.success && replace.records_processed == 2);

    const auto corrupt_path = root / "corrupt.amk";
    std::filesystem::copy_file(archive_path, corrupt_path);
    {
        std::fstream file(corrupt_path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(15);
        char byte = 0;
        file.read(&byte, 1);
        file.clear();
        file.seekp(15);
        byte ^= 0x55;
        file.write(&byte, 1);
    }
    LocalKnowledgeStore untouched(root / "untouched.bin");
    auto rejected = archive.import_store(corrupt_path, untouched);
    assert(!rejected.success && untouched.size() == 0);

    ArchiveLimits tiny;
    tiny.max_file_bytes = 8;
    KnowledgeArchive limited(tiny);
    assert(!limited.import_store(archive_path, untouched).success);

    std::filesystem::remove_all(root, ec);
    std::cout << "All knowledge archive tests passed\n";
}
