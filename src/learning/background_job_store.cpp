#include "learning/background_job_store.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <limits>
#include <system_error>
#include <unordered_set>
#include <utility>

#ifdef _WIN32
// windows.h is included below for the named lock implementation.
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace automind::learning {

class BackgroundJobStoreLock final {
public:
    ~BackgroundJobStoreLock() {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) {
            OVERLAPPED overlapped{};
            UnlockFileEx(handle_, 0U, 1U, 0U, &overlapped);
            CloseHandle(handle_);
        }
#else
        if (descriptor_ >= 0) {
            (void)::flock(descriptor_, LOCK_UN);
            (void)::close(descriptor_);
        }
#endif
    }

    bool acquire(const std::filesystem::path& state_file, std::string* error) {
        auto lock_path = state_file;
        lock_path += ".lock";
#ifdef _WIN32
        handle_ = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                              nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            if (error) *error = "Cannot open learning job lock file";
            return false;
        }
        BY_HANDLE_FILE_INFORMATION lock_info{};
        if (!GetFileInformationByHandle(handle_, &lock_info) ||
            (lock_info.dwFileAttributes &
             (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0U) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
            if (error) *error = "Learning job lock must be a regular non-reparse file";
            return false;
        }
        OVERLAPPED overlapped{};
        if (!LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                        0U, 1U, 0U, &overlapped)) {
            if (error) *error = "Another process already owns this learning job store";
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
            return false;
        }
#else
#if !defined(O_NOFOLLOW)
        if (error) *error = "Safe no-follow access is unavailable for the learning job lock";
        return false;
#else
        descriptor_ = ::open(lock_path.c_str(),
                             O_CREAT | O_RDWR | O_NOFOLLOW | O_NONBLOCK
#ifdef O_CLOEXEC
                             | O_CLOEXEC
#endif
                             , S_IRUSR | S_IWUSR);
        if (descriptor_ < 0) {
            if (error) *error = "Cannot securely open learning job lock file";
            return false;
        }
        struct stat lock_info {};
        if (::fstat(descriptor_, &lock_info) != 0 || !S_ISREG(lock_info.st_mode)) {
            (void)::close(descriptor_);
            descriptor_ = -1;
            if (error) *error = "Learning job lock must be a regular non-symlink file";
            return false;
        }
#endif
        if (::flock(descriptor_, LOCK_EX | LOCK_NB) != 0) {
            if (error) *error = "Another process already owns this learning job store";
            (void)::close(descriptor_);
            descriptor_ = -1;
            return false;
        }
#endif
        return true;
    }

private:
#ifdef _WIN32
    HANDLE handle_{INVALID_HANDLE_VALUE};
#else
    int descriptor_{-1};
#endif
};

namespace {

constexpr std::size_t kMaxJobs = 5000U;
constexpr std::uintmax_t kMaxStateBytes = 8U * 1024U * 1024U;
constexpr const char* kFileHeader = "AUTOMINDAI_LEARNING_JOBS\t1";

std::string to_hex(const std::string& value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size() * 2U);
    for (const unsigned char ch : value) {
        result.push_back(digits[ch >> 4U]);
        result.push_back(digits[ch & 0x0fU]);
    }
    return result;
}

bool from_hex(const std::string& value, std::string& output,
              std::size_t max_size, bool allow_empty) {
    if ((value.size() % 2U) != 0U || value.size() / 2U > max_size ||
        (!allow_empty && value.empty())) return false;
    const auto digit = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    std::string decoded;
    decoded.reserve(value.size() / 2U);
    for (std::size_t i = 0; i < value.size(); i += 2U) {
        const int high = digit(value[i]);
        const int low = digit(value[i + 1U]);
        if (high < 0 || low < 0) return false;
        decoded.push_back(static_cast<char>((high << 4) | low));
    }
    output = std::move(decoded);
    return allow_empty || !output.empty();
}

template <typename T>
bool parse_number(const std::string& value, T& output) {
    if (value.empty()) return false;
    const auto parsed = std::from_chars(
        value.data(), value.data() + value.size(), output);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size();
}

