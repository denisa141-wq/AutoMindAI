#include "ai/learning_review_queue.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace automind::ai {
namespace {
constexpr std::array<char, 8> kMagic{'A','M','L','R','Q','0','0','1'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMaxEntries = 100000;
constexpr std::uint32_t kMaxString = 2U * 1024U * 1024U;
constexpr std::uintmax_t kMaxFile = 64U * 1024U * 1024U;

void put_u32(std::vector<unsigned char>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<unsigned char>((value >> (i * 8U)) & 0xffU));
}
void put_u64(std::vector<unsigned char>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<unsigned char>((value >> (i * 8U)) & 0xffU));
}
void put_string(std::vector<unsigned char>& out, const std::string& value) {
    put_u32(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}
std::uint64_t checksum(const std::vector<unsigned char>& data) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto byte : data) { hash ^= byte; hash *= 1099511628211ULL; }
    return hash;
}
class Reader final {
public:
    explicit Reader(const std::vector<unsigned char>& data) : data_(data) {}
    bool u32(std::uint32_t& value) {
        if (remaining() < 4) return false;
        value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value |= static_cast<std::uint32_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool u64(std::uint64_t& value) {
        if (remaining() < 8) return false;
        value = 0;
        for (unsigned i = 0; i < 8; ++i)
            value |= static_cast<std::uint64_t>(data_[pos_++]) << (i * 8U);
        return true;
    }
    bool string(std::string& value, std::uint32_t limit = kMaxString, bool allow_empty = false) {
        std::uint32_t size = 0;
        if (!u32(size) || (!allow_empty && size == 0) || size > limit || remaining() < size) return false;
        value.assign(reinterpret_cast<const char*>(data_.data() + pos_), size);
        pos_ += size;
        return true;
    }
    std::size_t remaining() const { return data_.size() - pos_; }
private:
    const std::vector<unsigned char>& data_;
    std::size_t pos_{0};
};

LearningQueueResult replace_file(const std::filesystem::path& target,
                                 const std::vector<unsigned char>& bytes) {
    std::error_code ec;
    const auto parent = target.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return {false, "Cannot create learning queue directory: " + ec.message()};
    }
    auto temp = target; temp += ".tmp";
    auto backup = target; backup += ".bak";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return {false, "Cannot create learning queue temporary file"};
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.flush();
        if (!out) { out.close(); std::filesystem::remove(temp, ec); return {false, "Cannot write learning queue temporary file"}; }
    }
    const bool had_target = std::filesystem::exists(target, ec);
    if (ec) { std::filesystem::remove(temp, ec); return {false, "Cannot inspect learning queue destination"}; }
    if (had_target) {
        std::filesystem::remove(backup, ec);
        ec.clear();
        std::filesystem::rename(target, backup, ec);
        if (ec) { std::filesystem::remove(temp, ec); return {false, "Cannot preserve previous learning queue file: " + ec.message()}; }
    }
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        const auto message = ec.message();
        if (had_target) {
            std::error_code restore_error;
            std::filesystem::rename(backup, target, restore_error);
        }
        std::filesystem::remove(temp, ec);
        return {false, "Cannot commit learning queue file: " + message};
    }
    if (had_target) std::filesystem::remove(backup, ec);
    return {true, {}};
}
} // namespace

LearningReviewQueue::LearningReviewQueue(std::filesystem::path file_path)
    : file_path_(std::move(file_path)) {}

bool LearningReviewQueue::valid_candidate(const LearningCandidate& item, std::string& error) {
    if (item.id.empty() || item.title.empty() || item.content.empty() || item.source_id.empty()) {
        error = "Candidate id, title, content and source id are required";
        return false;
    }
    if (item.id.size() > 4096 || item.title.size() > 4096 || item.source_id.size() > 4096 ||
        item.reviewer.size() > 4096 || item.content.size() > kMaxString) {
        error = "Candidate field exceeds configured size limit";
        return false;
    }
    if (item.created_at_utc < 0 || item.reviewed_at_utc < 0) {
        error = "Candidate timestamps must be non-negative";
        return false;
    }
    if (static_cast<std::uint32_t>(item.status) > 2) {
        error = "Invalid candidate review status";
        return false;
    }
    if (item.status == LearningReviewStatus::Pending) {
        if (!item.reviewer.empty() || item.reviewed_at_utc != 0) {
            error = "Pending candidate cannot contain review metadata";
            return false;
        }
    } else if (item.reviewer.empty() || item.reviewed_at_utc < item.created_at_utc) {
        error = "Reviewed candidate requires reviewer and a valid review timestamp";
        return false;
    }
    return true;
}

