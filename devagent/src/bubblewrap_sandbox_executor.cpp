#include "automindai/bubblewrap_sandbox_executor.hpp"

#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <utility>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace automindai {
#if defined(__linux__)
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

bool reserved_environment_key(const std::string& key) {
    return key == "PATH" || key == "HOME" || key == "TMPDIR" ||
           key == "BASH_ENV" || key == "ENV" || key == "IFS" ||
           key == "GLIBC_TUNABLES" || key == "GCONV_PATH" ||
           key == "LOCPATH" || key.rfind("LD_", 0) == 0;
}

BubblewrapSandboxExecutor::Status map_status(
    const RestrictedProcessExecutor::Status status) {
    using ProcessStatus = RestrictedProcessExecutor::Status;
    using SandboxStatus = BubblewrapSandboxExecutor::Status;
    switch (status) {
    case ProcessStatus::Exited: return SandboxStatus::Completed;
    case ProcessStatus::TimedOut: return SandboxStatus::TimedOut;
    case ProcessStatus::OutputLimitExceeded: return SandboxStatus::OutputLimitExceeded;
    case ProcessStatus::WorkspaceLimitExceeded: return SandboxStatus::WorkspaceLimitExceeded;
    case ProcessStatus::LaunchFailed: return SandboxStatus::LaunchFailed;
    case ProcessStatus::InvalidRequest: return SandboxStatus::InvalidRequest;
    case ProcessStatus::SandboxUnavailable: return SandboxStatus::SandboxUnavailable;
    case ProcessStatus::UnsupportedPlatform: return SandboxStatus::UnsupportedPlatform;
    case ProcessStatus::Cancelled: return SandboxStatus::Cancelled;
    }
    return SandboxStatus::LaunchFailed;
}

} // namespace
#endif

BubblewrapSandboxExecutor::BubblewrapSandboxExecutor(Config config)
    : config_(std::move(config)) {
    if (config_.timeout <= std::chrono::milliseconds::zero() ||
        config_.max_output_bytes == 0 ||
        config_.max_output_bytes > 64U * 1024U * 1024U ||
        config_.memory_limit_bytes == 0 || config_.file_size_limit_bytes == 0 ||
        config_.max_workspace_bytes == 0 ||
        config_.cpu_time_limit_seconds == 0 || config_.max_processes == 0) {
        throw std::invalid_argument("invalid Bubblewrap resource limits");
    }
}