bool atomic_replace(const std::filesystem::path& temporary,
                    const std::filesystem::path& destination,
                    std::string* error) {
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        if (error) *error = "Cannot atomically replace job state file (Win32 error " +
                            std::to_string(GetLastError()) + ")";
        return false;
    }
#else
    if (std::rename(temporary.c_str(), destination.c_str()) != 0) {
        if (error) *error = "Cannot atomically replace job state file";
        return false;
    }
#endif
    return true;
}

bool valid_kind(unsigned int value) {
    return value <= static_cast<unsigned int>(LearningJobKind::CodeAnalysis);
}

bool valid_state(unsigned int value) {
    return value <= static_cast<unsigned int>(LearningJobState::Cancelled);
}

// Read the state through a pinned regular-file handle. Path-based exists(),
// file_size(), and ifstream checks can all follow a symlink substituted between
// validation and open; this helper rejects symlinks/reparse points at open time.
bool read_regular_state_file(const std::filesystem::path& path,
                             std::string& contents, bool& missing,
                             std::string* error) {
    missing = false;
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            missing = true;
            return true;
        }
        if (error) *error = "Cannot securely open learning job state file";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER size{};
    if (!GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes &
         (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0U ||
        !GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
        static_cast<std::uint64_t>(size.QuadPart) > kMaxStateBytes) {
        CloseHandle(file);
        if (error) *error = "Learning job state must be a bounded regular non-reparse file";
        return false;
    }
    contents.clear();
    contents.reserve(static_cast<std::size_t>(size.QuadPart));
    char buffer[16384];
    for (;;) {
        DWORD read_count = 0;
        if (!ReadFile(file, buffer, static_cast<DWORD>(sizeof(buffer)), &read_count, nullptr)) {
            CloseHandle(file);
            if (error) *error = "Cannot read learning job state file";
            return false;
        }
        if (read_count == 0U) break;
        if (contents.size() + static_cast<std::size_t>(read_count) > kMaxStateBytes) {
            CloseHandle(file);
            if (error) *error = "Learning job state file exceeds the size limit";
            return false;
        }
        contents.append(buffer, static_cast<std::size_t>(read_count));
    }
    CloseHandle(file);
    if (contents.size() != static_cast<std::size_t>(size.QuadPart)) {
        if (error) *error = "Learning job state changed while it was being read";
        return false;
    }
    return true;
#else
#if !defined(O_NOFOLLOW)
    if (error) *error = "Safe no-follow access is unavailable for the learning job state";
    return false;
#else
    int flags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int file = ::open(path.c_str(), flags);
    if (file < 0) {
        if (errno == ENOENT) {
            missing = true;
            return true;
        }
        if (error) *error = "Cannot securely open learning job state file";
        return false;
    }
    struct stat info {};
    if (::fstat(file, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 ||
        static_cast<std::uintmax_t>(info.st_size) > kMaxStateBytes) {
        (void)::close(file);
        if (error) *error = "Learning job state must be a bounded regular non-symlink file";
        return false;
    }
    contents.clear();
    contents.reserve(static_cast<std::size_t>(info.st_size));
    char buffer[16384];
    for (;;) {
        const auto count = ::read(file, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) {
            (void)::close(file);
            if (error) *error = "Cannot read learning job state file";
            return false;
        }
        if (count == 0) break;
        if (contents.size() + static_cast<std::size_t>(count) > kMaxStateBytes) {
            (void)::close(file);
            if (error) *error = "Learning job state file exceeds the size limit";
            return false;
        }
        contents.append(buffer, static_cast<std::size_t>(count));
    }
    struct stat after {};
    const bool unchanged = ::fstat(file, &after) == 0 &&
        after.st_dev == info.st_dev && after.st_ino == info.st_ino &&
        after.st_size == info.st_size &&
        contents.size() == static_cast<std::size_t>(info.st_size);
    (void)::close(file);
    if (!unchanged) {
        if (error) *error = "Learning job state changed while it was being read";
        return false;
    }
    return true;
#endif
#endif
}

} // namespace

BackgroundJobStore::BackgroundJobStore(std::filesystem::path state_file)
    : state_file_(std::move(state_file)) {}

