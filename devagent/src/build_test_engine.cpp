#include "automindai/build_test_engine.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <csignal>
#include <fstream>
#include <utility>
#include <limits>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>

#if defined(__linux__)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automindai {
namespace {

std::atomic<std::uint64_t> next_run_id{1};
std::mutex build_test_mutex;

bool path_is_within(const std::filesystem::path& child,
                    const std::filesystem::path& parent) {
    auto child_it = child.begin();
    for (auto parent_it = parent.begin(); parent_it != parent.end();
         ++parent_it, ++child_it) {
        if (child_it == child.end() || *child_it != *parent_it) return false;
    }
    return true;
}

bool safe_relative_path(const std::filesystem::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name() ||
        path.has_root_directory()) return false;
    for (const auto& component : path) {
        if (component == "." || component == ".." || component.empty()) return false;
    }
    return path.lexically_normal() == path;
}

bool valid_run_id(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    return std::all_of(value.begin(), value.end(), [](const unsigned char c) {
        return std::isalnum(c) != 0 || c == '-' || c == '_';
    });
}

std::string generated_run_id() {
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return "build-" + std::to_string(ticks) + "-" +
           std::to_string(next_run_id.fetch_add(1));
}

bool directory_size(const std::filesystem::path& root,
                    const std::uint64_t limit,
                    std::uint64_t& total) {
    total = 0;
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(
        root, std::filesystem::directory_options::none, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error) return false;
    std::size_t entries = 0;
    for (; it != end; it.increment(error)) {
        if (error || ++entries > 10000) return false;
        const auto status = it->symlink_status(error);
        if (error) return false;
        if (std::filesystem::is_symlink(status)) return false;
        if (!std::filesystem::is_regular_file(status)) continue;
        const auto bytes = it->file_size(error);
        if (error || bytes > limit - std::min(limit, total)) return false;
        total += bytes;
        if (total > limit) return false;
    }
    return !error;
}

bool copy_project(const std::filesystem::path& source,
                  const std::filesystem::path& destination,
                  const std::uint64_t limit,
                  std::uint64_t& copied_bytes,
                  std::string& error) {
    copied_bytes = 0;
    std::error_code fs_error;
    std::filesystem::create_directories(destination, fs_error);
    if (fs_error) {
        error = "Cannot create isolated project copy: " + fs_error.message();
        return false;
    }

    std::filesystem::recursive_directory_iterator it(
        source, std::filesystem::directory_options::none, fs_error);
    const std::filesystem::recursive_directory_iterator end;
    if (fs_error) {
        error = "Cannot enumerate source project: " + fs_error.message();
        return false;
    }
    std::size_t entries = 0;
    for (; it != end; it.increment(fs_error)) {
        if (fs_error || ++entries > 10000) {
            error = "Source project enumeration failed or exceeded 10000 entries";
            return false;
        }
        const auto status = it->symlink_status(fs_error);
        if (fs_error || std::filesystem::is_symlink(status)) {
            error = "Source project contains a symlink or an unreadable entry";
            return false;
        }
        const auto relative = std::filesystem::relative(it->path(), source, fs_error);
        if (fs_error || !safe_relative_path(relative)) {
            error = "Source project contains an unsafe relative path";
            return false;
        }
        if (relative.begin()->string() == ".git") {
            if (std::filesystem::is_directory(status)) it.disable_recursion_pending();
            continue;
        }
        const auto target = destination / relative;
        if (std::filesystem::is_directory(status)) {
            std::filesystem::create_directories(target, fs_error);
            if (fs_error) {
                error = "Cannot copy project directory: " + fs_error.message();
                return false;
            }
        } else if (std::filesystem::is_regular_file(status)) {
            const auto bytes = it->file_size(fs_error);
            if (fs_error || bytes > limit - std::min(limit, copied_bytes)) {
                error = "Source project exceeds the configured workspace budget";
                return false;
            }
            copied_bytes += bytes;
            std::filesystem::create_directories(target.parent_path(), fs_error);
            if (fs_error) {
                error = "Cannot create copied project parent directory";
                return false;
            }
            std::filesystem::copy_file(
                it->path(), target, std::filesystem::copy_options::none, fs_error);
            if (fs_error) {
                error = "Cannot copy project file: " + fs_error.message();
                return false;
            }
        } else {
            error = "Source project contains a special file";
            return false;
        }
    }
    return !fs_error;
}

