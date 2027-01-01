#pragma once

#include "automindai/adaptive_workspace.hpp"
#include "automindai/restricted_process_executor.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace automindai {

struct BuildTestEngineConfig {
    std::filesystem::path compiler{"/usr/bin/g++"};
    // Optional immutable toolchain root for the Landlock-less chroot backend.
    std::filesystem::path chroot_toolchain_root;
    std::filesystem::path chroot_scratch_directory;
    std::uint32_t sandbox_uid{62001};
    std::uint32_t sandbox_gid{62001};
    // Exact compiler/linker executables required by the configured compiler.
    // The executor never enables shell execution or searches arbitrary paths.
    std::vector<std::filesystem::path> compiler_executables;
    std::uint64_t memory_limit_bytes{256ULL * 1024ULL * 1024ULL};
    std::uint64_t file_size_limit_bytes{16ULL * 1024ULL * 1024ULL};
    std::uint64_t workspace_limit_bytes{64ULL * 1024ULL * 1024ULL};
    std::uint64_t minimum_available_memory_bytes{128ULL * 1024ULL * 1024ULL};
    std::uint32_t cpu_time_limit_seconds{30};
    std::uint32_t max_processes{16};
    std::chrono::milliseconds wall_timeout{60000};
    std::size_t max_output_bytes{1024ULL * 1024ULL};
};

struct BuildTestRequest {
    // Relative to AdaptiveWorkspace::in_progress_directory().
    std::filesystem::path project_directory;
    // Source files relative to project_directory. At least one is required.
    std::vector<std::filesystem::path> source_files;
    // Optional stable identifier using only letters, digits, '-' and '_'.
    std::string run_id;
    // Runtime cancellation and cooperative pause are forwarded to both sandbox phases.
    std::function<bool()> cancellation_requested;
};

enum class BuildTestStatus {
    ReviewRequired,
    BuildFailed,
    TestFailed,
    ResourceLimitExceeded,
    SandboxUnavailable,
    InvalidRequest,
    InternalError
};

struct BuildTestResult {
    BuildTestStatus status{BuildTestStatus::InternalError};
    std::string sandbox_backend;
    std::string run_id;
    std::string source_fingerprint;
    std::filesystem::path retained_directory;
    RestrictedProcessExecutor::Result build;
    RestrictedProcessExecutor::Result test;
    std::string error;
};

class BuildTestEngine final {
public:
    enum class SandboxBackend { Unavailable, Landlock, ChrootSeccomp };

    BuildTestEngine(AdaptiveWorkspace& workspace, BuildTestEngineConfig config);
    [[nodiscard]] bool available() const noexcept { return backend_ != SandboxBackend::Unavailable; }
    [[nodiscard]] SandboxBackend backend() const noexcept { return backend_; }
    [[nodiscard]] const std::string& unavailable_reason() const noexcept { return unavailable_reason_; }
    [[nodiscard]] std::string backend_name() const;

    // Compiles an isolated copy of the supplied C++ project and runs its
    // test executable. Successful runs are routed to review, never directly
    // to verified storage. Any failed check is routed to rejected storage.
    [[nodiscard]] BuildTestResult run(const BuildTestRequest& request) const;

private:
    AdaptiveWorkspace& workspace_;
    BuildTestEngineConfig config_;
    SandboxBackend backend_{SandboxBackend::Unavailable};
    std::string unavailable_reason_;
};

} // namespace automindai