BackgroundJobStore::~BackgroundJobStore() = default;

bool BackgroundJobStore::valid_text(
    const std::string& value, std::size_t max_size, bool allow_empty) {
    if (value.size() > max_size || (!allow_empty && value.empty())) return false;
    for (const unsigned char ch : value) {
        if (ch == 0U) return false;
    }
    return true;
}

bool BackgroundJobStore::valid_workspace(const std::string& path) {
    if (path.empty() || path.size() > 512U ||
        path.front() == '/' || path.front() == '\\' ||
        path.find(':') != std::string::npos) return false;

    // Validate both separator styles on every host OS. A persisted workspace
    // path must not become a traversal path when moved between Windows/Linux.
    std::string component;
    for (const char ch : path) {
        if (ch == '/' || ch == '\\') {
            if (component.empty() || component == "." || component == "..")
                return false;
            component.clear();
            continue;
        }
        if (static_cast<unsigned char>(ch) < 0x20U) return false;
        component.push_back(ch);
    }
    return !component.empty() && component != "." && component != "..";
}

bool BackgroundJobStore::persist_locked(
    const std::vector<LearningJob>& snapshot, std::string* error) const {
    if (state_file_.empty()) {
        if (error) *error = "Job state file path is empty";
        return false;
    }
    std::error_code ec;
    const auto parent = state_file_.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            if (error) *error = "Cannot create job state directory: " + ec.message();
            return false;
        }
    }

    // Give each write attempt its own temporary file. A fixed ".tmp" name
    // lets separate store instances/processes truncate each other's in-flight
    // snapshots before either one reaches the atomic rename.
    static std::atomic_uint64_t temporary_sequence{0U};
#ifdef _WIN32
    const auto process_id = static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    const auto process_id = static_cast<std::uint64_t>(::getpid());
#endif
    const auto timestamp = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto sequence = temporary_sequence.fetch_add(1U, std::memory_order_relaxed);
    auto temporary = state_file_;
    temporary += ".tmp." + std::to_string(process_id) + "." +
                 std::to_string(timestamp) + "." + std::to_string(sequence);
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            if (error) *error = "Cannot open temporary job state file";
            return false;
        }
        output << kFileHeader << '\n';
        for (const auto& job : snapshot) {
            output << to_hex(job.id) << '\t'
                   << static_cast<unsigned int>(job.kind) << '\t'
                   << static_cast<unsigned int>(job.state) << '\t'
                   << static_cast<unsigned int>(job.progress_percent) << '\t'
                   << to_hex(job.workspace_relative) << '\t'
                   << to_hex(job.checkpoint) << '\t'
                   << to_hex(job.last_error) << '\n';
        }
        output.flush();
        if (!output) {
            if (error) *error = "Cannot flush temporary job state file";
            output.close();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    if (!atomic_replace(temporary, state_file_, error)) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}

