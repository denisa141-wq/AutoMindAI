#include "ai/local_knowledge_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <unordered_set>

namespace automind::ai {
namespace {
constexpr char kMagic[] = "AUTOMINDAI_KNOWLEDGE_V1";
constexpr std::size_t kMaxRecords = 100000;
constexpr std::size_t kMaxFieldBytes = 4U * 1024U * 1024U;
constexpr std::size_t kMaxFileBytes = 256U * 1024U * 1024U;
constexpr std::size_t kMaxTags = 128;

void write_u64(std::ostream& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) {
        out.put(static_cast<char>((value >> (i * 8U)) & 0xffU));
    }
}

bool read_u64(std::istream& in, std::uint64_t& value) {
    value = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const int byte = in.get();
        if (byte == std::char_traits<char>::eof()) return false;
        value |= static_cast<std::uint64_t>(static_cast<unsigned char>(byte))
                 << (i * 8U);
    }
    return true;
}

bool write_string(std::ostream& out, const std::string& value) {
    if (value.size() > kMaxFieldBytes) return false;
    write_u64(out, static_cast<std::uint64_t>(value.size()));
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(out);
}

bool read_string(std::istream& in, std::string& value) {
    std::uint64_t length = 0;
    if (!read_u64(in, length) || length > kMaxFieldBytes) return false;
    value.resize(static_cast<std::size_t>(length));
    if (length != 0) {
        in.read(value.data(), static_cast<std::streamsize>(length));
        if (!in) return false;
    }
    return true;
}


bool contains_token(const std::vector<std::string>& haystack,
                    const std::string& needle) {
    return std::find(haystack.begin(), haystack.end(), needle) != haystack.end();
}
} // namespace

LocalKnowledgeStore::LocalKnowledgeStore(std::filesystem::path file_path)
    : file_path_(std::move(file_path)) {}

StoreResult LocalKnowledgeStore::load() {
    std::lock_guard lock(mutex_);
    if (file_path_.empty()) return {false, "Knowledge-store path must not be empty"};
    std::error_code ec;
    if (!std::filesystem::exists(file_path_, ec)) {
        if (ec) return {false, "Cannot inspect knowledge-store path: " + ec.message()};
        records_.clear();
        search_index_.clear();
        return {true, {}};
    }
    const auto file_size = std::filesystem::file_size(file_path_, ec);
    if (ec) return {false, "Cannot read knowledge-store size: " + ec.message()};
    if (file_size > kMaxFileBytes) return {false, "Knowledge-store file exceeds 256 MiB"};

    std::ifstream in(file_path_, std::ios::binary);
    if (!in) return {false, "Cannot open knowledge-store file"};

    std::string magic(sizeof(kMagic) - 1, '\0');
    in.read(magic.data(), static_cast<std::streamsize>(magic.size()));
    if (!in || magic != kMagic) return {false, "Invalid knowledge-store header"};

    std::uint64_t count = 0;
    if (!read_u64(in, count) || count > kMaxRecords) {
        return {false, "Invalid knowledge-store record count"};
    }

    std::vector<KnowledgeRecord> loaded;
    loaded.reserve(static_cast<std::size_t>(count));
    std::unordered_set<std::string> loaded_ids;
    loaded_ids.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t i = 0; i < count; ++i) {
        KnowledgeRecord record;
        const int kind = in.get();
        if (kind != 0 && kind != 1) return {false, "Invalid record kind"};
        record.kind = kind == 0 ? RecordKind::Memory : RecordKind::Knowledge;

        std::uint64_t tag_count = 0;
        if (!read_string(in, record.id) ||
            !read_string(in, record.title) ||
            !read_string(in, record.content) ||
            !read_string(in, record.source) ||
            !read_string(in, record.created_utc) ||
            !read_u64(in, tag_count) || tag_count > kMaxTags) {
            return {false, "Corrupt knowledge-store record"};
        }

        record.tags.reserve(static_cast<std::size_t>(tag_count));
        for (std::uint64_t t = 0; t < tag_count; ++t) {
            std::string tag;
            if (!read_string(in, tag)) return {false, "Corrupt knowledge-store tag"};
            record.tags.push_back(std::move(tag));
        }

        std::string validation_error;
        if (!valid_record(record, validation_error)) {
            return {false, "Invalid stored record: " + validation_error};
        }
        if (!loaded_ids.insert(record.id).second) {
            return {false, "Duplicate record identifier in knowledge store"};
        }
        loaded.push_back(std::move(record));
    }

    if (in.peek() != std::char_traits<char>::eof()) {
        return {false, "Unexpected trailing data in knowledge store"};
    }
    records_ = std::move(loaded);
    rebuild_search_index_locked();
    return {true, {}};
}

