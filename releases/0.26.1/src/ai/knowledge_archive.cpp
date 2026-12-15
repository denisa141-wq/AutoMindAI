#include "ai/knowledge_archive.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <set>
#include <system_error>
#include <vector>

namespace automind::ai {
namespace {
constexpr std::array<char, 8> kMagic{'A','M','K','A','R','C','H','1'};
constexpr std::uint32_t kFormatVersion = 1;

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffU));
}
void put_u64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffU));
}
void put_string(std::vector<std::uint8_t>& out, const std::string& value) {
    put_u32(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}
std::uint64_t checksum(const std::vector<std::uint8_t>& bytes) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto byte : bytes) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

class Reader final {
public:
    explicit Reader(const std::vector<std::uint8_t>& data) : data_(data) {}
    bool u32(std::uint32_t& value) {
        if (remaining() < 4) return false;
        value = 0;
        for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool u64(std::uint64_t& value) {
        if (remaining() < 8) return false;
        value = 0;
        for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool string(std::string& value, std::size_t max_size) {
        std::uint32_t size = 0;
        if (!u32(size) || size > max_size || remaining() < size) return false;
        value.assign(reinterpret_cast<const char*>(data_.data() + pos_), size);
        pos_ += size;
        return true;
    }
    std::size_t remaining() const { return data_.size() - pos_; }
private:
    const std::vector<std::uint8_t>& data_;
    std::size_t pos_{0};
};

bool write_atomic(const std::filesystem::path& path, const std::vector<std::uint8_t>& data,
                  std::string& error) {
    if (std::filesystem::exists(path)) { error = "destination already exists; choose a new archive path"; return false; }
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) { error = "cannot open temporary archive"; return false; }
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) { error = "failed writing temporary archive"; out.close(); std::filesystem::remove(temp); return false; }
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) { error = "cannot atomically publish archive: " + ec.message(); std::filesystem::remove(temp); return false; }
    return true;
}
}

KnowledgeArchive::KnowledgeArchive(ArchiveLimits limits) : limits_(limits) {}

ArchiveResult KnowledgeArchive::export_store(const LocalKnowledgeStore& store,
                                              const std::filesystem::path& destination) const {
    const auto records = store.records();
    if (records.size() > limits_.max_records) return {false, "record limit exceeded", 0};
    std::vector<std::uint8_t> payload;
    put_u32(payload, kFormatVersion);
    put_u32(payload, static_cast<std::uint32_t>(records.size()));
    for (const auto& record : records) {
        if (record.id.size() > limits_.max_string_bytes || record.title.size() > limits_.max_string_bytes ||
            record.content.size() > limits_.max_string_bytes || record.source.size() > limits_.max_string_bytes ||
            record.created_utc.size() > limits_.max_string_bytes || record.tags.size() > limits_.max_tags_per_record)
            return {false, "record exceeds archive limits", 0};
        put_string(payload, record.id);
        put_u32(payload, record.kind == RecordKind::Memory ? 0U : 1U);
        put_string(payload, record.title);
        put_string(payload, record.content);
        put_string(payload, record.source);
        put_string(payload, record.created_utc);
        put_u32(payload, static_cast<std::uint32_t>(record.tags.size()));
        for (const auto& tag : record.tags) {
            if (tag.size() > limits_.max_string_bytes) return {false, "tag exceeds archive limits", 0};
            put_string(payload, tag);
        }
        if (payload.size() > limits_.max_file_bytes) return {false, "archive size limit exceeded", 0};
    }
    std::vector<std::uint8_t> file(kMagic.begin(), kMagic.end());
    file.insert(file.end(), payload.begin(), payload.end());
    put_u64(file, checksum(payload));
    if (file.size() > limits_.max_file_bytes) return {false, "archive size limit exceeded", 0};
    std::string error;
    if (!write_atomic(destination, file, error)) return {false, error, 0};
    return {true, {}, records.size()};
}

ArchiveResult KnowledgeArchive::import_store(const std::filesystem::path& source,
                                              LocalKnowledgeStore& store,
                                              ArchiveImportMode mode) const {
    std::error_code ec;
    const auto size = std::filesystem::file_size(source, ec);
    if (ec || size > limits_.max_file_bytes || size < kMagic.size() + 16)
        return {false, "invalid archive size or inaccessible file", 0};
    std::ifstream in(source, std::ios::binary);
    if (!in) return {false, "cannot open archive", 0};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()))
        return {false, "invalid archive header", 0};
    std::vector<std::uint8_t> payload(bytes.begin() + static_cast<std::ptrdiff_t>(kMagic.size()), bytes.end() - 8);
    const std::vector<std::uint8_t> checksum_bytes(bytes.end() - 8, bytes.end());
    Reader checksum_reader(checksum_bytes);
    std::uint64_t stored_checksum = 0;
    if (!checksum_reader.u64(stored_checksum) || stored_checksum != checksum(payload))
        return {false, "archive checksum mismatch", 0};

    Reader reader(payload);
    std::uint32_t version = 0, count = 0;
    if (!reader.u32(version) || version != kFormatVersion || !reader.u32(count) || count > limits_.max_records)
        return {false, "unsupported format or record count", 0};
    std::vector<KnowledgeRecord> records;
    records.reserve(count);
    std::set<std::string> ids;
    for (std::uint32_t i = 0; i < count; ++i) {
        KnowledgeRecord record;
        std::uint32_t kind = 0, tag_count = 0;
        if (!reader.string(record.id, limits_.max_string_bytes) || record.id.empty() ||
            !reader.u32(kind) || kind > 1 ||
            !reader.string(record.title, limits_.max_string_bytes) ||
            !reader.string(record.content, limits_.max_string_bytes) ||
            !reader.string(record.source, limits_.max_string_bytes) ||
            !reader.string(record.created_utc, limits_.max_string_bytes) ||
            !reader.u32(tag_count) || tag_count > limits_.max_tags_per_record || !ids.insert(record.id).second)
            return {false, "malformed or duplicate record in archive", 0};
        record.kind = kind == 0 ? RecordKind::Memory : RecordKind::Knowledge;
        for (std::uint32_t tag = 0; tag < tag_count; ++tag) {
            std::string value;
            if (!reader.string(value, limits_.max_string_bytes)) return {false, "malformed tag", 0};
            record.tags.push_back(std::move(value));
        }
        records.push_back(std::move(record));
    }
    if (reader.remaining() != 0) return {false, "unexpected trailing archive data", 0};

    const auto existing = store.records();
    std::set<std::string> existing_ids;
    for (const auto& record : existing) existing_ids.insert(record.id);
    std::vector<KnowledgeRecord> accepted;
    accepted.reserve(records.size());
    for (auto& record : records) {
        if (mode == ArchiveImportMode::InsertOnly && existing_ids.contains(record.id)) continue;
        accepted.push_back(std::move(record));
    }
    const auto processed = accepted.size();
    // One batch commit prevents a malformed/oversized later record from leaving
    // earlier records imported. The store restores its previous state if saving fails.
    const auto result = store.upsert_many(std::move(accepted));
    if (!result.success) return {false, "store rejected imported batch: " + result.error, 0};
    return {true, {}, processed};
}

} // namespace automind::ai