BubblewrapSandboxExecutor::Result BubblewrapSandboxExecutor::run(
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
    result.error = "Bubblewrap sandbox execution is supported only on Linux";
    return finish();
#else
    try {
        if (config_.sandbox_root.empty() || config_.bubblewrap_executable.empty() ||
            request.executable.empty() || request.working_directory.empty() ||
            request.arguments.size() > 256) {
            result.status = Status::InvalidRequest;
            result.error = "sandbox root, Bubblewrap, executable, working directory and at most 256 arguments are required";
            return finish();
        }

        const auto root = std::filesystem::canonical(config_.sandbox_root);
        const auto workspace = std::filesystem::canonical(request.working_directory);
        const auto executable = std::filesystem::canonical(request.executable);
        const auto runtime_root = std::filesystem::canonical("/usr");

        if (!std::filesystem::is_directory(root) ||
            !std::filesystem::is_directory(workspace) ||
            !path_is_within(workspace, root)) {
            result.status = Status::InvalidRequest;
            result.error = "working directory must be inside sandbox_root";
            return finish();
        }
        if (!std::filesystem::is_regular_file(executable) ||
            !path_is_within(executable, runtime_root)) {
            result.status = Status::InvalidRequest;
            result.error = "target executable must be a regular file beneath /usr";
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
            result.error = "target executable is not in the configured allowlist";
            return finish();
        }

        std::set<std::string> allowed_environment(
            config_.allowed_environment_keys.begin(),
            config_.allowed_environment_keys.end());
        std::vector<std::string> arguments{
            "--die-with-parent",
            "--new-session",
            "--unshare-user",
            "--unshare-pid",
            "--unshare-net",
            "--unshare-ipc",
            "--unshare-uts",
            "--ro-bind", "/usr", "/usr",
            "--symlink", "/usr/bin", "/bin",
            "--dir", "/lib",
            "--ro-bind-try", "/lib", "/lib",
            "--dir", "/lib64",
            "--ro-bind-try", "/lib64", "/lib64",
            "--dir", "/etc",
            "--ro-bind-try", "/etc/ld.so.cache", "/etc/ld.so.cache",
            "--proc", "/proc",
            "--dev", "/dev",
            "--dir", "/tmp",
            "--tmpfs", "/tmp",
            "--dir", "/workspace",
            "--bind", workspace.string(), "/workspace",
            "--chdir", "/workspace",
            "--clearenv",
            "--setenv", "PATH", "/usr/bin:/bin",
            "--setenv", "HOME", "/tmp",
            "--setenv", "TMPDIR", "/tmp"
        };

        std::size_t argument_bytes = 0;
        for (const auto& argument : request.arguments) {
            if (contains_nul(argument) || argument.size() > 65536 ||
                argument_bytes > 262144 -
                    std::min<std::size_t>(argument.size() + 1, 262144)) {
                result.status = Status::InvalidRequest;
                result.error = "arguments contain NUL or exceed the 256 KiB limit";
                return finish();
            }
            argument_bytes += argument.size() + 1;
        }

        if (request.environment.size() > 16) {
            result.status = Status::InvalidRequest;
            result.error = "environment contains more than 16 entries";
            return finish();
        }
        std::size_t environment_bytes = 0;
        for (const auto& [key, value] : request.environment) {
            if (key.empty() || key.size() > 128 || value.size() > 4096 ||
                key.find('=') != std::string::npos || contains_nul(key) ||
                contains_nul(value) || reserved_environment_key(key) ||
                allowed_environment.find(key) == allowed_environment.end() ||
                environment_bytes > 16384 - std::min<std::size_t>(
                    key.size() + value.size() + 2, 16384)) {
                result.status = Status::InvalidRequest;
                result.error = "environment contains a disallowed key or exceeds the 16 KiB limit";
                return finish();
            }
            environment_bytes += key.size() + value.size() + 2;
            arguments.insert(arguments.end(), {"--setenv", key, value});
        }

        if (arguments.size() + request.arguments.size() + 2U > 256) {
            result.status = Status::InvalidRequest;
            result.error = "Bubblewrap argument vector exceeds the process executor limit";
            return finish();
        }

        arguments.push_back("--");
        arguments.push_back(executable.string());
        arguments.insert(arguments.end(), request.arguments.begin(),
                         request.arguments.end());

        if (!std::filesystem::exists(config_.bubblewrap_executable) ||
            !std::filesystem::is_regular_file(config_.bubblewrap_executable)) {
            result.status = Status::SandboxUnavailable;
            result.error = "Bubblewrap executable is unavailable or not a regular file";
            return finish();
        }
        const auto bwrap = std::filesystem::canonical(config_.bubblewrap_executable);
        if (::access(bwrap.c_str(), X_OK) != 0) {
            result.status = Status::SandboxUnavailable;
            result.error = "Bubblewrap executable is not executable";
            return finish();
        }

        RestrictedProcessExecutor::Config process_config;
        process_config.sandbox_root = root;
        process_config.allowed_executables = {bwrap};
        process_config.timeout = config_.timeout;
        process_config.max_output_bytes = config_.max_output_bytes;
        process_config.memory_limit_bytes = config_.memory_limit_bytes;
        process_config.file_size_limit_bytes = config_.file_size_limit_bytes;
        process_config.max_workspace_bytes = config_.max_workspace_bytes;
        process_config.allow_unix_socketpair = true;
        process_config.cpu_time_limit_seconds = config_.cpu_time_limit_seconds;
        process_config.max_processes = config_.max_processes;

        RestrictedProcessExecutor process_executor(std::move(process_config));
        RestrictedProcessExecutor::Request process_request;
        process_request.executable = bwrap;
        process_request.arguments = std::move(arguments);
        process_request.working_directory = workspace;
        process_request.cancellation_requested = request.cancellation_requested;

        auto process_result = process_executor.run(process_request);
        result.status = map_status(process_result.status);
        result.exit_code = process_result.exit_code;
        result.signal_number = process_result.signal_number;
        result.output = std::move(process_result.output);
        result.error = std::move(process_result.error);
        result.elapsed = process_result.elapsed;
        if (result.status == Status::Completed && result.exit_code != 0 &&
            result.error.empty()) {
            result.error = "Bubblewrap or the sandboxed process exited unsuccessfully";
        }
        return result;
    } catch (const std::filesystem::filesystem_error& exception) {
        result.status = Status::InvalidRequest;
        result.error = exception.what();
        return finish();
    } catch (const std::exception& exception) {
        result.status = Status::LaunchFailed;
        result.error = exception.what();
        return finish();
    } catch (...) {
        result.status = Status::LaunchFailed;
        result.error = "unexpected Bubblewrap sandbox failure";
        return finish();
    }
#endif
}

} // namespace automindai