bool valid_source_file(const std::filesystem::path& project,
                       const std::filesystem::path& relative,
                       std::string& error) {
    if (!safe_relative_path(relative)) {
        error = "Source file path must be a safe relative path";
        return false;
    }
    std::error_code fs_error;
    const auto candidate = project / relative;
    const auto status = std::filesystem::symlink_status(candidate, fs_error);
    if (fs_error || std::filesystem::is_symlink(status) ||
        !std::filesystem::is_regular_file(status)) {
        error = "Source file is missing, is a symlink, or is not a regular file";
        return false;
    }
    const auto canonical_project = std::filesystem::canonical(project, fs_error);
    if (fs_error) {
        error = "Cannot canonicalize copied project";
        return false;
    }
    const auto canonical_source = std::filesystem::canonical(candidate, fs_error);
    if (fs_error || !path_is_within(canonical_source, canonical_project)) {
        error = "Source file escaped the copied project";
        return false;
    }
    return true;
}

bool available_memory_at_least(const std::uint64_t required_bytes) {
    std::ifstream input("/proc/meminfo");
    if (!input) return false;
    std::string key;
    std::uint64_t value = 0;
    std::string unit;
    while (input >> key >> value >> unit) {
        if (key == "MemAvailable:") {
            if (value > std::numeric_limits<std::uint64_t>::max() / 1024ULL) return false;
            return value * 1024ULL >= required_bytes;
        }
    }
    return false;
}

std::string fingerprint_project(const std::filesystem::path& project) {
    // FNV-1a is a traceability fingerprint, not a cryptographic signature.
    std::vector<std::filesystem::path> files;
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(
        project, std::filesystem::directory_options::none, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error) return {};
    for (; it != end; it.increment(error)) {
        if (error || files.size() >= 10000) return {};
        const auto status = it->symlink_status(error);
        if (error || std::filesystem::is_symlink(status)) return {};
        const auto relative = std::filesystem::relative(it->path(), project, error);
        if (error) return {};
        if (!relative.empty() && relative.begin()->string() == ".git") {
            if (std::filesystem::is_directory(status)) it.disable_recursion_pending();
            continue;
        }
        if (std::filesystem::is_regular_file(status)) {
            files.push_back(relative);
        }
    }
    std::sort(files.begin(), files.end());
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto& relative : files) {
        const auto name = relative.generic_string();
        for (const unsigned char byte : name) {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
        std::ifstream input(project / relative, std::ios::binary);
        char buffer[8192];
        while (input) {
            input.read(buffer, sizeof(buffer));
            const auto count = input.gcount();
            for (std::streamsize index = 0; index < count; ++index) {
                hash ^= static_cast<unsigned char>(buffer[index]);
                hash *= 1099511628211ULL;
            }
        }
        if (!input.eof()) return {};
    }
    std::ostringstream result;
    result << std::hex << hash;
    return result.str();
}

bool is_resource_failure(const RestrictedProcessExecutor::Result& result) {
    using Status = RestrictedProcessExecutor::Status;
    bool signal_resource_failure = false;
#ifdef SIGXCPU
    signal_resource_failure = signal_resource_failure ||
        result.signal_number == SIGXCPU;
#endif
#ifdef SIGXFSZ
    signal_resource_failure = signal_resource_failure ||
        result.signal_number == SIGXFSZ;
#endif
#ifdef SIGKILL
    signal_resource_failure = signal_resource_failure ||
        result.signal_number == SIGKILL;
#endif
    return result.status == Status::TimedOut ||
           result.status == Status::OutputLimitExceeded ||
           result.status == Status::WorkspaceLimitExceeded ||
           result.status == Status::Cancelled ||
           signal_resource_failure;
}

bool is_sandbox_failure(const RestrictedProcessExecutor::Result& result) {
    using Status = RestrictedProcessExecutor::Status;
    return result.status == Status::SandboxUnavailable ||
           result.status == Status::UnsupportedPlatform ||
           (result.status == Status::Exited && result.exit_code == 125);
}

