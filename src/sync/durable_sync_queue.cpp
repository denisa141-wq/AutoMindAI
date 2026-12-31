#include "sync/durable_sync_queue.hpp"
#include "security/secure_file_io.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace automind::sync {
namespace fs = std::filesystem;
namespace {
constexpr char kMagic[] = "AUTOMINDAI_SYNC_QUEUE_V1";
constexpr std::uint64_t kMaxBytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t kMaxEvents = 100000ULL;
constexpr std::uint64_t kMaxString = kMaxPayloadBytes + 4096ULL;

bool w64(std::ostream& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        out.put(static_cast<char>((value >> (i * 8U)) & 255U));
    return static_cast<bool>(out);
}
bool r64(std::istream& in, std::uint64_t& value) {
    value = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const int byte = in.get();
        if (byte == std::char_traits<char>::eof()) return false;
        value |= std::uint64_t(static_cast<unsigned char>(byte)) << (i * 8U);
    }
    return true;
}
bool ws(std::ostream& out, const std::string& value) {
    if (value.size() > kMaxString || !w64(out, value.size())) return false;
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(out);
}
bool rs(std::istream& in, std::string& value) {
    std::uint64_t size = 0;
    if (!r64(in, size) || size > kMaxString) return false;
    value.assign(static_cast<std::size_t>(size), '\0');
    if (size != 0) {
        in.read(value.data(), static_cast<std::streamsize>(size));
        if (!in) return false;
    }
    return true;
}
bool we(std::ostream& out, const SyncEvent& event) {
    return w64(out, event.schema_version) && ws(out, event.event_id) &&
        ws(out, event.device_id) && w64(out, event.device_sequence) &&
        ws(out, event.event_type) && ws(out, event.created_at_utc) &&
        ws(out, event.content_hash) && ws(out, event.scope) &&
        ws(out, event.consent_ref) && ws(out, event.sender_key_id) &&
        ws(out, event.sender_signature) && ws(out, event.payload_json);
}
bool re(std::istream& in, SyncEvent& event) {
    std::uint64_t version = 0;
    if (!r64(in, version) || version > std::numeric_limits<std::uint32_t>::max())
        return false;
    event.schema_version = static_cast<std::uint32_t>(version);
    return rs(in, event.event_id) && rs(in, event.device_id) &&
        r64(in, event.device_sequence) && rs(in, event.event_type) &&
        rs(in, event.created_at_utc) && rs(in, event.content_hash) &&
        rs(in, event.scope) && rs(in, event.consent_ref) &&
        rs(in, event.sender_key_id) && rs(in, event.sender_signature) &&
        rs(in, event.payload_json);
}

bool safe_directory(const fs::path& directory, bool allow_missing = false) {
    if (directory.empty()) return false;
    std::error_code ec;
    const auto absolute = fs::absolute(directory, ec);
    if (ec || absolute.empty()) return false;

    // Inspect each lexical component instead of only the final directory.
    // symlink_status(parent/subdir) follows symlinks in earlier components,
    // so checking only the final path misses an ancestor symlink.
    for (const auto& component : absolute.relative_path()) {
        if (component == "..") return false;
    }

    fs::path current = absolute.root_path();
    if (current.empty()) return false;
    for (const auto& component : absolute.relative_path()) {
        if (component.empty() || component == ".") continue;
        current /= component;
        const auto status = fs::symlink_status(current, ec);
        const bool missing = status.type() == fs::file_type::not_found ||
                             ec == std::errc::no_such_file_or_directory;
        if (missing) {
            ec.clear();
            return allow_missing;
        }
        if (ec || fs::is_symlink(status) || !fs::is_directory(status))
            return false;
    }
    return true;
}
bool safe_existing_queue_file(const fs::path& path, bool& missing) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    missing = status.type() == fs::file_type::not_found ||
              ec == std::errc::no_such_file_or_directory;
    return missing || (!ec && !fs::is_symlink(status) && fs::is_regular_file(status));
}
} // namespace

DurableSyncQueue::DurableSyncQueue(fs::path path, std::string device,
    std::shared_ptr<const SyncEventSecurityVerifier> verifier)
    : file_path_(std::move(path)), device_id_(std::move(device)),
      verifier_(std::move(verifier)) {}

SyncQueueResult DurableSyncQueue::load() {
    std::lock_guard lock(mutex_);
    if (file_path_.empty() || device_id_.empty() || !verifier_)
        return {false, "Queue path, device identity and trusted verifier are required"};

    const auto parent = file_path_.parent_path().empty() ? fs::current_path()
                                                         : file_path_.parent_path();
    if (!safe_directory(parent, true))
        return {false, "Sync queue directory contains an unsafe path component"};
    std::error_code parent_error;
    const auto parent_status = fs::symlink_status(parent, parent_error);
    if (parent_error == std::errc::no_such_file_or_directory ||
        (!parent_error && parent_status.type() == fs::file_type::not_found)) {
        last_sequence_ = 0;
        pending_.clear();
        return {true, {}};
    }
    if (parent_error || fs::is_symlink(parent_status) ||
        !fs::is_directory(parent_status) || !safe_directory(parent, false))
        return {false, "Sync queue directory is unsafe"};
    bool missing = false;
    if (!safe_existing_queue_file(file_path_, missing))
        return {false, "Sync queue path is not a regular non-symlink file"};
    if (missing) {
        last_sequence_ = 0;
        pending_.clear();
        return {true, {}};
    }

    std::error_code ec;
    const auto size = fs::file_size(file_path_, ec);
    if (ec || size > kMaxBytes)
        return {false, ec ? "Cannot inspect sync queue size" : "Sync queue exceeds 64 MiB"};

    std::ifstream in(file_path_, std::ios::binary);
    if (!in) return {false, "Cannot open sync queue"};
    std::string magic(sizeof(kMagic) - 1, '\0');
    in.read(magic.data(), static_cast<std::streamsize>(magic.size()));
    if (!in || magic != kMagic) return {false, "Invalid sync queue header"};

    std::string device;
    std::uint64_t sequence = 0, count = 0;
    if (!rs(in, device) || device != device_id_ || !r64(in, sequence) ||
        !r64(in, count) || count > kMaxEvents)
        return {false, "Invalid sync queue metadata"};

    std::vector<SyncEvent> loaded;
    loaded.reserve(static_cast<std::size_t>(count));
    std::unordered_set<std::string> ids;
    std::uint64_t previous = 0;
    for (std::uint64_t index = 0; index < count; ++index) {
        SyncEvent event;
        if (!re(in, event) || event.device_id != device_id_ ||
            event.device_sequence <= previous || event.device_sequence > sequence ||
            validate_event(event, verifier_.get()).status != EventStatus::Accepted ||
            !ids.insert(event.event_id).second)
            return {false, "Corrupt, untrusted or out-of-order sync queue event"};
        previous = event.device_sequence;
        loaded.push_back(std::move(event));
    }
    if (in.peek() != std::char_traits<char>::eof())
        return {false, "Unexpected trailing bytes in sync queue"};
    last_sequence_ = sequence;
    pending_ = std::move(loaded);
    return {true, {}};
}

