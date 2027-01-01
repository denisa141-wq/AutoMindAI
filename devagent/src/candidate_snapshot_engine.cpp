#include "automindai/candidate_snapshot_engine.hpp"

#include "automindai/git_patch_verifier.hpp"

#include <algorithm>
#include <cstdint>
#include <array>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <limits>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sstream>
#include <string_view>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace automindai {
namespace {
constexpr std::size_t kMaxMetadataBytes = 64U * 1024U;
constexpr std::size_t kMaxCommandOutputBytes = 1024U * 1024U;
constexpr std::uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

struct CommandResult {
    int exit_code{-1};
    bool timed_out{false};
    bool cancelled{false};
    std::string output;
    std::string error;
};

void fnv_update(std::uint64_t& hash, const void* data, const std::size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (std::size_t index = 0; index < size; ++index) {
        hash ^= bytes[index];
        hash *= kFnvPrime;
    }
}

void fnv_update(std::uint64_t& hash, const std::string_view value) {
    fnv_update(hash, value.data(), value.size());
}

std::string hex_fingerprint(const std::uint64_t value) {
    std::ostringstream stream;
    stream << std::hex << std::setfill('0') << std::setw(16) << value;
    return stream.str();
}

std::string trim_ascii(std::string value) {
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r' ||
                              value.back() == ' ' || value.back() == '\t')) {
        value.pop_back();
    }
    std::size_t first = 0;
    while (first < value.size() &&
           (value[first] == ' ' || value[first] == '\t' || value[first] == '\r' ||
            value[first] == '\n')) {
        ++first;
    }
    return value.substr(first);
}

bool valid_id(const std::string& value) {
    if (value.empty() || value.size() > 96 || value == "." || value == "..") return false;
    return std::all_of(value.begin(), value.end(), [](const unsigned char ch) {
        return std::isalnum(ch) != 0 || ch == '-' || ch == '_' || ch == '.';
    });
}

bool contains_secret_marker(const std::string& value) {
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    static constexpr std::array<std::string_view, 18> markers{
        "-----begin private key-----", "-----begin rsa private key-----",
        "-----begin openssh private key-----", "-----begin ec private key-----",
        "ghp_", "github_pat_", "glpat-", "xoxb-", "xoxp-", "sk-",
        "api_key=", "api-key:", "client_secret=", "password=", "passwd=",
        "secret=", "access_token=", "refresh_token="};
    return std::any_of(markers.begin(), markers.end(), [&](const auto marker) {
        return lower.find(marker) != std::string::npos;
    });
}