const char* status_name(const BuildTestStatus status) {
    switch (status) {
    case BuildTestStatus::ReviewRequired: return "review_required";
    case BuildTestStatus::BuildFailed: return "build_failed";
    case BuildTestStatus::TestFailed: return "test_failed";
    case BuildTestStatus::ResourceLimitExceeded: return "resource_limit_exceeded";
    case BuildTestStatus::SandboxUnavailable: return "sandbox_unavailable";
    case BuildTestStatus::InvalidRequest: return "invalid_request";
    case BuildTestStatus::InternalError: return "internal_error";
    }
    return "unknown";
}

bool write_private_file(const std::filesystem::path& path,
                        const std::string& contents) {
#if defined(__linux__)
    // The test payload runs in this directory and can create symlinks or
    // hard links. Create evidence files atomically without following or
    // replacing any path that the payload may have planted.
    const int fd = ::open(path.c_str(),
                          O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                          0600);
    if (fd < 0) return false;
    struct stat status {};
    if (::fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) ||
        ::fchmod(fd, 0600) != 0) {
        (void)::close(fd);
        return false;
    }
    std::size_t written = 0;
    while (written < contents.size()) {
        const auto count = ::write(fd, contents.data() + written,
                                   contents.size() - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            (void)::close(fd);
            return false;
        }
        written += static_cast<std::size_t>(count);
    }
    return ::close(fd) == 0;
#else
    (void)path;
    (void)contents;
    return false;
#endif
}

} // namespace

BuildTestEngine::BuildTestEngine(AdaptiveWorkspace& workspace,
                                 BuildTestEngineConfig config)
    : workspace_(workspace), config_(std::move(config)) {
    if (config_.compiler.empty() || config_.compiler_executables.empty() ||
        config_.memory_limit_bytes == 0 || config_.file_size_limit_bytes == 0 ||
        config_.workspace_limit_bytes == 0 || config_.cpu_time_limit_seconds == 0 ||
        config_.max_processes == 0 || config_.wall_timeout <= std::chrono::milliseconds::zero() ||
        config_.max_output_bytes == 0) {
        throw std::invalid_argument("BuildTestEngine resource limits and compiler allowlist must be configured");
    }
}

