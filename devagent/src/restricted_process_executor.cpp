#include "automindai/restricted_process_executor.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <array>

#include <limits.h>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#if defined(__linux__)
#include <elf.h>
#include <linux/landlock.h>
// Older Linux UAPI headers may predate Landlock ABI v2/v3 access bits.
// Keep the canonical UAPI bit positions available at compile time; the
// runtime ABI probe below ensures these bits are only requested when supported.
#ifndef LANDLOCK_ACCESS_FS_REFER
#define LANDLOCK_ACCESS_FS_REFER (1ULL << 13)
#endif
#ifndef LANDLOCK_ACCESS_FS_TRUNCATE
#define LANDLOCK_ACCESS_FS_TRUNCATE (1ULL << 14)
#endif
#include <linux/filter.h>
#include <linux/audit.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sched.h>
#include <sys/syscall.h>
#endif
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace automindai {
#if defined(__unix__) || defined(__APPLE__)
namespace {

bool path_is_within(const std::filesystem::path& child,
                    const std::filesystem::path& parent) {
    auto child_it = child.begin();
    for (auto parent_it = parent.begin(); parent_it != parent.end();
         ++parent_it, ++child_it) {
        if (child_it == child.end() || *child_it != *parent_it) {
            return false;
        }
    }
    return true;
}

bool contains_nul(const std::string& value) {
    return value.find('\0') != std::string::npos;
}

// Count only regular files; directory traversal does not follow symlinks.
// Any inspection error fails closed because the limit could not be verified.
bool measure_workspace_bytes(const std::filesystem::path& root,
                             const std::uint64_t limit,
                             std::uint64_t& total) {
    total = 0;
    std::error_code error;
    std::filesystem::recursive_directory_iterator iterator(
        root, std::filesystem::directory_options::none, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error) return false;
    std::size_t entries = 0;
    for (; iterator != end; iterator.increment(error)) {
        if (error || ++entries > 100000) return false;
        const auto status = iterator->symlink_status(error);
        if (error) return false;
        if (!std::filesystem::is_regular_file(status)) continue;
        const auto bytes = iterator->file_size(error);
        if (error || bytes > limit - std::min(limit, total)) return false;
        total += bytes;
        if (total > limit) return false;
    }
    return !error;
}

#if defined(__linux__)
class ScopedFd final {
public:
    explicit ScopedFd(const int fd = -1) noexcept : fd_(fd) {}
    ~ScopedFd() { if (fd_ >= 0) ::close(fd_); }
    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;
    ScopedFd(ScopedFd&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    ScopedFd& operator=(ScopedFd&& other) noexcept {
        if (this != &other) {
            if (fd_ >= 0) ::close(fd_);
            fd_ = other.fd_;
            other.fd_ = -1;
        }
        return *this;
    }
    [[nodiscard]] int get() const noexcept { return fd_; }
private:
    int fd_;
};

int open_path(const std::filesystem::path& path) {
    return ::open(path.c_str(), O_PATH | O_CLOEXEC);
}

bool read_exact_at(const int fd, void* buffer, const std::size_t size,
                   const off_t offset) {
    auto* bytes = static_cast<unsigned char*>(buffer);
    std::size_t completed = 0;
    while (completed < size) {
        const auto count = ::pread(fd, bytes + completed, size - completed,
                                   offset + static_cast<off_t>(completed));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        completed += static_cast<std::size_t>(count);
    }
    return true;
}

bool discover_elf_interpreter(const std::filesystem::path& executable,
                              std::filesystem::path& interpreter) {
    ScopedFd fd(::open(executable.c_str(), O_RDONLY | O_CLOEXEC));
    if (fd.get() < 0) return false;

    std::array<unsigned char, EI_NIDENT> ident{};
    if (!read_exact_at(fd.get(), ident.data(), ident.size(), 0) ||
        ident[EI_MAG0] != ELFMAG0 || ident[EI_MAG1] != ELFMAG1 ||
        ident[EI_MAG2] != ELFMAG2 || ident[EI_MAG3] != ELFMAG3 ||
        ident[EI_DATA] != ELFDATA2LSB) {
        return false;
    }

    std::uint64_t phoff = 0;
    std::uint16_t phentsize = 0;
    std::uint16_t phnum = 0;
    if (ident[EI_CLASS] == ELFCLASS64) {
        Elf64_Ehdr header{};
        if (!read_exact_at(fd.get(), &header, sizeof(header), 0) ||
            header.e_phentsize != sizeof(Elf64_Phdr)) return false;
        phoff = header.e_phoff;
        phentsize = header.e_phentsize;
        phnum = header.e_phnum;
    } else if (ident[EI_CLASS] == ELFCLASS32) {
        Elf32_Ehdr header{};
        if (!read_exact_at(fd.get(), &header, sizeof(header), 0) ||
            header.e_phentsize != sizeof(Elf32_Phdr)) return false;
        phoff = header.e_phoff;
        phentsize = header.e_phentsize;
        phnum = header.e_phnum;
    } else {
        return false;
    }
    if (phnum > 128) return false;

    for (std::uint16_t index = 0; index < phnum; ++index) {
        std::uint32_t type = 0;
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
        const auto entry_offset = static_cast<off_t>(phoff +
            static_cast<std::uint64_t>(index) * phentsize);
        if (ident[EI_CLASS] == ELFCLASS64) {
            Elf64_Phdr header{};
            if (!read_exact_at(fd.get(), &header, sizeof(header), entry_offset))
                return false;
            type = header.p_type;
            offset = header.p_offset;
            size = header.p_filesz;
        } else {
            Elf32_Phdr header{};
            if (!read_exact_at(fd.get(), &header, sizeof(header), entry_offset))
                return false;
            type = header.p_type;
            offset = header.p_offset;
            size = header.p_filesz;
        }
        if (type != PT_INTERP) continue;
        if (size < 2 || size > PATH_MAX) return false;
        std::array<char, PATH_MAX + 1> path{};
        if (!read_exact_at(fd.get(), path.data(), static_cast<std::size_t>(size),
                           static_cast<off_t>(offset)) ||
            path[size - 1] != '\0') return false;
        interpreter = std::filesystem::canonical(path.data());
        return true;
    }
    interpreter.clear(); // A static ELF binary has no PT_INTERP.
    return true;
}

bool add_landlock_path_rule(const int ruleset_fd, const int path_fd,
                            const std::uint64_t allowed_access) {
    landlock_path_beneath_attr rule{};
    rule.allowed_access = allowed_access;
    rule.parent_fd = path_fd;
    return ::syscall(SYS_landlock_add_rule, ruleset_fd,
                     LANDLOCK_RULE_PATH_BENEATH, &rule, 0) == 0;
}

bool apply_network_deny_seccomp(const bool allow_process_creation,
                                 const bool allow_unix_socketpair) {
    std::vector<sock_filter> filter;
    filter.reserve(40);
#if defined(__x86_64__)
    constexpr std::uint32_t expected_arch = AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
    constexpr std::uint32_t expected_arch = AUDIT_ARCH_AARCH64;
#elif defined(__i386__)
    constexpr std::uint32_t expected_arch = AUDIT_ARCH_I386;
#else
    return false;
#endif
    filter.push_back(BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                              static_cast<unsigned int>(offsetof(seccomp_data, arch))));
    filter.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, expected_arch, 1, 0));
    filter.push_back(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS));
    filter.push_back(BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                              static_cast<unsigned int>(offsetof(seccomp_data, nr))));