StoreResult LocalKnowledgeStore::save() const {
    std::lock_guard lock(mutex_);
    return save_locked();
}

StoreResult LocalKnowledgeStore::save_locked() const {
    if (file_path_.empty()) return {false, "Knowledge-store path must not be empty"};
    std::uint64_t estimated_size = static_cast<std::uint64_t>(sizeof(kMagic) - 1) + 8U;
    for (const auto& record : records_) {
        estimated_size += 1U + 8U * 6U;
        estimated_size += static_cast<std::uint64_t>(record.id.size());
        estimated_size += static_cast<std::uint64_t>(record.title.size());
        estimated_size += static_cast<std::uint64_t>(record.content.size());
        estimated_size += static_cast<std::uint64_t>(record.source.size());
        estimated_size += static_cast<std::uint64_t>(record.created_utc.size());
        for (const auto& tag : record.tags) {
            estimated_size += 8U + static_cast<std::uint64_t>(tag.size());
        }
        if (estimated_size > kMaxFileBytes) {
            return {false, "Knowledge-store file would exceed 256 MiB"};
        }
    }
    std::error_code ec;
    const auto parent = file_path_.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return {false, "Cannot create knowledge-store directory: " + ec.message()};
    }

    auto temporary = file_path_;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) return {false, "Cannot create temporary knowledge-store file"};
        out.write(kMagic, static_cast<std::streamsize>(sizeof(kMagic) - 1));
        write_u64(out, static_cast<std::uint64_t>(records_.size()));

        for (const auto& record : records_) {
            out.put(record.kind == RecordKind::Memory ? '\0' : '\1');
            if (!write_string(out, record.id) ||
                !write_string(out, record.title) ||
                !write_string(out, record.content) ||
                !write_string(out, record.source) ||
                !write_string(out, record.created_utc)) {
                out.close();
                std::filesystem::remove(temporary, ec);
                return {false, "Record field exceeds the storage limit"};
            }
            write_u64(out, static_cast<std::uint64_t>(record.tags.size()));
            for (const auto& tag : record.tags) {
                if (!write_string(out, tag)) {
                    out.close();
                    std::filesystem::remove(temporary, ec);
                    return {false, "Tag exceeds the storage limit"};
                }
            }
        }
        out.flush();
        if (!out) {
            out.close();
            std::filesystem::remove(temporary, ec);
            return {false, "Failed to write temporary knowledge-store file"};
        }
    }

    std::filesystem::rename(temporary, file_path_, ec);
    if (!ec) return {true, {}};

    ec.clear();
    auto backup = file_path_;
    backup += ".bak";
    const bool had_original = std::filesystem::exists(file_path_, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        return {false, "Cannot inspect original knowledge-store file: " + ec.message()};
    }
    if (had_original) {
        std::filesystem::remove(backup, ec);
        ec.clear();
        std::filesystem::rename(file_path_, backup, ec);
        if (ec) {
            std::filesystem::remove(temporary, ec);
            return {false, "Cannot preserve original knowledge-store file: " + ec.message()};
        }
    }
    std::filesystem::rename(temporary, file_path_, ec);
    if (ec) {
        if (had_original) {
            std::error_code restore_error;
            std::filesystem::rename(backup, file_path_, restore_error);
        }
        std::filesystem::remove(temporary, ec);
        return {false, "Cannot replace knowledge-store file: " + ec.message()};
    }
    if (had_original) std::filesystem::remove(backup, ec);
    return {true, {}};
}

