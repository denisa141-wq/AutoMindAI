#pragma once

#include "ai/local_knowledge_store.hpp"

#include <filesystem>
#include <string>

namespace automind::ai {

enum class ArchiveImportMode { InsertOnly, Upsert };

struct ArchiveResult {
    bool success{false};
    std::string error;
    std::size_t records_processed{0};
};

struct ArchiveLimits {
    std::size_t max_file_bytes{100U * 1024U * 1024U};
    std::size_t max_records{100000};
    std::size_t max_string_bytes{16U * 1024U * 1024U};
    std::size_t max_tags_per_record{4096};
};

class KnowledgeArchive final {
public:
    explicit KnowledgeArchive(ArchiveLimits limits = {});

    ArchiveResult export_store(const LocalKnowledgeStore& store,
                               const std::filesystem::path& destination) const;
    ArchiveResult import_store(const std::filesystem::path& source,
                               LocalKnowledgeStore& store,
                               ArchiveImportMode mode = ArchiveImportMode::InsertOnly) const;

private:
    ArchiveLimits limits_;
};

} // namespace automind::ai