#define AUTOMINDAI_DENY_SYSCALL(number) do { \
    filter.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, \
                              static_cast<std::uint32_t>(number), 0, 1)); \
    filter.push_back(BPF_STMT(BPF_RET | BPF_K, \
                              SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA))); \
} while (false)
#ifdef SYS_socketcall
    AUTOMINDAI_DENY_SYSCALL(SYS_socketcall);
#endif
#ifdef SYS_socket
    AUTOMINDAI_DENY_SYSCALL(SYS_socket);
#endif
#ifdef SYS_socketpair
    if (allow_unix_socketpair) {
        filter.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                  static_cast<std::uint32_t>(SYS_socketpair), 0, 4));
        filter.push_back(BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                  static_cast<unsigned int>(offsetof(seccomp_data, args[0]))));
        filter.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                  static_cast<std::uint32_t>(AF_UNIX), 1, 0));
        filter.push_back(BPF_STMT(BPF_RET | BPF_K,
                                  SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)));
        filter.push_back(BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                  static_cast<unsigned int>(offsetof(seccomp_data, nr))));
    } else {
        AUTOMINDAI_DENY_SYSCALL(SYS_socketpair);
    }
#endif
#ifdef SYS_connect
    AUTOMINDAI_DENY_SYSCALL(SYS_connect);