StoreResult LocalKnowledgeStore::upsert(KnowledgeRecord record) {
    std::lock_guard lock(mutex_);
    std::string error;
    if (!valid_record(record, error)) return {false, std::move(error)};

    auto found = std::find_if(records_.begin(), records_.end(),
        [&record](const KnowledgeRecord& item) { return item.id == record.id; });
    const bool inserted = found == records_.end();
    const auto index = inserted
        ? records_.size()
        : static_cast<std::size_t>(std::distance(records_.begin(), found));
    if (inserted) records_.push_back(std::move(record));
    else *found = std::move(record);

    const auto result = save_locked();
    if (!result.success) {
        if (inserted) records_.pop_back();
        else records_[index] = std::move(*found);
        rebuild_search_index_locked();
        return result;
    }
    rebuild_search_index_locked();
    return {true, {}};
}

StoreResult LocalKnowledgeStore::upsert_many(std::vector<KnowledgeRecord> records) {
    std::lock_guard lock(mutex_);
    auto replacement = records_;
    for (auto& record : records) {
        std::string error;
        if (!valid_record(record, error)) return {false, std::move(error)};
        auto found = std::find_if(replacement.begin(), replacement.end(),
            [&record](const KnowledgeRecord& item) { return item.id == record.id; });
        if (found == replacement.end()) replacement.push_back(std::move(record));
        else *found = std::move(record);
    }
    auto previous = std::move(records_);
    records_ = std::move(replacement);
    const auto result = save_locked();
    if (!result.success) records_ = std::move(previous);
    rebuild_search_index_locked();
    return result;
}

StoreResult LocalKnowledgeStore::erase(const std::string& id) {
    std::lock_guard lock(mutex_);
    const auto found = std::find_if(records_.begin(), records_.end(),
        [&id](const KnowledgeRecord& item) { return item.id == id; });
    if (found == records_.end()) return {false, "Knowledge record not found"};
    const auto index = static_cast<std::size_t>(std::distance(records_.begin(), found));
    auto removed = *found;
    records_.erase(found);
    const auto result = save_locked();
    if (!result.success) {
        records_.insert(records_.begin() + static_cast<std::ptrdiff_t>(index),
                        std::move(removed));
        rebuild_search_index_locked();
        return result;
    }
    rebuild_search_index_locked();
    return {true, {}};
}

std::vector<SearchHit> LocalKnowledgeStore::search(const std::string& query,
                                                    std::size_t limit) const {
    if (limit == 0) return {};
    const auto terms = tokenize(query);
    if (terms.empty()) return {};

    std::lock_guard lock(mutex_);
    std::vector<SearchHit> hits;
    for (std::size_t i = 0; i < records_.size(); ++i) {
        double score = 0.0;
        for (const auto& term : terms) {
            if (contains_token(search_index_[i].title_terms, term)) score += 3.0;
            if (contains_token(search_index_[i].tag_terms, term)) score += 2.0;
            if (contains_token(search_index_[i].body_terms, term)) score += 1.0;
        }
        if (score > 0.0) hits.push_back({records_[i], score});
    }
    std::sort(hits.begin(), hits.end(), [](const SearchHit& lhs, const SearchHit& rhs) {
        if (lhs.score != rhs.score) return lhs.score > rhs.score;
        return lhs.record.id < rhs.record.id;
    });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
}

std::vector<KnowledgeRecord> LocalKnowledgeStore::records() const {
    std::lock_guard lock(mutex_);
    return records_;
}

