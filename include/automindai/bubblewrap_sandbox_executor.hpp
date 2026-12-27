#pragma once

#include "automindai/restricted_process_executor.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace automindai {

// Linux-only Bubblewrap boundary. It fails closed when user/mount namespaces
// cannot be created; it never falls back to the unrestricted executor.
class BubblewrapSandboxExecutor final {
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
        std::filesystem::path bubblewrap_executable{"/usr/bin/bwrap"};
        std::vector<std::filesystem::path> allowed_executables;
        std::vector<std::string> allowed_environment_keys{"LANG", "LC_ALL", "TZ"};
        std::chrono::milliseconds timeout{30000};
        std::size_t max_output_bytes{1024 * 1024};
        std::uint64_t memory_limit_bytes{512ULL * 1024ULL * 1024ULL};
        std::uint64_t file_size_limit_bytes{16ULL * 1024ULL * 1024ULL};
        std::uint64_t max_workspace_bytes{256ULL * 1024ULL * 1024ULL};
        std::uint32_t cpu_time_limit_seconds{30};
        std::uint32_t max_processes{16};
    };

    enum class Status {
        Completed,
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

    explicit BubblewrapSandboxExecutor(Config config);
    [[nodiscard]] Result run(const Request& request) const;
    [[nodiscard]] const Config& config() const noexcept { return config_; }

private:
    Config config_;
};

} // namespace automindai
