#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace automindai {

// Executes explicitly allowlisted native ELF binaries without invoking a shell.
// Linux requires Landlock: only the working directory is writable, /usr and
// /etc are read-only, and other filesystem content access is denied. This is
// a filesystem boundary, not a complete OS sandbox or a network namespace.
class RestrictedProcessExecutor {
public:
    struct Request {
        std::filesystem::path executable;
        std::vector<std::string> arguments;
        std::filesystem::path working_directory;
        std::map<std::string, std::string> environment;
        std::function<bool()> cancellation_requested;
    };

    struct Config {
        std::filesystem::path sandbox_root;
        std::vector<std::filesystem::path> allowed_executables;
        std::vector<std::string> allowed_environment_keys;
        std::chrono::milliseconds timeout{30000}; // Wall-clock limit for this process group.
        std::size_t max_output_bytes{1024 * 1024};
        std::uint64_t memory_limit_bytes{512ULL * 1024ULL * 1024ULL}; // RLIMIT_AS per process.
        std::uint64_t file_size_limit_bytes{16ULL * 1024ULL * 1024ULL}; // RLIMIT_FSIZE per file.
        // Aggregate regular-file bytes below the working directory. Checked
        // periodically while running and once again before returning; this is
        // a monitored budget, not a filesystem quota.
        std::uint64_t max_workspace_bytes{256ULL * 1024ULL * 1024ULL};
        std::uint32_t cpu_time_limit_seconds{30}; // RLIMIT_CPU per process.
        std::uint32_t max_processes{16}; // RLIMIT_NPROC for the real UID.
        bool restrict_to_single_cpu{true}; // Pin the process tree to one available CPU.
        bool allow_process_creation{true}; // Set false for test payloads that must not spawn children.
        bool allow_unix_socketpair{false}; // Local IPC only; never permits network socket creation.
    };

    enum class Status {
        Exited,
        TimedOut,
        OutputLimitExceeded,
        WorkspaceLimitExceeded,
        LaunchFailed,
        InvalidRequest,
        SandboxUnavailable,
        UnsupportedPlatform,
        Cancelled
    };

    struct Result {
        Status status{Status::LaunchFailed};
        int exit_code{-1};
        int signal_number{0};
        std::string output;
        std::string error;
        std::chrono::milliseconds elapsed{0};
    };

    explicit RestrictedProcessExecutor(Config config);

    [[nodiscard]] Result run(const Request& request) const;
    [[nodiscard]] const Config& config() const noexcept { return config_; }

private:
    Config config_;
};

} // namespace automindai