BuildTestResult BuildTestEngine::run(const BuildTestRequest& request) const {
    BuildTestResult result;
    if (!safe_relative_path(request.project_directory) ||
        request.source_files.empty() || request.source_files.size() > 64 ||
        (!request.run_id.empty() && !valid_run_id(request.run_id))) {
        result.status = BuildTestStatus::InvalidRequest;
        result.error = "Project path, source list, or run identifier is invalid";
        return result;
    }
    std::unique_lock<std::mutex> build_lock(build_test_mutex, std::try_to_lock);
    if (!build_lock.owns_lock()) {
        result.status = BuildTestStatus::ResourceLimitExceeded;
        result.error = "Another Build/Test Engine run is active; parallel builds are disabled";
        return result;
    }

#if !defined(__linux__)
    result.status = BuildTestStatus::SandboxUnavailable;
    result.error = "Build/Test Engine currently requires Linux Landlock isolation";
    return result;
#else
    try {
        const auto in_progress = std::filesystem::canonical(
            workspace_.in_progress_directory());
        const auto requested_project = in_progress / request.project_directory;
        std::error_code project_status_error;
        const auto requested_status = std::filesystem::symlink_status(
            requested_project, project_status_error);
        if (project_status_error || std::filesystem::is_symlink(requested_status)) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Project directory itself cannot be a symlink";
            return result;
        }
        const auto source_project = std::filesystem::canonical(
            requested_project, project_status_error);
        if (project_status_error || !path_is_within(source_project, in_progress) ||
            !std::filesystem::is_directory(source_project)) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Project directory must exist inside sandbox/in-progress";
            return result;
        }

        for (const auto& source : request.source_files) {
            if (!valid_source_file(source_project, source, result.error)) {
                result.status = BuildTestStatus::InvalidRequest;
                return result;
            }
        }

        // Validate request-owned paths before the workspace-wide scan. The
        // latter intentionally rejects every symlink in the workspace;
        // checking the requested source and run parent first preserves a
        // precise InvalidRequest result without weakening the global scan.
        const auto requested_run_parent = in_progress / "build-test-runs";
        std::error_code run_parent_preflight_error;
        const auto run_parent_preflight_status = std::filesystem::symlink_status(
            requested_run_parent, run_parent_preflight_error);
        if (run_parent_preflight_error &&
            run_parent_preflight_error != std::errc::no_such_file_or_directory) {
            result.status = BuildTestStatus::InternalError;
            result.error = "Cannot inspect build/test run parent: " +
                           run_parent_preflight_error.message();
            return result;
        }
        if (!run_parent_preflight_error &&
            std::filesystem::exists(run_parent_preflight_status) &&
            (std::filesystem::is_symlink(run_parent_preflight_status) ||
             !std::filesystem::is_directory(run_parent_preflight_status))) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Build/Test run parent must be a real directory, not a symlink or file";
            return result;
        }
        const auto workspace_status = workspace_.refresh();

        if (config_.memory_limit_bytes >
                std::numeric_limits<std::uint64_t>::max() -
                    config_.minimum_available_memory_bytes ||
            !available_memory_at_least(config_.memory_limit_bytes +
                                       config_.minimum_available_memory_bytes)) {
            result.status = BuildTestStatus::ResourceLimitExceeded;
            result.error = "Insufficient MemAvailable for the configured process memory limit and host reserve";
            return result;
        }

        if (workspace_status.remaining_budget_bytes < config_.workspace_limit_bytes ||
            !workspace_.can_allocate(config_.workspace_limit_bytes)) {
            result.status = BuildTestStatus::ResourceLimitExceeded;
            result.error = "Adaptive workspace cannot reserve the configured build disk budget";
            return result;
        }

        result.run_id = request.run_id.empty() ? generated_run_id() : request.run_id;
        const auto run_parent = in_progress / "build-test-runs";
        std::error_code fs_error;
        const auto parent_status = std::filesystem::symlink_status(run_parent, fs_error);
        if (fs_error && fs_error != std::errc::no_such_file_or_directory) {
            result.status = BuildTestStatus::InternalError;
            result.error = "Cannot inspect build/test run parent: " + fs_error.message();
            return result;
        }
        if (!fs_error && std::filesystem::exists(parent_status) &&
            (std::filesystem::is_symlink(parent_status) ||
             !std::filesystem::is_directory(parent_status))) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Build/Test run parent must be a real directory, not a symlink or file";
            return result;
        }
        fs_error.clear();
        std::filesystem::create_directories(run_parent, fs_error);
        if (fs_error) {
            result.status = BuildTestStatus::InternalError;
            result.error = "Cannot create build/test run directory: " + fs_error.message();
            return result;
        }
        const auto canonical_run_parent = std::filesystem::canonical(run_parent, fs_error);
        if (fs_error || !std::filesystem::is_directory(canonical_run_parent) ||
            !path_is_within(canonical_run_parent, in_progress)) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Build/Test run parent resolved outside the in-progress workspace";
            return result;
        }
        const auto run_directory = canonical_run_parent / result.run_id;
        if (std::filesystem::exists(run_directory, fs_error) || fs_error) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Build/Test run directory already exists or cannot be inspected";
            return result;
        }
        fs_error.clear();
        std::filesystem::create_directory(run_directory, fs_error);
        if (fs_error) {
            result.status = BuildTestStatus::InternalError;
            result.error = "Cannot create isolated run directory: " + fs_error.message();
            return result;
        }
        const auto canonical_run_directory = std::filesystem::canonical(run_directory, fs_error);
        if (fs_error || canonical_run_directory != run_directory ||
            !path_is_within(canonical_run_directory, canonical_run_parent)) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Isolated run directory did not remain inside its verified parent";
            return result;
        }

        const auto source_fingerprint_before = fingerprint_project(source_project);
        const auto copied_project = run_directory / "project";
        std::uint64_t copied_bytes = 0;
        if (source_fingerprint_before.empty()) {
            result.status = BuildTestStatus::InvalidRequest;
            result.error = "Cannot fingerprint the source project before snapshotting";
        } else if (!copy_project(source_project, copied_project,
                                 config_.workspace_limit_bytes, copied_bytes, result.error)) {
            result.status = result.error.find("exceeds") != std::string::npos
                ? BuildTestStatus::ResourceLimitExceeded
                : BuildTestStatus::InvalidRequest;
            // Keep the failed copy in rejected storage for diagnosis.
        } else {
            std::vector<std::filesystem::path> sorted_sources = request.source_files;
            std::sort(sorted_sources.begin(), sorted_sources.end());
            result.source_fingerprint = fingerprint_project(copied_project);
            const auto source_fingerprint_after = fingerprint_project(source_project);
            if (result.source_fingerprint.empty() ||
                source_fingerprint_before != source_fingerprint_after ||
                source_fingerprint_before != result.source_fingerprint) {
                result.status = BuildTestStatus::InvalidRequest;
                result.error = "Source project changed while its isolated snapshot was being created";
            } else {
                const auto build_directory = run_directory / ".automindai-build";
                std::filesystem::create_directories(build_directory, fs_error);
                if (fs_error) {
                    result.status = BuildTestStatus::InternalError;
                    result.error = "Cannot create build output directory";
                } else {
                    std::uint64_t copied_and_build_bytes = 0;
                    if (!directory_size(run_directory, config_.workspace_limit_bytes,
                                        copied_and_build_bytes)) {
                        result.status = BuildTestStatus::ResourceLimitExceeded;
                        result.error = "Copied source exceeds the aggregate build disk budget";
                    } else {
                        RestrictedProcessExecutor::Config executor_config;
                        executor_config.sandbox_root = in_progress;
                        executor_config.allowed_executables = config_.compiler_executables;
                        executor_config.allowed_executables.push_back(config_.compiler);
                        executor_config.allowed_environment_keys = {"PATH", "LC_ALL", "LANG", "TMPDIR"};
                        executor_config.timeout = config_.wall_timeout;
                        executor_config.max_output_bytes = config_.max_output_bytes;
                        executor_config.memory_limit_bytes = config_.memory_limit_bytes;
                        executor_config.file_size_limit_bytes = config_.file_size_limit_bytes;
                        executor_config.max_workspace_bytes = config_.workspace_limit_bytes;
                        executor_config.cpu_time_limit_seconds = config_.cpu_time_limit_seconds;
                        executor_config.max_processes = config_.max_processes;

                        RestrictedProcessExecutor compiler(executor_config);
                        RestrictedProcessExecutor::Request build_request;
                        build_request.executable = config_.compiler;
                        build_request.working_directory = run_directory;
                        build_request.cancellation_requested = request.cancellation_requested;
                        build_request.environment = {
                            {"PATH", "/usr/bin:/bin"},
                            {"LC_ALL", "C"},
                            {"LANG", "C"},
                            {"TMPDIR", ".automindai-build"}
                        };
                        build_request.arguments = {
                            "-std=c++20", "-O0", "-g0", "-Wall", "-Wextra",
                            "-Wpedantic", "-Werror", "-Iproject"
                        };
                        for (const auto& source : sorted_sources) {
                            build_request.arguments.push_back(
                                (std::filesystem::path("project") / source).generic_string());
                        }
                        build_request.arguments.push_back("-o");
                        build_request.arguments.push_back(".automindai-build/test_runner");
                        result.build = compiler.run(build_request);

                        if (result.build.status != RestrictedProcessExecutor::Status::Exited ||
                            result.build.exit_code != 0) {
                            if (is_resource_failure(result.build)) {
                                result.status = BuildTestStatus::ResourceLimitExceeded;
                            } else if (is_sandbox_failure(result.build)) {
                                result.status = BuildTestStatus::SandboxUnavailable;
                            } else {
                                result.status = BuildTestStatus::BuildFailed;
                            }
                            result.error = result.build.error.empty()
                                ? "C++ build failed with exit code " +
                                  std::to_string(result.build.exit_code)
                                : result.build.error;
                        } else {
                            const auto test_runner =
                                run_directory / ".automindai-build/test_runner";
                            // Do not carry the compiler/linker allowlist into
                            // the untrusted test phase. The test may execute
                            // only its own binary; its ELF interpreter is
                            // granted separately by RestrictedProcessExecutor.
                            executor_config.allowed_executables.clear();
                            executor_config.allowed_executables.push_back(test_runner);
                            executor_config.allow_process_creation = false;
                            RestrictedProcessExecutor test_executor(executor_config);
                            RestrictedProcessExecutor::Request test_request;
                            test_request.executable = test_runner;
                            test_request.working_directory = run_directory;
                            test_request.cancellation_requested = request.cancellation_requested;
                            test_request.environment = {
                                {"PATH", "/usr/bin:/bin"},
                                {"LC_ALL", "C"},
                                {"LANG", "C"},
                                {"TMPDIR", ".automindai-build"}
                            };
                            result.test = test_executor.run(test_request);
                            if (result.test.status != RestrictedProcessExecutor::Status::Exited ||
                                result.test.exit_code != 0) {
                                if (is_resource_failure(result.test)) {
                                    result.status = BuildTestStatus::ResourceLimitExceeded;
                                } else if (is_sandbox_failure(result.test)) {
                                    result.status = BuildTestStatus::SandboxUnavailable;
                                } else {
                                    result.status = BuildTestStatus::TestFailed;
                                }
                                result.error = result.test.error.empty()
                                    ? "Test executable failed with exit code " +
                                      std::to_string(result.test.exit_code)
                                    : result.test.error;
                            } else {
                                result.status = BuildTestStatus::ReviewRequired;
                            }
                        }
                    }
                }
            }
        }

        if (!write_private_file(run_directory / "build-output.log", result.build.output) ||
            !write_private_file(run_directory / "test-output.log", result.test.output)) {
            result.status = BuildTestStatus::InternalError;
            result.error += (result.error.empty() ? "" : "; ");
            result.error += "Cannot persist bounded build/test output logs";
        }

        std::uint64_t retained_bytes = 0;
        if (!directory_size(run_directory, config_.workspace_limit_bytes, retained_bytes)) {
            result.status = BuildTestStatus::ResourceLimitExceeded;
            result.error += (result.error.empty() ? "" : "; ");
            result.error += "Retained run artifacts exceed the aggregate workspace budget";
        }

        const auto manifest = run_directory / "build-test-result.txt";
        std::ostringstream manifest_contents;
        manifest_contents << "format=1\n"
                          << "run_id=" << result.run_id << '\n'
                          << "source_fingerprint_fnv1a64=" << result.source_fingerprint << '\n'
                          << "status=" << status_name(result.status) << '\n'
                          << "build_exit_code=" << result.build.exit_code << '\n'
                          << "build_signal=" << result.build.signal_number << '\n'
                          << "test_exit_code=" << result.test.exit_code << '\n'
                          << "test_signal=" << result.test.signal_number << '\n'
                          << "memory_limit_bytes_per_process=" << config_.memory_limit_bytes << '\n'
                          << "file_size_limit_bytes=" << config_.file_size_limit_bytes << '\n'
                          << "workspace_limit_bytes=" << config_.workspace_limit_bytes << '\n'
                          << "cpu_time_limit_seconds_per_process=" << config_.cpu_time_limit_seconds << '\n'
                          << "single_cpu_affinity=true\n"
                          << "wall_timeout_ms_per_phase=" << config_.wall_timeout.count() << '\n'
                          << "max_processes_per_uid=" << config_.max_processes << '\n';
        if (!write_private_file(manifest, manifest_contents.str())) {
            result.status = BuildTestStatus::InternalError;
            result.error += (result.error.empty() ? "" : "; ");
            result.error += "Cannot persist Build/Test result manifest";
        }

        const bool passed = result.status == BuildTestStatus::ReviewRequired;
        const auto destination_root = passed
            ? workspace_.review_directory() : workspace_.rejected_directory();
        const auto destination = destination_root / result.run_id;
        std::filesystem::rename(run_directory, destination, fs_error);
        if (fs_error) {
            result.status = BuildTestStatus::InternalError;
            result.error += (result.error.empty() ? "" : "; ");
            result.error += "Cannot route run artifact to review/rejected storage: " +
                            fs_error.message();
            result.retained_directory = run_directory;
        } else {
            result.retained_directory = destination;
        }
        return result;
    } catch (const std::exception& exception) {
        result.status = BuildTestStatus::InternalError;
        result.error = exception.what();
        return result;
    } catch (...) {
        result.status = BuildTestStatus::InternalError;
        result.error = "Unexpected Build/Test Engine failure";
        return result;
    }
#endif
}

} // namespace automindai