LearningQueueResult LearningReviewQueue::load() {
    std::lock_guard lock(mutex_);
    if (file_path_.empty()) return {false, "Learning queue path must not be empty"};
    std::error_code ec;
    auto read_path = file_path_;
    if (!std::filesystem::exists(read_path, ec)) {
        if (ec) return {false, "Cannot inspect learning queue: " + ec.message()};
        auto backup = file_path_; backup += ".bak";
        if (std::filesystem::exists(backup, ec) && !ec) read_path = backup;
        else { candidates_.clear(); return {true, {}}; }
    }
    const auto size = std::filesystem::file_size(read_path, ec);
    if (ec || size < kMagic.size() + 16 || size > kMaxFile)
        return {false, "Invalid learning queue file size"};
    std::ifstream in(read_path, std::ios::binary);
    if (!in) return {false, "Cannot open learning queue file"};
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()))
        return {false, "Invalid learning queue header"};
    std::vector<unsigned char> payload(bytes.begin() + static_cast<std::ptrdiff_t>(kMagic.size()), bytes.end() - 8);
    std::vector<unsigned char> hash_bytes(bytes.end() - 8, bytes.end());
    Reader hash_reader(hash_bytes); std::uint64_t stored_hash = 0;
    if (!hash_reader.u64(stored_hash) || stored_hash != checksum(payload))
        return {false, "Learning queue checksum mismatch"};
    Reader reader(payload);
    std::uint32_t version = 0, count = 0;
    if (!reader.u32(version) || version != kVersion || !reader.u32(count) || count > kMaxEntries)
        return {false, "Unsupported learning queue format or entry count"};
    std::vector<LearningCandidate> loaded;
    loaded.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        LearningCandidate item;
        std::uint64_t created = 0, reviewed = 0;
        std::uint32_t status = 0;
        if (!reader.string(item.id, 4096) || !reader.string(item.title, 4096) ||
            !reader.string(item.content, kMaxString) || !reader.string(item.source_id, 4096) ||
            !reader.string(item.reviewer, 4096, true) || !reader.u64(created) ||
            !reader.u64(reviewed) || !reader.u32(status) || status > 2)
            return {false, "Malformed learning queue entry"};
        if (created > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
            reviewed > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            return {false, "Learning queue timestamp out of range"};
        item.created_at_utc = static_cast<std::int64_t>(created);
        item.reviewed_at_utc = static_cast<std::int64_t>(reviewed);
        item.status = static_cast<LearningReviewStatus>(status);
        std::string error;
        if (!valid_candidate(item, error)) return {false, error};
        if (std::any_of(loaded.begin(), loaded.end(), [&](const auto& existing) { return existing.id == item.id; }))
            return {false, "Duplicate learning candidate id"};
        loaded.push_back(std::move(item));
    }
    if (reader.remaining() != 0) return {false, "Unexpected trailing learning queue data"};
    candidates_ = std::move(loaded);
    return {true, {}};
}

