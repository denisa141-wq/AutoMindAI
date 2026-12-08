#pragma once

#include <cstddef>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

namespace automind::ai {

enum class RecordKind { Memory, Knowledge };

struct KnowledgeRecord {
    std::string id;
    RecordKind kind{RecordKind::Knowledge};
    std::string title;
    std::string content;
    std::vector<std::string> tags;
    std::string source;
    std::string created_utc;
};

struct SearchHit {
    KnowledgeRecord record;
    double score{0.0};
};

struct StoreResult {
    bool success{false};
    std::string error;
};

class LocalKnowledgeStore final {
public:
    explicit LocalKnowledgeStore(std::filesystem::path file_path);

    StoreResult load();
    StoreResult save() const;
    StoreResult upsert(KnowledgeRecord record);
    StoreResult upsert_many(std::vector<KnowledgeRecord> records);
    StoreResult erase(const std::string& id);
    std::vector<SearchHit> search(const std::string& query,
                                  std::size_t limit = 10) const;
    std::vector<KnowledgeRecord> records() const;
    std::size_t size() const;
    const std::filesystem::path& path() const noexcept;

private:
    static bool valid_record(const KnowledgeRecord& record, std::string& error);
    static std::vector<std::string> tokenize(const std::string& text);
    struct SearchDocument {
        std::unordered_set<std::string> title_terms;
        std::unordered_map<std::string, std::size_t> body_term_counts;
        std::unordered_set<std::string> tag_terms;
    };
    void rebuild_search_index_locked();
    StoreResult save_locked() const;

    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<KnowledgeRecord> records_;
    std::vector<SearchDocument> search_index_;
};

// Migrate by copying and validating; the legacy source is never removed.
StoreResult migrate_store_file(const std::filesystem::path& legacy_path,
                               const std::filesystem::path& target_path);

} // namespace automind::ai