SyncQueueResult DurableSyncQueue::enqueue(SyncEvent event) {
    std::lock_guard lock(mutex_);
    if (!verifier_) return {false, "No trusted sync verifier is configured"};
    if (event.device_id != device_id_) return {false, "Event belongs to a different device"};
    if (last_sequence_ == std::numeric_limits<std::uint64_t>::max() ||
        event.device_sequence != last_sequence_ + 1U)
        return {false, "Event sequence is not the next local sequence"};
    if (validate_event(event, verifier_.get()).status != EventStatus::Accepted)
        return {false, "Event failed sync security validation"};
    if (std::any_of(pending_.begin(), pending_.end(), [&](const SyncEvent& queued) {
            return queued.event_id == event.event_id;
        }))
        return {false, "Event identifier already exists in pending queue"};

    pending_.push_back(std::move(event));
    ++last_sequence_;
    auto result = save_locked();
    if (!result.success) {
        --last_sequence_;
        pending_.pop_back();
    }
    return result;
}

SyncQueueResult DurableSyncQueue::acknowledge(const std::vector<std::string>& ids) {
    std::lock_guard lock(mutex_);
    if (ids.empty()) return {true, {}};
    std::unordered_set<std::string> requested;
    for (const auto& id : ids)
        if (id.empty() || !requested.insert(id).second)
            return {false, "Acknowledgement contains empty or duplicate event id"};
    for (const auto& id : requested)
        if (std::none_of(pending_.begin(), pending_.end(), [&](const SyncEvent& event) {
                return event.event_id == id;
            }))
            return {false, "Acknowledgement references an event not pending locally"};

    auto previous = pending_;
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
        [&](const SyncEvent& event) { return requested.contains(event.event_id); }), pending_.end());
    auto result = save_locked();
    if (!result.success) pending_ = std::move(previous);
    return result;
}

std::vector<SyncEvent> DurableSyncQueue::pending(std::size_t limit) const {
    std::lock_guard lock(mutex_);
    const auto count = std::min(limit, pending_.size());
    return {pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(count)};
}
std::uint64_t DurableSyncQueue::last_sequence() const {
    std::lock_guard lock(mutex_);
    return last_sequence_;
}
std::size_t DurableSyncQueue::pending_count() const {
    std::lock_guard lock(mutex_);
    return pending_.size();
}

SyncQueueResult DurableSyncQueue::save_locked() const {
    if (file_path_.empty() || device_id_.empty())
        return {false, "Queue path and device identity are required"};
    std::error_code ec;
    const auto parent = file_path_.parent_path().empty() ? fs::current_path()
                                                         : file_path_.parent_path();
    // Reject symlink ancestors before create_directories() can follow them.
    if (!safe_directory(parent, true))
        return {false, "Sync queue directory contains an unsafe path component"};
    fs::create_directories(parent, ec);
    if (ec || !safe_directory(parent, false))
        return {false, "Cannot create or validate a safe sync queue directory"};
    bool missing = false;
    if (!safe_existing_queue_file(file_path_, missing))
        return {false, "Refusing to replace a non-regular or symlink sync queue"};

    std::ostringstream stream(std::ios::binary | std::ios::out);
    stream.write(kMagic, static_cast<std::streamsize>(sizeof(kMagic) - 1));
    if (!ws(stream, device_id_) || !w64(stream, last_sequence_) ||
        !w64(stream, pending_.size()))
        return {false, "Cannot serialize sync queue metadata"};
    for (const auto& event : pending_)
        if (!we(stream, event)) return {false, "Cannot serialize sync queue event"};
    const std::string serialized = stream.str();
    if (!stream || serialized.size() > kMaxBytes)
        return {false, "Sync queue would exceed 64 MiB"};
    const std::vector<std::uint8_t> bytes(serialized.begin(), serialized.end());

    auto temporary_result = security::detail::write_unique_temporary(
        parent, file_path_.filename().string(), bytes);
    if (!temporary_result)
        return {false, "Cannot safely create temporary sync queue"};
    const auto temporary = temporary_result.value();
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), file_path_.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temporary, ec);
        return {false, "Cannot atomically publish sync queue"};
    }
#else
    fs::rename(temporary, file_path_, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return {false, "Cannot atomically publish sync queue"};
    }
#endif
    return {true, {}};
}
} // namespace automind::sync