LearningQueueResult LearningReviewQueue::persist_locked() const {
    if (file_path_.empty()) return {false, "Learning queue path must not be empty"};
    if (candidates_.size() > kMaxEntries) return {false, "Learning queue entry limit exceeded"};
    std::vector<unsigned char> payload;
    put_u32(payload, kVersion);
    put_u32(payload, static_cast<std::uint32_t>(candidates_.size()));
    for (const auto& item : candidates_) {
        put_string(payload, item.id); put_string(payload, item.title);
        put_string(payload, item.content); put_string(payload, item.source_id);
        put_string(payload, item.reviewer);
        put_u64(payload, static_cast<std::uint64_t>(item.created_at_utc));
        put_u64(payload, static_cast<std::uint64_t>(item.reviewed_at_utc));
        put_u32(payload, static_cast<std::uint32_t>(item.status));
    }
    std::vector<unsigned char> bytes(kMagic.begin(), kMagic.end());
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    put_u64(bytes, checksum(payload));
    if (bytes.size() > kMaxFile) return {false, "Learning queue file exceeds 64 MiB"};
    return replace_file(file_path_, bytes);
}

LearningQueueResult LearningReviewQueue::stage(LearningCandidate candidate) {
    std::lock_guard lock(mutex_);
    if (candidate.status != LearningReviewStatus::Pending || !candidate.reviewer.empty() ||
        candidate.reviewed_at_utc != 0)
        return {false, "New learning candidates must start in pending state"};
    std::string error;
    if (!valid_candidate(candidate, error)) return {false, error};
    if (std::any_of(candidates_.begin(), candidates_.end(), [&](const auto& item) { return item.id == candidate.id; }))
        return {false, "Learning candidate already exists"};
    if (candidates_.size() >= kMaxEntries) return {false, "Learning queue entry limit exceeded"};
    candidates_.push_back(std::move(candidate));
    auto saved = persist_locked();
    if (!saved.success) candidates_.pop_back();
    return saved;
}

LearningQueueResult LearningReviewQueue::decide_locked(const std::string& candidate_id,
                                                        const std::string& reviewer,
                                                        std::int64_t reviewed_at_utc,
                                                        bool confirmed,
                                                        LearningReviewStatus status) {
    if (!confirmed) return {false, "Explicit user confirmation is required"};
    if (candidate_id.empty() || reviewer.empty() || reviewer.size() > 4096 || reviewed_at_utc < 0)
        return {false, "Candidate id, reviewer and valid review timestamp are required"};
    const auto it = std::find_if(candidates_.begin(), candidates_.end(),
                                 [&](const auto& item) { return item.id == candidate_id; });
    if (it == candidates_.end()) return {false, "Learning candidate not found"};
    if (it->status != LearningReviewStatus::Pending)
        return {false, "Learning candidate has already been reviewed"};
    if (reviewed_at_utc < it->created_at_utc)
        return {false, "Review timestamp cannot precede candidate creation"};
    const auto old = *it;
    it->status = status;
    it->reviewer = reviewer;
    it->reviewed_at_utc = reviewed_at_utc;
    auto saved = persist_locked();
    if (!saved.success) *it = old;
    return saved;
}

LearningQueueResult LearningReviewQueue::approve(const std::string& id, const std::string& reviewer,
                                                  std::int64_t at, bool confirmed) {
    std::lock_guard lock(mutex_);
    return decide_locked(id, reviewer, at, confirmed, LearningReviewStatus::Approved);
}
LearningQueueResult LearningReviewQueue::reject(const std::string& id, const std::string& reviewer,
                                                 std::int64_t at, bool confirmed) {
    std::lock_guard lock(mutex_);
    return decide_locked(id, reviewer, at, confirmed, LearningReviewStatus::Rejected);
}
std::vector<LearningCandidate> LearningReviewQueue::candidates() const {
    std::lock_guard lock(mutex_); return candidates_;
}
std::vector<LearningCandidate> LearningReviewQueue::approved() const {
    std::lock_guard lock(mutex_);
    std::vector<LearningCandidate> result;
    for (const auto& item : candidates_) if (item.status == LearningReviewStatus::Approved) result.push_back(item);
    return result;
}
std::vector<LearningCandidate> LearningReviewQueue::pending() const {
    std::lock_guard lock(mutex_);
    std::vector<LearningCandidate> result;
    for (const auto& item : candidates_) if (item.status == LearningReviewStatus::Pending) result.push_back(item);
    return result;
}

} // namespace automind::ai