std::size_t LocalKnowledgeStore::size() const {
    std::lock_guard lock(mutex_);
    return records_.size();
}

const std::filesystem::path& LocalKnowledgeStore::path() const noexcept {
    return file_path_;
}

bool LocalKnowledgeStore::valid_record(const KnowledgeRecord& record, std::string& error) {
    if (record.id.empty() || record.id.size() > 256) {
        error = "Record id must contain 1..256 bytes";
        return false;
    }
    if (record.title.empty() || record.title.size() > kMaxFieldBytes ||
        record.content.size() > kMaxFieldBytes ||
        record.source.size() > kMaxFieldBytes ||
        record.created_utc.size() > 128) {
        error = "Record field is empty or exceeds its size limit";
        return false;
    }
    if (record.tags.size() > kMaxTags) {
        error = "Record contains too many tags";
        return false;
    }
    for (const auto& tag : record.tags) {
        if (tag.empty() || tag.size() > 256) {
            error = "Each tag must contain 1..256 bytes";
            return false;
        }
    }
    return true;
}

void LocalKnowledgeStore::rebuild_search_index_locked() {
    std::vector<SearchDocument> rebuilt;
    rebuilt.reserve(records_.size());
    for (const auto& record : records_) {
        SearchDocument document;
        document.title_terms = tokenize(record.title);
        document.body_terms = tokenize(record.content);
        for (const auto& tag : record.tags) {
            auto words = tokenize(tag);
            document.tag_terms.insert(document.tag_terms.end(),
                                      words.begin(), words.end());
        }
        rebuilt.push_back(std::move(document));
    }
    search_index_ = std::move(rebuilt);
}

std::vector<std::string> LocalKnowledgeStore::tokenize(const std::string& text) {
    std::vector<std::string> result;
    std::string token;
    for (unsigned char ch : text) {
        if (ch < 0x80U && std::isalnum(ch)) {
            token.push_back(static_cast<char>(std::tolower(ch)));
        } else if (ch >= 0x80U) {
            // Preserve UTF-8 bytes as part of a token; search remains case-sensitive
            // for non-ASCII text in this dependency-free first version.
            token.push_back(static_cast<char>(ch));
        } else if (!token.empty()) {
            result.push_back(std::move(token));
            token.clear();
        }
    }
    if (!token.empty()) result.push_back(std::move(token));
    return result;
}

StoreResult migrate_store_file(const std::filesystem::path& legacy_path,
                               const std::filesystem::path& target_path) {
    if (legacy_path.empty() || target_path.empty())
        return {false, "Migration paths must not be empty"};
    if (legacy_path == target_path) return {true, {}};

    std::error_code ec;
    const bool target_exists = std::filesystem::exists(target_path, ec);
    if (ec) return {false, "Cannot inspect migration target: " + ec.message()};
    if (target_exists) {
        LocalKnowledgeStore existing(target_path);
        const auto loaded = existing.load();
        return loaded.success ? StoreResult{true, {}}
                              : StoreResult{false, "Existing target is invalid: " + loaded.error};
    }

    const bool legacy_exists = std::filesystem::exists(legacy_path, ec);
    if (ec) return {false, "Cannot inspect legacy store: " + ec.message()};
    if (!legacy_exists) return {true, {}};

    const auto parent = target_path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return {false, "Cannot create migration directory: " + ec.message()};
    }
    if (!std::filesystem::copy_file(legacy_path, target_path,
                                    std::filesystem::copy_options::none, ec)) {
        return {false, "Cannot copy legacy store: " + ec.message()};
    }

    LocalKnowledgeStore migrated(target_path);
    const auto validation = migrated.load();
    if (!validation.success) {
        std::error_code cleanup_error;
        std::filesystem::remove(target_path, cleanup_error);
        return {false, "Legacy store validation failed; source preserved: " + validation.error};
    }
    return {true, {}};
}

} // namespace automind::ai