#endif
#ifdef SYS_accept
    AUTOMINDAI_DENY_SYSCALL(SYS_accept);
#endif
#ifdef SYS_accept4
    AUTOMINDAI_DENY_SYSCALL(SYS_accept4);
#endif
#ifdef SYS_bind
    AUTOMINDAI_DENY_SYSCALL(SYS_bind);
#endif
#ifdef SYS_listen
    AUTOMINDAI_DENY_SYSCALL(SYS_listen);
#endif
#ifdef SYS_sendto
    AUTOMINDAI_DENY_SYSCALL(SYS_sendto);
#endif
#ifdef SYS_recvfrom
    AUTOMINDAI_DENY_SYSCALL(SYS_recvfrom);
#endif
#ifdef SYS_sendmsg
    if (!allow_unix_socketpair) AUTOMINDAI_DENY_SYSCALL(SYS_sendmsg);
#endif
#ifdef SYS_recvmsg
    if (!allow_unix_socketpair) AUTOMINDAI_DENY_SYSCALL(SYS_recvmsg);
#endif
#ifdef SYS_sendmmsg
    if (!allow_unix_socketpair) AUTOMINDAI_DENY_SYSCALL(SYS_sendmmsg);
#endif
#ifdef SYS_recvmmsg
    if (!allow_unix_socketpair) AUTOMINDAI_DENY_SYSCALL(SYS_recvmmsg);
#endif
#ifdef SYS_shutdown
    if (!allow_unix_socketpair) AUTOMINDAI_DENY_SYSCALL(SYS_shutdown);
#endif
#ifdef SYS_ptrace
    AUTOMINDAI_DENY_SYSCALL(SYS_ptrace);
#endif
#ifdef SYS_mount
    AUTOMINDAI_DENY_SYSCALL(SYS_mount);
#endif
#ifdef SYS_umount2
    AUTOMINDAI_DENY_SYSCALL(SYS_umount2);
#endif
#ifdef SYS_unshare
    AUTOMINDAI_DENY_SYSCALL(SYS_unshare);
#endif
#ifdef SYS_setns
    AUTOMINDAI_DENY_SYSCALL(SYS_setns);
#endif
#ifdef SYS_bpf
    AUTOMINDAI_DENY_SYSCALL(SYS_bpf);
#endif
#ifdef SYS_perf_event_open
    AUTOMINDAI_DENY_SYSCALL(SYS_perf_event_open);
#endif
#ifdef SYS_keyctl
    AUTOMINDAI_DENY_SYSCALL(SYS_keyctl);
#endif
#ifdef SYS_userfaultfd
    AUTOMINDAI_DENY_SYSCALL(SYS_userfaultfd);
#endif
#ifdef SYS_io_uring_setup
    AUTOMINDAI_DENY_SYSCALL(SYS_io_uring_setup);
#endif
#ifdef SYS_open_by_handle_at
    AUTOMINDAI_DENY_SYSCALL(SYS_open_by_handle_at);
#endif
    if (!allow_process_creation) {
#ifdef SYS_clone
        AUTOMINDAI_DENY_SYSCALL(SYS_clone);
#endif
#ifdef SYS_clone3
        AUTOMINDAI_DENY_SYSCALL(SYS_clone3);
#endif
#ifdef SYS_fork
        AUTOMINDAI_DENY_SYSCALL(SYS_fork);
#endif
#ifdef SYS_vfork
        AUTOMINDAI_DENY_SYSCALL(SYS_vfork);
#endif
    }
    filter.push_back(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW));
#undef AUTOMINDAI_DENY_SYSCALL
    sock_fprog program{};
    program.len = static_cast<unsigned short>(filter.size());
    program.filter = filter.data();
    return ::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0;
}