bool safe_relative_path(const std::string& value) {
    if (value.empty() || value.size() > 512 || value.front() == '/' ||
        value.find('\\') != std::string::npos || value.find(':') != std::string::npos ||
        std::any_of(value.begin(), value.end(), [](const unsigned char ch) {
            return ch < 0x20U || ch == 0x7fU;
        })) {
        return false;
    }
    const std::filesystem::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory() ||
        path.lexically_normal().generic_string() != value) {
        return false;
    }
    for (const auto& component : path) {
        if (component.empty() || component == "." || component == "..") return false;
    }
    const std::string lower = [&] {
        std::string copy = value;
        std::transform(copy.begin(), copy.end(), copy.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return copy;
    }();
    static constexpr std::array<std::string_view, 17> forbidden{
        ".git", "security", "credential", "secret", "private", "device_gateway",
        "third_party", "vendor", "node_modules", "mhr", "riglogic", "dna",
        "skeleton", "skin", "ecu", "obd", "adas"};
    if (std::any_of(forbidden.begin(), forbidden.end(), [&](const auto token) {
            return lower.find(token) != std::string::npos;
        })) {
        return false;
    }
    const std::string extension = [&] {
        std::string copy = path.extension().string();
        std::transform(copy.begin(), copy.end(), copy.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return copy;
    }();
    static constexpr std::array<std::string_view, 13> allowed_extensions{
        ".cpp", ".hpp", ".h", ".cc", ".cxx", ".rs", ".py", ".kt",
        ".kts", ".java", ".js", ".ts", ".md"};
    return std::find(allowed_extensions.begin(), allowed_extensions.end(), extension) !=
           allowed_extensions.end();
}

bool ensure_real_directory(const std::filesystem::path& path, std::string& error) {
    std::error_code fs_error;
    auto status = std::filesystem::symlink_status(path, fs_error);
    if (!fs_error && std::filesystem::exists(status)) {
        if (std::filesystem::is_symlink(status) || !std::filesystem::is_directory(status)) {
            error = "Candidate directory path is not a real directory";
            return false;
        }
        return true;
    }
    fs_error.clear();
    if (!std::filesystem::create_directory(path, fs_error) || fs_error) {
        error = "Unable to create candidate directory";
        return false;
    }
    if (::chmod(path.c_str(), 0700) != 0) {
        error = "Unable to secure candidate directory permissions";
        return false;
    }
    return true;
}

bool read_bounded_text(const std::filesystem::path& path,
                       const std::size_t maximum_bytes,
                       std::string& content,
                       std::string& error) {
    const int descriptor = ::open(
        path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (descriptor < 0) {
        error = "Unable to open candidate artifact without following symlinks";
        return false;
    }

    struct stat before {};
    if (::fstat(descriptor, &before) != 0 || !S_ISREG(before.st_mode) ||
        before.st_size < 0 ||
        static_cast<std::uintmax_t>(before.st_size) > maximum_bytes) {
        (void)::close(descriptor);
        error = "Candidate artifact is not a bounded regular file";
        return false;
    }

    std::string loaded;
    loaded.reserve(static_cast<std::size_t>(before.st_size));
    std::array<char, 8192> buffer{};
    bool read_ok = true;
    for (;;) {
        const ssize_t count = ::read(descriptor, buffer.data(), buffer.size());
        if (count == 0) break;
        if (count < 0) {
            if (errno == EINTR) continue;
            read_ok = false;
            break;
        }
        const auto bytes = static_cast<std::size_t>(count);
        if (bytes > maximum_bytes - std::min(loaded.size(), maximum_bytes)) {
            read_ok = false;
            break;
        }
        loaded.append(buffer.data(), bytes);
    }

    struct stat after {};
    const bool stable = ::fstat(descriptor, &after) == 0 &&
        S_ISREG(after.st_mode) && before.st_dev == after.st_dev &&
        before.st_ino == after.st_ino && before.st_size == after.st_size &&
        before.st_mtim.tv_sec == after.st_mtim.tv_sec &&
        before.st_mtim.tv_nsec == after.st_mtim.tv_nsec &&
        before.st_ctim.tv_sec == after.st_ctim.tv_sec &&
        before.st_ctim.tv_nsec == after.st_ctim.tv_nsec;
    const bool closed = ::close(descriptor) == 0;
    if (!read_ok || !stable || !closed) {
        error = "Candidate artifact changed during bounded read or could not be read";
        return false;
    }
    if (loaded.find('\0') != std::string::npos) {
        error = "Candidate artifact contains binary data";
        return false;
    }
    content = std::move(loaded);
    return true;
}

bool write_private_file(const std::filesystem::path& path,
                        const std::string& content,
                        std::string& error) {
    const int descriptor = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                                  S_IRUSR | S_IWUSR);
    if (descriptor < 0) {
        error = "Unable to create private candidate metadata";
        return false;
    }
    std::size_t offset = 0;
    while (offset < content.size()) {
        const ssize_t count = ::write(descriptor, content.data() + offset, content.size() - offset);
        if (count < 0) {
            if (errno == EINTR) continue;
            error = "Unable to write private candidate metadata";
            ::close(descriptor);
            return false;
        }
        if (count == 0) {
            error = "Candidate metadata write made no progress";
            ::close(descriptor);
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }
    const bool secured = ::fchmod(descriptor, S_IRUSR | S_IWUSR) == 0;
    const bool closed = ::close(descriptor) == 0;
    if (!secured || !closed) {
        error = "Unable to secure candidate metadata file";
        return false;
    }
    return true;
}

CommandResult run_command(const std::vector<std::string>& arguments,
                          const std::chrono::milliseconds timeout,
                          const std::function<bool()>& cancellation_requested,
                          const std::size_t maximum_output = kMaxCommandOutputBytes) {
    CommandResult result;
    if (arguments.empty() || arguments.front().empty()) {
        result.error = "Empty candidate process command";
        return result;
    }
    int pipe_fds[2]{};
    if (::pipe(pipe_fds) != 0) {
        result.error = "Unable to create candidate process pipe";
        return result;
    }
    const int read_flags = ::fcntl(pipe_fds[0], F_GETFL, 0);
    if (read_flags < 0 || ::fcntl(pipe_fds[0], F_SETFL, read_flags | O_NONBLOCK) != 0) {
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        result.error = "Unable to configure candidate process output";
        return result;
    }

    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) {
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        result.error = "Unable to initialize candidate process actions";
        return result;
    }
    int action_error = 0;
    action_error |= posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDOUT_FILENO);
    action_error |= posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDERR_FILENO);
    action_error |= posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    action_error |= posix_spawn_file_actions_addclose(&actions, pipe_fds[1]);
    if (action_error != 0) {
        posix_spawn_file_actions_destroy(&actions);
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        result.error = "Unable to configure candidate process descriptors";
        return result;
    }

    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
    argv.push_back(nullptr);
    char* envp[] = {
        const_cast<char*>("PATH=/usr/bin:/bin"),
        const_cast<char*>("HOME=/nonexistent"),
        const_cast<char*>("LC_ALL=C"),
        const_cast<char*>("LANG=C"),
        const_cast<char*>("GIT_CONFIG_NOSYSTEM=1"),
        const_cast<char*>("GIT_CONFIG_GLOBAL=/dev/null"),
        const_cast<char*>("GIT_TERMINAL_PROMPT=0"),
        const_cast<char*>("GIT_OPTIONAL_LOCKS=0"),
        nullptr};

    posix_spawnattr_t attributes;
    if (posix_spawnattr_init(&attributes) != 0) {
        posix_spawn_file_actions_destroy(&actions);
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        result.error = "Unable to initialize candidate process attributes";
        return result;
    }
    const int attr_error = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) |
                           posix_spawnattr_setpgroup(&attributes, 0);
    if (attr_error != 0) {
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&actions);
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        result.error = "Unable to configure candidate process group";
        return result;
    }

    pid_t child = -1;
    const int spawn_result = posix_spawn(&child, arguments.front().c_str(), &actions,
                                         &attributes, argv.data(), envp);
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipe_fds[1]);
    if (spawn_result != 0) {
        ::close(pipe_fds[0]);
        result.error = "Unable to start trusted candidate process";
        return result;
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, 8192> buffer{};
    bool pipe_closed = false;
    bool child_exited = false;
    int child_status = 0;
    while (!pipe_closed || !child_exited) {
        if (cancellation_requested && cancellation_requested()) {
            (void)::kill(-child, SIGKILL);
            (void)::waitpid(child, nullptr, 0);
            ::close(pipe_fds[0]);
            result.cancelled = true;
            result.error = "Candidate operation was cancelled";
            return result;
        }
        pollfd descriptor{pipe_fds[0], static_cast<short>(POLLIN | POLLHUP), 0};
        const int poll_result = ::poll(&descriptor, 1, 100);
        if (poll_result < 0 && errno != EINTR) {
            (void)::kill(-child, SIGKILL);
            (void)::waitpid(child, nullptr, 0);
            ::close(pipe_fds[0]);
            result.error = "Unable to poll candidate process output";
            return result;
        }
        if (poll_result > 0 && (descriptor.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
            for (;;) {
                const ssize_t count = ::read(pipe_fds[0], buffer.data(), buffer.size());
                if (count == 0) {
                    pipe_closed = true;
                    break;
                }
                if (count < 0) {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    (void)::kill(-child, SIGKILL);
                    (void)::waitpid(child, nullptr, 0);
                    ::close(pipe_fds[0]);
                    result.error = "Unable to read candidate process output";
                    return result;
                }
                const auto bytes = static_cast<std::size_t>(count);
                if (bytes > maximum_output - std::min(result.output.size(), maximum_output)) {
                    (void)::kill(-child, SIGKILL);
                    (void)::waitpid(child, nullptr, 0);
                    ::close(pipe_fds[0]);
                    result.error = "Candidate process output exceeded its limit";
                    return result;
                }
                result.output.append(buffer.data(), bytes);
            }
        }
        if (!child_exited) {
            const pid_t waited = ::waitpid(child, &child_status, WNOHANG);
            if (waited == child) child_exited = true;
            else if (waited < 0 && errno != EINTR) {
                (void)::kill(-child, SIGKILL);
                ::close(pipe_fds[0]);
                result.error = "Unable to wait for candidate process";
                return result;
            }
        }
        if (std::chrono::steady_clock::now() >= deadline && (!pipe_closed || !child_exited)) {
            (void)::kill(-child, SIGKILL);
            (void)::waitpid(child, nullptr, 0);
            ::close(pipe_fds[0]);
            result.timed_out = true;
            result.error = "Candidate process exceeded its time limit";
            return result;
        }
    }
    ::close(pipe_fds[0]);
    if (!WIFEXITED(child_status)) {
        result.error = "Candidate process did not exit normally";
        return result;
    }
    result.exit_code = WEXITSTATUS(child_status);
    if (result.exit_code != 0) result.error = trim_ascii(result.output);
    return result;
}

bool parse_metadata(const std::string& metadata,
                    const std::string& proposal_id,
                    std::vector<std::string>& files,
                    std::vector<std::string>& test_sources,
                    std::string& error) {
    std::istringstream input(metadata);
    std::string line;
    bool format_ok = false;
    bool id_ok = false;
    bool state_ok = false;
    bool patch_not_applied = false;
    bool commands_not_executed = false;
    while (std::getline(input, line)) {
        if (line == "format=1") format_ok = true;
        else if (line == "proposal_id=" + proposal_id) id_ok = true;
        else if (line == "state=accepted;patch_validation=git_apply_check_passed") state_ok = true;
        else if (line == "patch_applied=false") patch_not_applied = true;
        else if (line == "commands_executed=false") commands_not_executed = true;
        else if (line.rfind("file=", 0) == 0) files.push_back(line.substr(5));
        else if (line.rfind("test_source=", 0) == 0) test_sources.push_back(line.substr(12));
    }
    if (!format_ok || !id_ok || !state_ok || !patch_not_applied || !commands_not_executed ||
        files.empty() || files.size() > 8 || test_sources.size() > 4) {
        error = "Proposal metadata is not an accepted, unapplied code proposal";
        return false;
    }
    for (const auto& file : files) {
        if (!safe_relative_path(file)) {
            error = "Proposal metadata contains an unsafe file path";
            return false;
        }
    }
    for (std::size_t index = 0; index < test_sources.size(); ++index) {
        const auto& file = test_sources[index];
        const auto extension = std::filesystem::path(file).extension().string();
        if (!safe_relative_path(file) ||
            (extension != ".cpp" && extension != ".cc" && extension != ".cxx") ||
            std::find(files.begin(), files.end(), file) != files.end() ||
            std::find(test_sources.begin(), test_sources.begin() + static_cast<std::ptrdiff_t>(index), file) !=
                test_sources.begin() + static_cast<std::ptrdiff_t>(index)) {
            error = "Proposal metadata contains an unsafe, duplicate or overlapping test source";
            return false;
        }
    }
    return true;
}

bool parse_patch_paths(const std::string& patch,
                       const std::vector<std::string>& metadata_files,
                       std::vector<std::string>& patch_files,
                       std::string& error) {
    std::istringstream input(patch);
    std::string line;
    std::string old_path;
    bool awaiting_new_path = false;
    while (std::getline(input, line)) {
        if (line.rfind("--- ", 0) == 0) {
            if (awaiting_new_path || line.size() <= 6 || line.compare(4, 2, "a/") != 0) {
                error = "Patch contains an unsupported old-file header";
                return false;
            }
            old_path = line.substr(6);
            if (!safe_relative_path(old_path)) {
                error = "Patch contains an unsafe old-file path";
                return false;
            }
            awaiting_new_path = true;
        } else if (line.rfind("+++ ", 0) == 0) {
            if (!awaiting_new_path || line.size() <= 6 || line.compare(4, 2, "b/") != 0) {
                error = "Patch contains an unsupported new-file header";
                return false;
            }
            const std::string new_path = line.substr(6);
            if (new_path != old_path || !safe_relative_path(new_path)) {
                error = "Patch old/new file paths do not match or are unsafe";
                return false;
            }
            if (std::find(patch_files.begin(), patch_files.end(), new_path) != patch_files.end()) {
                error = "Patch contains a duplicate file path";
                return false;
            }
            patch_files.push_back(new_path);
            awaiting_new_path = false;
            old_path.clear();
        } else if (line == "GIT binary patch" || line.rfind("new file mode ", 0) == 0 ||
                   line.rfind("deleted file mode ", 0) == 0 ||
                   line.rfind("rename from ", 0) == 0 || line.rfind("rename to ", 0) == 0 ||
                   line.rfind("copy from ", 0) == 0 || line.rfind("copy to ", 0) == 0) {
            error = "Patch contains an unsupported binary, rename or file-mode operation";
            return false;
        }
    }
    if (awaiting_new_path || patch_files.empty()) {
        error = "Patch does not contain complete unified-diff file headers";
        return false;
    }
    auto sorted_patch_files = patch_files;
    auto sorted_metadata_files = metadata_files;
    std::sort(sorted_patch_files.begin(), sorted_patch_files.end());
    std::sort(sorted_metadata_files.begin(), sorted_metadata_files.end());
    if (sorted_patch_files != sorted_metadata_files) {
        error = "Patch file list does not match the accepted proposal metadata";
        return false;
    }
    return true;
}

bool fingerprint_tree(const std::filesystem::path& root,
                      const std::uint64_t maximum_bytes,
                      const std::size_t maximum_entries,
                      std::string& fingerprint,
                      std::uint64_t& total_bytes,
                      std::string& error,
                      const std::function<bool()>& cancellation_requested = {}) {
    std::error_code fs_error;
    const auto root_status = std::filesystem::symlink_status(root, fs_error);
    if (fs_error || std::filesystem::is_symlink(root_status) ||
        !std::filesystem::is_directory(root_status)) {
        error = "Candidate project root is not a real directory";
        return false;
    }
    std::vector<std::filesystem::path> files;
    std::filesystem::recursive_directory_iterator iterator(root, fs_error);
    const std::filesystem::recursive_directory_iterator end;
    if (fs_error) {
        error = "Unable to scan candidate project";
        return false;
    }
    std::size_t entries = 0;
    for (; iterator != end; iterator.increment(fs_error)) {
        if (cancellation_requested && cancellation_requested()) {
            error = "Candidate scan was cancelled";
            return false;
        }
        if (fs_error || ++entries > maximum_entries) {
            error = "Candidate project entry count exceeded its limit";
            return false;
        }
        const auto status = iterator->symlink_status(fs_error);
        if (fs_error || std::filesystem::is_symlink(status)) {
            error = "Candidate project contains a symlink";
            return false;
        }
        if (std::filesystem::is_directory(status)) continue;
        if (!std::filesystem::is_regular_file(status)) {
            error = "Candidate project contains a non-regular file";
            return false;
        }
        const auto size = iterator->file_size(fs_error);
        if (fs_error || size > maximum_bytes - std::min(total_bytes, maximum_bytes)) {
            error = "Candidate project exceeded its size limit";
            return false;
        }
        total_bytes += size;
        files.push_back(iterator->path());
    }
    if (fs_error) {
        error = "Unable to complete candidate project scan";
        return false;
    }
    std::sort(files.begin(), files.end());
    std::uint64_t hash = kFnvOffset;
    std::uint64_t verified_total_bytes = 0;
    std::array<char, 8192> buffer{};
    for (const auto& file : files) {
        if (cancellation_requested && cancellation_requested()) {
            error = "Candidate fingerprint was cancelled";
            return false;
        }
        const auto relative = std::filesystem::relative(file, root, fs_error).generic_string();
        if (fs_error) {
            error = "Unable to derive candidate relative path";
            return false;
        }
        const int descriptor = ::open(
            file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (descriptor < 0) {
            error = "Unable to open candidate file without following symlinks";
            return false;
        }
        struct stat before {};
        if (::fstat(descriptor, &before) != 0 || !S_ISREG(before.st_mode) ||
            before.st_size < 0 ||
            static_cast<std::uint64_t>(before.st_size) >
                maximum_bytes - std::min(verified_total_bytes, maximum_bytes)) {
            (void)::close(descriptor);
            error = "Candidate file is not a bounded regular file";
            return false;
        }

        fnv_update(hash, relative);
        const char separator = '\0';
        fnv_update(hash, &separator, 1);
        std::uint64_t file_bytes = 0;
        bool read_ok = true;
        for (;;) {
            const ssize_t count = ::read(descriptor, buffer.data(), buffer.size());
            if (count == 0) break;
            if (count < 0) {
                if (errno == EINTR) continue;
                read_ok = false;
                break;
            }
            const auto bytes = static_cast<std::size_t>(count);
            if (bytes > maximum_bytes -
                std::min(verified_total_bytes + file_bytes, maximum_bytes)) {
                read_ok = false;
                break;
            }
            file_bytes += bytes;
            fnv_update(hash, buffer.data(), bytes);
        }
        struct stat after {};
        const bool stable = ::fstat(descriptor, &after) == 0 &&
            S_ISREG(after.st_mode) && before.st_dev == after.st_dev &&
            before.st_ino == after.st_ino && before.st_size == after.st_size &&
            before.st_mtim.tv_sec == after.st_mtim.tv_sec &&
            before.st_mtim.tv_nsec == after.st_mtim.tv_nsec &&
            before.st_ctim.tv_sec == after.st_ctim.tv_sec &&
            before.st_ctim.tv_nsec == after.st_ctim.tv_nsec;
        const bool closed = ::close(descriptor) == 0;
        if (!read_ok || !stable || !closed ||
            file_bytes != static_cast<std::uint64_t>(before.st_size)) {
            error = "Candidate file changed during bounded fingerprint read";
            return false;
        }
        verified_total_bytes += file_bytes;
    }
    total_bytes = verified_total_bytes;
    fingerprint = hex_fingerprint(hash);
    return true;
}

std::string candidate_metadata(const std::string& proposal_id,
                               const std::string& source_head,
                               const std::string& patch_fingerprint,
                               const std::string& candidate_fingerprint,
                               const std::string& relative_project,
                               const std::vector<std::string>& files,
                               const std::vector<std::string>& test_sources) {
    std::string metadata = "format=1\nproposal_id=" + proposal_id +
        "\nsource_head=" + source_head +
        "\npatch_fingerprint_fnv1a64=" + patch_fingerprint +
        "\ncandidate_fingerprint_fnv1a64=" + candidate_fingerprint +
        "\nproject_directory=" + relative_project +
        "\npatch_applied_to_candidate=true\npatch_applied_to_source=false\ncommands_executed=false\nstatus=ready_for_build_test\n";
    for (const auto& file : files) metadata += "file=" + file + "\n";
    for (const auto& file : test_sources) metadata += "test_source=" + file + "\n";
    return metadata;
}

std::string metadata_value(const std::string& metadata, const std::string& key) {
    std::istringstream input(metadata);
    std::string line;
    const std::string prefix = key + "=";
    while (std::getline(input, line)) {
        if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
    }
    return {};
}

} // namespace

CandidateSnapshotEngine::CandidateSnapshotEngine(AdaptiveWorkspace& workspace,
                                                 CandidateSnapshotEngineConfig config)
    : workspace_(workspace), config_(std::move(config)) {
    if (config_.source_workspace.empty() || config_.max_snapshot_bytes == 0 ||
        config_.max_entries == 0 || config_.max_patch_bytes == 0 ||
        config_.process_timeout.count() <= 0) {
        throw std::invalid_argument("Invalid candidate snapshot engine configuration");
    }
    std::error_code fs_error;
    source_workspace_ = std::filesystem::canonical(config_.source_workspace, fs_error);
    if (fs_error || source_workspace_.empty()) {
        throw std::invalid_argument("Candidate source workspace must be an existing directory");
    }
}

CandidateSnapshotResult CandidateSnapshotEngine::create(
    const std::string& proposal_id,
    const std::function<bool()>& cancellation_requested) const {
    CandidateSnapshotResult result;
    result.proposal_id = proposal_id;
    if (!valid_id(proposal_id)) {
        result.message = "Invalid candidate proposal identifier";
        return result;
    }
    if (cancellation_requested && cancellation_requested()) {
        result.message = "Candidate creation was cancelled before it started";
        return result;
    }

    const auto proposal_directory = workspace_.review_directory() / "code-proposals" / proposal_id;
    std::string error;
    std::error_code fs_error;
    const auto proposal_status = std::filesystem::symlink_status(proposal_directory, fs_error);
    if (fs_error || std::filesystem::is_symlink(proposal_status) ||
        !std::filesystem::is_directory(proposal_status)) {
        result.message = "Accepted code proposal directory was not found";
        return result;
    }
    std::string proposal_metadata;
    if (!read_bounded_text(proposal_directory / "metadata.txt", kMaxMetadataBytes,
                           proposal_metadata, error)) {
        result.message = error;
        return result;
    }
    std::vector<std::string> metadata_files;
    std::vector<std::string> metadata_test_sources;
    if (!parse_metadata(proposal_metadata, proposal_id, metadata_files,
                        metadata_test_sources, error)) {
        result.message = error;
        return result;
    }
    const auto patch_path = proposal_directory / "proposal.patch";
    std::string patch;
    if (!read_bounded_text(patch_path, config_.max_patch_bytes, patch, error)) {
        result.message = error;
        return result;
    }
    std::vector<std::string> patch_files;
    if (!parse_patch_paths(patch, metadata_files, patch_files, error)) {
        result.message = error;
        return result;
    }
    std::uint64_t patch_hash = kFnvOffset;
    fnv_update(patch_hash, patch);
    result.patch_fingerprint = hex_fingerprint(patch_hash);
    result.changed_files = patch_files;
    result.test_sources = metadata_test_sources;

    const auto status_result = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "status", "--porcelain=v1", "-z",
         "--untracked-files=all"}, config_.process_timeout, cancellation_requested);
    if (status_result.cancelled || status_result.timed_out || status_result.exit_code != 0) {
        result.message = status_result.error.empty() ? "Unable to inspect source workspace status"
                                                     : status_result.error;
        return result;
    }
    if (!status_result.output.empty()) {
        result.message = "Source workspace is not clean; refusing to snapshot a moving worktree";
        return result;
    }
    const auto root_result = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "rev-parse", "--show-toplevel"},
        config_.process_timeout, cancellation_requested);
    if (root_result.exit_code != 0 || trim_ascii(root_result.output) != source_workspace_.string()) {
        result.message = "Source workspace does not resolve to the expected Git root";
        return result;
    }
    const auto head_result = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "rev-parse", "HEAD"},
        config_.process_timeout, cancellation_requested);
    if (head_result.exit_code != 0) {
        result.message = "Unable to identify source workspace HEAD";
        return result;
    }
    result.source_head = trim_ascii(head_result.output);
    if (result.source_head.size() != 40 && result.source_head.size() != 64) {
        result.message = "Source workspace returned an invalid Git object identifier";
        return result;
    }
    const auto index_result = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "ls-files", "--stage"},
        config_.process_timeout, cancellation_requested);
    if (index_result.exit_code != 0) {
        result.message = "Unable to inspect tracked source files";
        return result;
    }
    std::istringstream index_lines(index_result.output);
    std::string index_line;
    while (std::getline(index_lines, index_line)) {
        if (index_line.rfind("160000 ", 0) == 0) {
            result.message = "Source workspace contains a Git submodule; candidate archive is refused";
            return result;
        }
    }

    const auto candidate_parent = workspace_.in_progress_directory() / "candidate-snapshots";
    if (!ensure_real_directory(candidate_parent, error)) {
        result.message = error;
        return result;
    }
    const auto candidate_directory = candidate_parent / proposal_id;
    const auto project_directory = candidate_directory / "project";
    result.candidate_directory = candidate_directory;
    result.project_directory = project_directory;

    fs_error.clear();
    const auto existing_status = std::filesystem::symlink_status(candidate_directory, fs_error);
    if (!fs_error && std::filesystem::exists(existing_status)) {
        if (std::filesystem::is_symlink(existing_status) ||
            !std::filesystem::is_directory(existing_status)) {
            result.message = "Existing candidate path is not a real directory";
            return result;
        }
        std::string existing_metadata;
        if (!read_bounded_text(candidate_directory / "candidate-metadata.txt", kMaxMetadataBytes,
                                existing_metadata, error)) {
            result.message = "Existing candidate is incomplete or unreadable: " + error;
            return result;
        }
        std::uint64_t existing_bytes = 0;
        std::string existing_fingerprint;
        std::vector<std::string> existing_test_sources;
        {
            std::istringstream existing_lines(existing_metadata);
            std::string existing_line;
            while (std::getline(existing_lines, existing_line)) {
                if (existing_line.rfind("test_source=", 0) == 0) {
                    existing_test_sources.push_back(existing_line.substr(12));
                }
            }
        }
        std::string existing_patch;
        if (!read_bounded_text(candidate_directory / "applied.patch", config_.max_patch_bytes,
                               existing_patch, error)) {
            result.message = "Existing candidate patch artifact is missing or invalid";
            return result;
        }
        std::uint64_t existing_patch_hash = kFnvOffset;
        fnv_update(existing_patch_hash, existing_patch);
        if (!fingerprint_tree(project_directory, config_.max_snapshot_bytes,
                              config_.max_entries, existing_fingerprint, existing_bytes,
                              error, cancellation_requested) ||
            hex_fingerprint(existing_patch_hash) != result.patch_fingerprint ||
            metadata_value(existing_metadata, "format") != "1" ||
            metadata_value(existing_metadata, "proposal_id") != proposal_id ||
            metadata_value(existing_metadata, "source_head") != result.source_head ||
            metadata_value(existing_metadata, "status") != "ready_for_build_test" ||
            metadata_value(existing_metadata, "project_directory") !=
                ("candidate-snapshots/" + proposal_id + "/project") ||
            metadata_value(existing_metadata, "patch_fingerprint_fnv1a64") != result.patch_fingerprint ||
            metadata_value(existing_metadata, "candidate_fingerprint_fnv1a64") != existing_fingerprint ||
            metadata_value(existing_metadata, "patch_applied_to_candidate") != "true" ||
            metadata_value(existing_metadata, "patch_applied_to_source") != "false" ||
            metadata_value(existing_metadata, "commands_executed") != "false" ||
            existing_test_sources != metadata_test_sources) {
            result.message = "Existing candidate snapshot failed idempotency or integrity checks";
            return result;
        }
        result.candidate_fingerprint = existing_fingerprint;
        result.accepted = true;
        result.retained = true;
        result.message = "Verified existing candidate snapshot; no files were overwritten";
        return result;
    }

    (void)workspace_.refresh();
    if (config_.max_snapshot_bytes > std::numeric_limits<std::uint64_t>::max() / 2U ||
        !workspace_.can_allocate(config_.max_snapshot_bytes * 2U)) {
        result.message = "Adaptive workspace budget is insufficient for a bounded candidate snapshot";
        return result;
    }
    if (!ensure_real_directory(candidate_directory, error) ||
        !ensure_real_directory(project_directory, error)) {
        result.message = error;
        return result;
    }
    auto reject_candidate = [&](const std::string& reason) {
        std::string ignored;
        (void)write_private_file(candidate_directory / "candidate-error.txt", reason + "\n", ignored);
        const auto rejected_parent = workspace_.rejected_directory() / "code-candidates";
        if (ensure_real_directory(rejected_parent, ignored)) {
            const auto rejected_path = rejected_parent / proposal_id;
            std::error_code move_error;
            const bool destination_exists = std::filesystem::exists(rejected_path, move_error);
            if (!move_error && !destination_exists) {
                move_error.clear();
                std::filesystem::rename(candidate_directory, rejected_path, move_error);
                if (!move_error) {
                    result.candidate_directory = rejected_path;
                    result.project_directory = rejected_path / "project";
                    result.retained = true;
                }
            }
        }
        result.accepted = false;
        result.message = reason;
        return result;
    };

    const auto archive_path = candidate_directory / "snapshot.tar";
    const auto archive_result = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "archive", "--format=tar",
         "--output=" + archive_path.string(), "HEAD"},
        config_.process_timeout, cancellation_requested);
    if (archive_result.cancelled || archive_result.timed_out || archive_result.exit_code != 0) {
        return reject_candidate(archive_result.error.empty() ? "Unable to export source Git tree"
                                                              : archive_result.error);
    }
    if (::chmod(archive_path.c_str(), S_IRUSR | S_IWUSR) != 0) {
        return reject_candidate("Unable to secure source archive permissions");
    }
    const auto archive_size = std::filesystem::file_size(archive_path, fs_error);
    if (fs_error || archive_size > config_.max_snapshot_bytes) {
        return reject_candidate("Source Git archive exceeds the candidate snapshot size limit");
    }
    const auto extract_result = run_command(
        {"/usr/bin/tar", "-xf", archive_path.string(), "-C", project_directory.string(),
         "--no-same-owner", "--no-same-permissions"},
        config_.process_timeout, cancellation_requested);
    fs_error.clear();
    const bool archive_removed = std::filesystem::remove(archive_path, fs_error);
    if (extract_result.cancelled || extract_result.timed_out || extract_result.exit_code != 0) {
        return reject_candidate(extract_result.error.empty() ? "Unable to extract candidate archive"
                                                              : extract_result.error);
    }
    if (!archive_removed || fs_error) {
        return reject_candidate("Unable to remove temporary candidate archive");
    }
    fs_error.clear();
    if (std::filesystem::exists(project_directory / ".git", fs_error) || fs_error) {
        return reject_candidate("Candidate archive unexpectedly contains Git metadata");
    }

    std::uint64_t before_bytes = 0;
    std::string before_fingerprint;
    if (!fingerprint_tree(project_directory, config_.max_snapshot_bytes, config_.max_entries,
                          before_fingerprint, before_bytes, error, cancellation_requested)) {
        return reject_candidate(error);
    }
    for (const auto& file : patch_files) {
        const auto candidate_file = project_directory / file;
        fs_error.clear();
        const auto file_status = std::filesystem::symlink_status(candidate_file, fs_error);
        if (fs_error || std::filesystem::is_symlink(file_status) ||
            !std::filesystem::is_regular_file(file_status)) {
            return reject_candidate("Patch target is absent or not a regular candidate file: " + file);
        }
    }
    for (const auto& file : metadata_test_sources) {
        const auto candidate_file = project_directory / file;
        fs_error.clear();
        const auto file_status = std::filesystem::symlink_status(candidate_file, fs_error);
        if (fs_error || std::filesystem::is_symlink(file_status) ||
            !std::filesystem::is_regular_file(file_status)) {
            return reject_candidate("Declared C++ test source is absent or not a regular candidate file: " + file);
        }
    }
    const auto patch_check = GitPatchVerifier::verify_candidate_snapshot(project_directory, patch_path);
    if (!patch_check.passed) {
        return reject_candidate(patch_check.diagnostic.empty()
            ? "Candidate patch validation failed" : patch_check.diagnostic);
    }
    const auto apply_result = GitPatchVerifier::apply_to_candidate_snapshot(project_directory, patch_path);
    if (!apply_result.passed) {
        return reject_candidate(apply_result.diagnostic.empty()
            ? "Patch application to candidate snapshot failed" : apply_result.diagnostic);
    }

    std::uint64_t after_bytes = 0;
    if (!fingerprint_tree(project_directory, config_.max_snapshot_bytes, config_.max_entries,
                          result.candidate_fingerprint, after_bytes, error, cancellation_requested)) {
        return reject_candidate(error);
    }
    if (result.candidate_fingerprint == before_fingerprint) {
        return reject_candidate("Candidate fingerprint did not change after patch application");
    }
    for (const auto& file : patch_files) {
        std::string candidate_content;
        if (!read_bounded_text(project_directory / file, 4096, candidate_content, error)) {
            return reject_candidate("Patched candidate file failed text validation: " + file);
        }
        if (contains_secret_marker(candidate_content)) {
            return reject_candidate("Patched candidate file contains a sensitive credential marker: " + file);
        }
    }
    for (const auto& file : metadata_test_sources) {
        std::string test_content;
        if (!read_bounded_text(project_directory / file, 4096, test_content, error) ||
            contains_secret_marker(test_content)) {
            return reject_candidate("Candidate C++ test source failed credential/text validation: " + file);
        }
    }
    const auto final_status = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "status", "--porcelain=v1", "-z",
         "--untracked-files=all"}, config_.process_timeout, cancellation_requested);
    const auto final_head = run_command(
        {"/usr/bin/git", "-C", source_workspace_.string(), "rev-parse", "HEAD"},
        config_.process_timeout, cancellation_requested);
    if (final_status.exit_code != 0 || !final_status.output.empty() || final_head.exit_code != 0 ||
        trim_ascii(final_head.output) != result.source_head) {
        return reject_candidate("Source workspace changed while candidate snapshot was being created");
    }

    std::string write_error;
    if (!write_private_file(candidate_directory / "applied.patch", patch, write_error)) {
        return reject_candidate(write_error);
    }
    const std::string relative_project = "candidate-snapshots/" + proposal_id + "/project";
    const std::string metadata = candidate_metadata(proposal_id, result.source_head,
        result.patch_fingerprint, result.candidate_fingerprint, relative_project,
        patch_files, metadata_test_sources);
    if (!write_private_file(candidate_directory / "candidate-metadata.txt", metadata, write_error)) {
        return reject_candidate(write_error);
    }
    result.accepted = true;
    result.retained = true;
    result.message = "Patch applied only to an isolated candidate snapshot; source workspace unchanged";
    return result;
}

} // namespace automindai
