#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace automind::ai {

struct KnowledgeSource {
    std::string id;
    std::string title;
    std::string source_type;
    std::string uri;
    std::string publisher;
    std::string captured_utc;
    std::string checksum;
    std::string notes;
};

struct SourceLink {
    std::string record_id;
    std::string source_id;
    std::string excerpt;
};

struct ProvenanceResult {
    bool success{false};
    std::string error;
};

class SourceProvenance final {
public:
    explicit SourceProvenance(std::filesystem::path file_path);
    ProvenanceResult load();
    ProvenanceResult save() const;
    ProvenanceResult add_source(KnowledgeSource source);
    ProvenanceResult attach(std::string record_id, std::string source_id,
                            std::string excerpt = {});
    ProvenanceResult detach(const std::string& record_id,
                            const std::string& source_id);
    ProvenanceResult erase_source(const std::string& source_id);
    std::vector<KnowledgeSource> sources_for_record(const std::string& record_id) const;
    std::vector<std::string> records_for_source(const std::string& source_id) const;
    std::vector<KnowledgeSource> sources() const;
    std::size_t link_count() const;
    const std::filesystem::path& path() const noexcept;

private:
    ProvenanceResult save_locked() const;
    static bool valid_source(const KnowledgeSource& source, std::string& error);
    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<KnowledgeSource> sources_;
    std::vector<SourceLink> links_;
};

} // namespace automind::ai