bool apply_landlock(const int workspace_fd, const int usr_fd,
                    const int etc_fd, const std::vector<int>& executable_fds) {
    const int abi = static_cast<int>(::syscall(
        SYS_landlock_create_ruleset, nullptr, 0,
        LANDLOCK_CREATE_RULESET_VERSION));
    if (abi < 1) return false;

    std::uint64_t handled = LANDLOCK_ACCESS_FS_EXECUTE |
        LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_READ_FILE |
        LANDLOCK_ACCESS_FS_READ_DIR | LANDLOCK_ACCESS_FS_REMOVE_DIR |
        LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_CHAR |
        LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG |
        LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO |
        LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_MAKE_SYM;
    if (abi >= 2) handled |= LANDLOCK_ACCESS_FS_REFER;
    if (abi >= 3) handled |= LANDLOCK_ACCESS_FS_TRUNCATE;

    landlock_ruleset_attr attributes{};
    attributes.handled_access_fs = handled;
    const int ruleset_fd = static_cast<int>(::syscall(
        SYS_landlock_create_ruleset, &attributes, sizeof(attributes), 0));
    if (ruleset_fd < 0) return false;
    ScopedFd ruleset(ruleset_fd);

    constexpr std::uint64_t read_only =
        LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR;
    std::uint64_t workspace_access = read_only |
        LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_DIR |
        LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_DIR |
        LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_MAKE_SYM;
    if (abi >= 2) workspace_access |= LANDLOCK_ACCESS_FS_REFER;
    if (abi >= 3) workspace_access |= LANDLOCK_ACCESS_FS_TRUNCATE;
    constexpr std::uint64_t executable_file =
        LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_READ_FILE;

    if (!add_landlock_path_rule(ruleset.get(), workspace_fd, workspace_access) ||
        !add_landlock_path_rule(ruleset.get(), usr_fd, read_only) ||
        !add_landlock_path_rule(ruleset.get(), etc_fd, read_only)) {
        return false;
    }
    for (const int executable_fd : executable_fds) {
        if (!add_landlock_path_rule(ruleset.get(), executable_fd,
                                    executable_file)) {
            return false;
        }
    }

    if (::syscall(SYS_landlock_restrict_self, ruleset.get(), 0) != 0) {
        return false;
    }
    return true;
}
#endif

} // namespace
#endif

RestrictedProcessExecutor::RestrictedProcessExecutor(Config config)
    : config_(std::move(config)) {
    if (config_.timeout <= std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("process timeout must be positive");
    }
    if (config_.max_output_bytes == 0 || config_.max_output_bytes > 64U * 1024U * 1024U) {
        throw std::invalid_argument("max_output_bytes must be in [1, 67108864]");
    }
    if (config_.cpu_time_limit_seconds == 0 || config_.max_processes == 0 ||
        config_.memory_limit_bytes == 0 || config_.file_size_limit_bytes == 0 ||
        config_.max_workspace_bytes == 0) {
        throw std::invalid_argument("process resource limits must be positive");
    }
}