bool BackgroundJobStore::load(std::string* error) {
    std::lock_guard lock(mutex_);
    if (state_file_.empty()) {
        if (error) *error = "Job state file path is empty";
        return false;
    }
    if (!process_lock_) {
        std::error_code directory_error;
        const auto parent = state_file_.parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, directory_error);
            if (directory_error) {
                if (error) *error = "Cannot create job state directory: " + directory_error.message();
                return false;
            }
        }
        auto candidate_lock = std::make_unique<BackgroundJobStoreLock>();
        if (!candidate_lock->acquire(state_file_, error)) return false;
        process_lock_ = std::move(candidate_lock);
    }
    std::string state_contents;
    bool state_missing = false;
    if (!read_regular_state_file(state_file_, state_contents, state_missing, error))
        return false;
    if (state_missing) {
        jobs_.clear();
        next_id_ = 1U;
        return true;
    }
    std::istringstream input(state_contents, std::ios::in | std::ios::binary);
    std::string line;
    if (!std::getline(input, line) || line != kFileHeader) {
        if (error) *error = "Unsupported or corrupt job state header";
        return false;
    }

    std::vector<LearningJob> loaded;
    std::unordered_set<std::string> ids;
    std::uint64_t next_id = 1U;
    while (std::getline(input, line)) {
        if (line.empty() || loaded.size() >= kMaxJobs) {
            if (error) *error = "Job state contains an empty row or too many jobs";
            return false;
        }
        std::string fields[7];
        std::size_t start = 0U;
        for (std::size_t i = 0U; i < 6U; ++i) {
            const auto delimiter = line.find('\t', start);
            if (delimiter == std::string::npos) {
                if (error) *error = "Malformed job state row";
                return false;
            }
            fields[i] = line.substr(start, delimiter - start);
            start = delimiter + 1U;
        }
        fields[6] = line.substr(start);
        if (fields[6].find('\t') != std::string::npos) {
            if (error) *error = "Malformed job state row";
            return false;
        }

        unsigned int kind = 0U, state = 0U, progress = 0U;
        LearningJob job;
        if (!from_hex(fields[0], job.id, 80U, false) ||
            !parse_number(fields[1], kind) || !valid_kind(kind) ||
            !parse_number(fields[2], state) || !valid_state(state) ||
            !parse_number(fields[3], progress) || progress > 100U ||
            !from_hex(fields[4], job.workspace_relative, 512U, false) ||
            !from_hex(fields[5], job.checkpoint, 4096U, true) ||
            !from_hex(fields[6], job.last_error, 4096U, true)) {
            if (error) *error = "Job state row contains invalid fields";
            return false;
        }
        job.kind = static_cast<LearningJobKind>(kind);
        job.state = static_cast<LearningJobState>(state);
        job.progress_percent = static_cast<std::uint8_t>(progress);
        if (!valid_workspace(job.workspace_relative) ||
            job.id.rfind("job-", 0U) != 0U || !ids.insert(job.id).second ||
            !valid_text(job.checkpoint, 4096U, true) ||
            !valid_text(job.last_error, 4096U, true)) {
            if (error) *error = "Job state row violates validation rules";
            return false;
        }
        if (job.state == LearningJobState::Completed && progress != 100U) {
            if (error) *error = "Completed job must have 100 percent progress";
            return false;
        }
        if (job.state == LearningJobState::Queued &&
            (progress != 0U || !job.checkpoint.empty())) {
            if (error) *error = "Queued job cannot contain progress or a checkpoint";
            return false;
        }
        std::uint64_t numeric_id = 0U;
        const auto suffix = job.id.substr(4U);
        if (!parse_number(suffix, numeric_id) ||
            numeric_id == std::numeric_limits<std::uint64_t>::max()) {
            if (error) *error = "Job ID is invalid";
            return false;
        }
        next_id = std::max(next_id, numeric_id + 1U);
        loaded.push_back(std::move(job));
    }
    if (!input.eof()) {
        if (error) *error = "Error reading job state file";
        return false;
    }
    // The state bytes were read from a pinned, validated regular-file handle.
    // A job left in Running state at process shutdown is an interrupted job.
    // Recover it as Paused so no work is silently considered active after restart.
    bool recovered_interrupted_job = false;
    for (auto& job : loaded) {
        if (job.state == LearningJobState::Running) {
            job.state = LearningJobState::Paused;
            recovered_interrupted_job = true;
        }
    }
    if (recovered_interrupted_job && !persist_locked(loaded, error)) return false;
    jobs_ = std::move(loaded);
    next_id_ = next_id;
    return true;
}

std::optional<std::string> BackgroundJobStore::enqueue(
    LearningJobKind kind, std::string workspace_relative, std::string* error) {
    std::lock_guard lock(mutex_);
    if (!process_lock_) {
        if (error) *error = "Load the job store successfully before enqueueing jobs";
        return std::nullopt;
    }
    if (!valid_kind(static_cast<unsigned int>(kind)) ||
        !valid_workspace(workspace_relative) || jobs_.size() >= kMaxJobs ||
        next_id_ == std::numeric_limits<std::uint64_t>::max()) {
        if (error) *error = "Job request is invalid or queue capacity is exhausted";
        return std::nullopt;
    }
    auto candidate = jobs_;
    const std::string id = "job-" + std::to_string(next_id_);
    candidate.push_back({id, kind, LearningJobState::Queued, 0U,
                         std::move(workspace_relative), {}, {}});
    if (!persist_locked(candidate, error)) return std::nullopt;
    jobs_ = std::move(candidate);
    ++next_id_;
    return id;
}

