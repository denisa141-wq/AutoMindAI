#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <stop_token>
#include <vector>

namespace automind::ai {

struct VectorEntry {
    std::string record_id;
    std::string provider_id;
    std::vector<float> embedding;
};

struct VectorSearchHit {
    std::string record_id;
    double similarity{0.0};
};

struct VectorIndexResult {
    bool success{false};
    std::string error;
};

class PersistentVectorIndex final {
public:
    explicit PersistentVectorIndex(std::filesystem::path file_path);
    VectorIndexResult load();
    VectorIndexResult save() const;
    VectorIndexResult upsert(VectorEntry entry);
    // Replaces the rebuildable cache after validating all entries; restores in-memory state on save failure.
    VectorIndexResult replace_all(std::vector<VectorEntry> entries,
                                  std::stop_token cancellation = {});
    VectorIndexResult erase(const std::string& record_id);
    std::vector<VectorSearchHit> search(const std::string& provider_id,
                                        const std::vector<float>& query,
                                        std::size_t limit = 10,
                                        double minimum_similarity = -1.0) const;
    std::size_t size() const;
    // Returns a stable snapshot of indexed source record identifiers.
    std::vector<std::string> record_ids() const;
    // Returns sorted unique embedding provider identifiers represented in the cache.
    std::vector<std::string> provider_ids() const;
    std::size_t dimensions() const;
    const std::filesystem::path& path() const noexcept;

private:
    VectorIndexResult save_locked(std::stop_token cancellation = {}) const;
    static bool valid_entry(const VectorEntry& entry, std::string& error);
    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<VectorEntry> entries_;
    std::size_t dimensions_{0};
};

} // namespace automind::ai