RestrictedProcessExecutor::Result RestrictedProcessExecutor::run(
    const Request& request) const {
    Result result;
    const auto started = std::chrono::steady_clock::now();
    const auto finish = [&result, started]() {
        result.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
        return result;
    };

#if !defined(__linux__)
    (void)request;
    result.status = Status::UnsupportedPlatform;
    result.error = "restricted process execution is currently supported on POSIX platforms";
    return finish();
#else
    try {
        if (request.executable.empty() || request.working_directory.empty() ||
            request.arguments.size() > 256) {
            result.status = Status::InvalidRequest;
            result.error = "executable, working directory and at most 256 arguments are required";
            return finish();
        }

        const auto root = std::filesystem::canonical(config_.sandbox_root);
        const auto workdir = std::filesystem::canonical(request.working_directory);
        const auto executable = std::filesystem::canonical(request.executable);
        if (!std::filesystem::is_directory(root) ||
            !std::filesystem::is_directory(workdir) ||
            !path_is_within(workdir, root)) {
            result.status = Status::InvalidRequest;
            result.error = "working directory must be inside sandbox_root";
            return finish();
        }
        std::uint64_t initial_workspace_bytes = 0;
        if (!measure_workspace_bytes(workdir, config_.max_workspace_bytes,
                                     initial_workspace_bytes)) {
            result.status = Status::WorkspaceLimitExceeded;
            result.error = "working directory already exceeds its aggregate disk budget or cannot be inspected";
            return finish();
        }

        bool executable_allowed = false;
        for (const auto& allowed : config_.allowed_executables) {
            if (std::filesystem::canonical(allowed) == executable) {
                executable_allowed = true;
                break;
            }
        }
        if (!executable_allowed) {
            result.status = Status::InvalidRequest;
            result.error = "executable is not in the configured allowlist";
            return finish();
        }
#if defined(__linux__)
        const auto runtime_root = std::filesystem::canonical("/usr");
        if (!path_is_within(executable, runtime_root) &&
            !path_is_within(executable, workdir)) {
            result.status = Status::InvalidRequest;
            result.error = "Linux sandbox executables must resolve beneath /usr or the working directory";
            return finish();
        }
        std::vector<ScopedFd> landlock_path_fds;
        std::vector<int> executable_fds;
        const auto retain_path = [&landlock_path_fds](const std::filesystem::path& path) {
            const int fd = open_path(path);
            if (fd < 0) return -1;
            landlock_path_fds.emplace_back(fd);
            return fd;
        };
        const int workspace_fd = retain_path(workdir);
        const int usr_fd = retain_path(runtime_root);
        const int etc_fd = retain_path(std::filesystem::canonical("/etc"));
        const int target_fd = retain_path(executable);
        if (workspace_fd < 0 || usr_fd < 0 || etc_fd < 0 || target_fd < 0) {
            result.status = Status::SandboxUnavailable;
            result.error = std::string("failed to pin Landlock policy paths: ") +
                           std::strerror(errno);
            return finish();
        }
        const auto pinned_workspace = std::filesystem::canonical(
            "/proc/self/fd/" + std::to_string(workspace_fd));
        if (!path_is_within(pinned_workspace, root)) {
            result.status = Status::InvalidRequest;
            result.error = "pinned working directory escaped sandbox_root";
            return finish();
        }
        executable_fds.push_back(target_fd);
        std::set<std::filesystem::path> interpreter_paths;
        const auto add_interpreter_rule = [&](const std::filesystem::path& binary) {
            std::filesystem::path interpreter;
            if (!discover_elf_interpreter(binary, interpreter)) return false;
            if (interpreter.empty()) return true;
            if (!path_is_within(interpreter, runtime_root)) return false;
            if (!interpreter_paths.insert(interpreter).second) return true;
            const int interpreter_fd = retain_path(interpreter);
            if (interpreter_fd < 0) return false;
            executable_fds.push_back(interpreter_fd);
            return true;
        };
        if (!add_interpreter_rule(executable)) {
            result.status = Status::InvalidRequest;
            result.error = "Linux sandbox executable must be a valid ELF file with an interpreter beneath /usr";
            return finish();
        }
        for (const auto& configured_path : config_.allowed_executables) {
            const auto allowed_executable = std::filesystem::canonical(configured_path);
            if (!std::filesystem::is_regular_file(allowed_executable) ||
                (!path_is_within(allowed_executable, runtime_root) &&
                 !path_is_within(allowed_executable, workdir))) {
                result.status = Status::InvalidRequest;
                result.error = "every configured executable must be a regular file beneath /usr or the working directory";
                return finish();
            }
            if (::access(allowed_executable.c_str(), X_OK) != 0) {
                result.status = Status::InvalidRequest;
                result.error = "a configured executable is not executable";
                return finish();
            }
            if (allowed_executable == executable) continue;
            const int allowed_fd = retain_path(allowed_executable);
            if (allowed_fd < 0) {
                result.status = Status::SandboxUnavailable;
                result.error = std::string("failed to pin an allowlisted executable: ") +
                               std::strerror(errno);
                return finish();
            }
            executable_fds.push_back(allowed_fd);
            if (!add_interpreter_rule(allowed_executable)) {
                result.status = Status::InvalidRequest;
                result.error = "configured executable has an invalid ELF interpreter or one outside /usr";
                return finish();
            }
        }
#endif
        if (::access(executable.c_str(), X_OK) != 0) {
            result.status = Status::InvalidRequest;
            result.error = "allowlisted executable is not executable";
            return finish();
        }

        std::size_t argument_bytes = executable.native().size() + 1;
        std::vector<std::string> argument_storage;
        argument_storage.reserve(request.arguments.size() + 1);
        argument_storage.push_back(executable.string());
        for (const auto& argument : request.arguments) {
            if (contains_nul(argument) || argument.size() > 65536 ||
                argument_bytes > 262144 - std::min<std::size_t>(argument.size() + 1, 262144)) {
                result.status = Status::InvalidRequest;
                result.error = "arguments contain NUL or exceed the 256 KiB limit";
                return finish();
            }
            argument_bytes += argument.size() + 1;
            argument_storage.push_back(argument);
        }

        std::set<std::string> allowed_environment(
            config_.allowed_environment_keys.begin(),
            config_.allowed_environment_keys.end());
        std::vector<std::string> environment_storage;
        environment_storage.reserve(request.environment.size());
        std::size_t environment_bytes = 0;
        for (const auto& [key, value] : request.environment) {
            if (key.empty() || key.find('=') != std::string::npos ||
                contains_nul(key) || contains_nul(value) ||
                allowed_environment.find(key) == allowed_environment.end() ||
                key.size() + value.size() + 2 > 65536 -
                    std::min<std::size_t>(environment_bytes, 65536)) {
                result.status = Status::InvalidRequest;
                result.error = "environment contains an invalid key or exceeds the 64 KiB allowlist limit";
                return finish();
            }
            environment_bytes += key.size() + value.size() + 2;
            environment_storage.push_back(key + "=" + value);
        }

        std::vector<char*> argv;
        argv.reserve(argument_storage.size() + 1);
        for (auto& value : argument_storage) {
            argv.push_back(value.data());
        }
        argv.push_back(nullptr);

        std::vector<char*> envp;
        envp.reserve(environment_storage.size() + 1);
        for (auto& value : environment_storage) {
            envp.push_back(value.data());
        }
        envp.push_back(nullptr);

        const auto cancellation_requested = [&request]() noexcept {
            if (!request.cancellation_requested) {
                return false;
            }
            try {
                return request.cancellation_requested();
            } catch (...) {
                return true;
            }
        };
        if (cancellation_requested()) {
            result.status = Status::Cancelled;
            result.error = "process execution cancelled before launch";
            return finish();
        }

        // Reserve before fork so bounded output capture does not allocate while a child is alive.
        result.output.reserve(config_.max_output_bytes);

        int pipe_fds[2]{-1, -1};
        if (::pipe(pipe_fds) != 0) {
            result.status = Status::LaunchFailed;
            result.error = std::string("pipe failed: ") + std::strerror(errno);
            return finish();
        }
        const int flags = ::fcntl(pipe_fds[0], F_GETFL, 0);
        if (flags < 0 || ::fcntl(pipe_fds[0], F_SETFL, flags | O_NONBLOCK) < 0 ||
            ::fcntl(pipe_fds[0], F_SETFD, FD_CLOEXEC) < 0 ||
            ::fcntl(pipe_fds[1], F_SETFD, FD_CLOEXEC) < 0) {
            const int saved_errno = errno;
            ::close(pipe_fds[0]);
            ::close(pipe_fds[1]);
            result.status = Status::LaunchFailed;
            result.error = std::string("fcntl failed: ") + std::strerror(saved_errno);
            return finish();
        }

        for (int index = 0; index < 2; ++index) {
            if (pipe_fds[index] <= STDERR_FILENO) {
                const int duplicated = ::fcntl(pipe_fds[index], F_DUPFD_CLOEXEC, 3);
                if (duplicated < 0) {
                    const int saved_errno = errno;
                    ::close(pipe_fds[0]);
                    ::close(pipe_fds[1]);
                    result.status = Status::LaunchFailed;
                    result.error = std::string("failed to reserve pipe descriptors: ") +
                                   std::strerror(saved_errno);
                    return finish();
                }
                ::close(pipe_fds[index]);
                pipe_fds[index] = duplicated;
            }
        }

        const pid_t child = ::fork();
        if (child < 0) {
            const int saved_errno = errno;
            ::close(pipe_fds[0]);
            ::close(pipe_fds[1]);
            result.status = Status::LaunchFailed;
            result.error = std::string("fork failed: ") + std::strerror(saved_errno);
            return finish();
        }

        if (child == 0) {
            if (::setpgid(0, 0) != 0) {
                _exit(125);
            }
#if defined(__linux__)
            if (::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
                _exit(125);
            }
            if (config_.restrict_to_single_cpu) {
                cpu_set_t available_cpus;
                CPU_ZERO(&available_cpus);
                if (::sched_getaffinity(0, sizeof(available_cpus), &available_cpus) != 0) {
                    _exit(125);
                }
                cpu_set_t restricted_cpus;
                CPU_ZERO(&restricted_cpus);
                bool selected_cpu = false;
                for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
                    if (CPU_ISSET(cpu, &available_cpus)) {
                        CPU_SET(cpu, &restricted_cpus);
                        selected_cpu = true;
                        break;
                    }
                }
                if (!selected_cpu ||
                    ::sched_setaffinity(0, sizeof(restricted_cpus), &restricted_cpus) != 0) {
                    _exit(125);
                }
            }
#endif
            const int null_input = ::open("/dev/null", O_RDONLY);
            if (null_input < 0 ||
                (null_input != STDIN_FILENO && ::dup2(null_input, STDIN_FILENO) < 0) ||
                ::dup2(pipe_fds[1], STDOUT_FILENO) < 0 ||
                ::dup2(pipe_fds[1], STDERR_FILENO) < 0) {
                _exit(125);
            }
            if (null_input != STDIN_FILENO) {
                ::close(null_input);
            }
            ::close(pipe_fds[0]);
            ::close(pipe_fds[1]);
#if defined(__linux__)
            if (::fchdir(workspace_fd) != 0) {
                _exit(125);
            }
#else
            if (::chdir(workdir.c_str()) != 0) {
                _exit(125);
            }
#endif
            (void)::umask(0077);

            struct rlimit limit {};
            limit.rlim_cur = limit.rlim_max = static_cast<rlim_t>(config_.cpu_time_limit_seconds);
            if (::setrlimit(RLIMIT_CPU, &limit) != 0) {
                _exit(125);
            }
#ifdef RLIMIT_AS
            limit.rlim_cur = limit.rlim_max = static_cast<rlim_t>(config_.memory_limit_bytes);
            if (::setrlimit(RLIMIT_AS, &limit) != 0) {
                _exit(125);
            }
#endif
            limit.rlim_cur = limit.rlim_max = 0;
            if (::setrlimit(RLIMIT_CORE, &limit) != 0) {
                _exit(125);
            }
            limit.rlim_cur = limit.rlim_max = static_cast<rlim_t>(config_.file_size_limit_bytes);
            if (::setrlimit(RLIMIT_FSIZE, &limit) != 0) {
                _exit(125);
            }
#ifdef RLIMIT_NPROC
            limit.rlim_cur = limit.rlim_max = static_cast<rlim_t>(config_.max_processes);
            if (::setrlimit(RLIMIT_NPROC, &limit) != 0) {
                _exit(125);
            }
#endif
            limit.rlim_cur = limit.rlim_max = 64;
            if (::setrlimit(RLIMIT_NOFILE, &limit) != 0) {
                _exit(125);
            }
#if defined(__linux__)
            {
                if (!apply_landlock(workspace_fd, usr_fd, etc_fd,
                                    executable_fds)) {
                    _exit(124);
                }
                if (!apply_network_deny_seccomp(config_.allow_process_creation,
                                                config_.allow_unix_socketpair)) {
                    _exit(125);
                }
            }
#ifdef SYS_close_range
            if (target_fd > STDERR_FILENO + 1 &&
                ::syscall(SYS_close_range, 3U,
                          static_cast<unsigned int>(target_fd - 1), 0U) != 0) {
                _exit(125);
            }
            if (::syscall(SYS_close_range,
                          static_cast<unsigned int>(target_fd + 1), ~0U, 0U) != 0) {
                _exit(125);
            }
#else
            // Do not run with inherited descriptors when the kernel API needed
            // to close them safely is unavailable.
            _exit(125);
#endif
            (void)::syscall(SYS_execveat, target_fd, "", argv.data(), envp.data(),
                            AT_EMPTY_PATH);
#else
            const long maximum = ::sysconf(_SC_OPEN_MAX);
            const int open_max = maximum > 0
                ? static_cast<int>(std::min<long>(maximum, 65536)) : 1024;
            for (int fd = 3; fd < open_max; ++fd) ::close(fd);
            ::execve(executable.c_str(), argv.data(), envp.data());
#endif
            _exit(errno == ENOENT ? 127 : 126);
        }

        (void)::setpgid(child, child);
        ::close(pipe_fds[1]);
        const auto deadline = started + config_.timeout;
        auto next_workspace_scan = started;
        bool pipe_open = true;
        bool child_exited = false;
        bool terminated = false;
        bool wait_failed = false;
        int wait_status = 0;
        char buffer[8192];

        while (pipe_open || !child_exited) {
            if (!terminated && cancellation_requested()) {
                result.status = Status::Cancelled;
                result.error = "process execution cancelled";
                terminated = true;
                (void)::kill(-child, SIGKILL);
                (void)::kill(child, SIGKILL);
            }
            const auto now = std::chrono::steady_clock::now();
            if (!terminated && now >= next_workspace_scan) {
                std::uint64_t workspace_bytes = 0;
                if (!measure_workspace_bytes(workdir, config_.max_workspace_bytes,
                                             workspace_bytes)) {
                    result.status = Status::WorkspaceLimitExceeded;
                    result.error = "aggregate workspace disk budget exceeded or could not be verified";
                    terminated = true;
                    (void)::kill(-child, SIGKILL);
                    (void)::kill(child, SIGKILL);
                }
                next_workspace_scan = now + std::chrono::milliseconds(100);
            }
            if (!terminated && now >= deadline) {
                result.status = Status::TimedOut;
                terminated = true;
                (void)::kill(-child, SIGKILL);
                (void)::kill(child, SIGKILL);
            }

            struct pollfd descriptor {};
            descriptor.fd = pipe_fds[0];
            descriptor.events = POLLIN | POLLHUP;
            (void)::poll(&descriptor, 1, 10);

            if (pipe_open && (descriptor.revents & (POLLIN | POLLHUP | POLLERR))) {
                while (true) {
                    const auto count = ::read(pipe_fds[0], buffer, sizeof(buffer));
                    if (count > 0) {
                        const auto amount = static_cast<std::size_t>(count);
                        const auto remaining = config_.max_output_bytes -
                            std::min(config_.max_output_bytes, result.output.size());
                        const auto accepted = std::min(amount, remaining);
                        result.output.append(buffer, accepted);
                        if (accepted != amount && !terminated) {
                            result.status = Status::OutputLimitExceeded;
                            terminated = true;
                            (void)::kill(-child, SIGKILL);
                            (void)::kill(child, SIGKILL);
                        }
                    } else if (count == 0) {
                        pipe_open = false;
                        break;
                    } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        break;
                    } else if (errno == EINTR) {
                        continue;
                    } else {
                        pipe_open = false;
                        break;
                    }
                }
            }

            if (!child_exited) {
                const auto waited = ::waitpid(child, &wait_status, WNOHANG);
                if (waited == child) {
                    child_exited = true;
                } else if (waited < 0 && errno != EINTR) {
                    child_exited = true;
                    wait_failed = true;
                    if (!terminated) {
                        result.status = Status::LaunchFailed;
                        result.error = std::string("waitpid failed: ") + std::strerror(errno);
                    }
                }
            }
        }
        ::close(pipe_fds[0]);

        if (terminated) {
            (void)::waitpid(child, &wait_status, 0);
            return finish();
        }
        if (wait_failed) {
            return finish();
        }
        std::uint64_t final_workspace_bytes = 0;
        if (!measure_workspace_bytes(workdir, config_.max_workspace_bytes,
                                     final_workspace_bytes)) {
            result.status = Status::WorkspaceLimitExceeded;
            result.error = "aggregate workspace disk budget exceeded or could not be verified";
            return finish();
        }
        if (WIFEXITED(wait_status)) {
            result.status = Status::Exited;
            result.exit_code = WEXITSTATUS(wait_status);
            if (result.exit_code == 124) {
                result.status = Status::SandboxUnavailable;
                result.error = "Landlock could not be applied; execution was blocked";
            } else if (result.exit_code == 125) {
                result.error = "child setup failed; working directory or a required resource limit was unavailable";
            } else if (result.exit_code == 126 || result.exit_code == 127) {
                result.error = "execve failed; executable could not be started";
            }
        } else if (WIFSIGNALED(wait_status)) {
            result.status = Status::Exited;
            result.signal_number = WTERMSIG(wait_status);
        } else {
            result.status = Status::LaunchFailed;
            result.error = "child process ended in an unexpected state";
        }
        return finish();
    } catch (const std::exception& exception) {
        result.status = Status::InvalidRequest;
        result.error = exception.what();
        return finish();
    } catch (...) {
        result.status = Status::LaunchFailed;
        result.error = "unexpected process executor failure";
        return finish();
    }
#endif
}

} // namespace automindai