bool BackgroundJobStore::transition(
    const std::string& id, LearningJobState next,
    std::string error_text, std::string* error) {
    std::lock_guard lock(mutex_);
    if (!process_lock_) {
        if (error) *error = "Load the job store successfully before changing jobs";
        return false;
    }
    if (!valid_text(error_text, 4096U, true) ||
        !valid_state(static_cast<unsigned int>(next))) {
        if (error) *error = "Invalid job transition data";
        return false;
    }
    auto candidate = jobs_;
    const auto it = std::find_if(candidate.begin(), candidate.end(),
        [&id](const LearningJob& job) { return job.id == id; });
    if (it == candidate.end()) {
        if (error) *error = "Job ID was not found";
        return false;
    }
    const auto current = it->state;
    const bool allowed =
        (current == LearningJobState::Queued &&
            (next == LearningJobState::Running || next == LearningJobState::Cancelled)) ||
        (current == LearningJobState::Running &&
            (next == LearningJobState::Paused || next == LearningJobState::Completed ||
             next == LearningJobState::Failed)) ||
        (current == LearningJobState::Paused &&
            (next == LearningJobState::Running || next == LearningJobState::Queued ||
             next == LearningJobState::Cancelled)) ||
        (current == LearningJobState::Failed &&
            (next == LearningJobState::Queued || next == LearningJobState::Cancelled));
    if (!allowed) {
        if (error) *error = "Requested job state transition is not allowed";
        return false;
    }
    it->state = next;
    it->last_error = std::move(error_text);
    if (next == LearningJobState::Queued) {
        it->progress_percent = 0U;
        it->checkpoint.clear();
        it->last_error.clear();
    }
    if (next == LearningJobState::Completed) it->progress_percent = 100U;
    if (!persist_locked(candidate, error)) return false;
    jobs_ = std::move(candidate);
    return true;
}

bool BackgroundJobStore::save_checkpoint(
    const std::string& id, std::uint32_t progress_percent,
    std::string checkpoint, std::string* error) {
    std::lock_guard lock(mutex_);
    if (!process_lock_) {
        if (error) *error = "Load the job store successfully before saving checkpoints";
        return false;
    }
    if (progress_percent > 100U || !valid_text(checkpoint, 4096U, true)) {
        if (error) *error = "Checkpoint data is invalid";
        return false;
    }
    auto candidate = jobs_;
    const auto it = std::find_if(candidate.begin(), candidate.end(),
        [&id](const LearningJob& job) { return job.id == id; });
    if (it == candidate.end() ||
        (it->state != LearningJobState::Running &&
         it->state != LearningJobState::Paused)) {
        if (error) *error = "Checkpoint can only be saved for a running or paused job";
        return false;
    }
    if (progress_percent < it->progress_percent) {
        if (error) *error = "Checkpoint progress cannot move backwards";
        return false;
    }
    it->progress_percent = static_cast<std::uint8_t>(progress_percent);
    it->checkpoint = std::move(checkpoint);
    if (!persist_locked(candidate, error)) return false;
    jobs_ = std::move(candidate);
    return true;
}

std::vector<LearningJob> BackgroundJobStore::all() const {
    std::lock_guard lock(mutex_);
    return jobs_;
}

std::optional<LearningJob> BackgroundJobStore::find(const std::string& id) const {
    std::lock_guard lock(mutex_);
    const auto it = std::find_if(jobs_.begin(), jobs_.end(),
        [&id](const LearningJob& job) { return job.id == id; });
    if (it == jobs_.end()) return std::nullopt;
    return *it;
}

std::size_t BackgroundJobStore::queued_count() const {
    std::lock_guard lock(mutex_);
    return static_cast<std::size_t>(std::count_if(
        jobs_.begin(), jobs_.end(), [](const LearningJob& job) {
            return job.state == LearningJobState::Queued;
        }));
}

} // namespace automind::learning
