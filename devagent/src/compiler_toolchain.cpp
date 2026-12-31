#include "automindai/compiler_toolchain.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <string_view>
#include <system_error>

#if defined(__linux__)
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace automindai {
namespace {

#if defined(__linux__)
constexpr std::size_t kMaxProbeOutput = 4096;
constexpr auto kProbeTimeout = std::chrono::seconds(3);

bool path_is_within(const std::filesystem::path& child,
                    const std::filesystem::path& parent) {
    auto child_it = child.begin();
    for (auto parent_it = parent.begin(); parent_it != parent.end();
         ++parent_it, ++child_it) {
        if (child_it == child.end() || *child_it != *parent_it) return false;
    }
    return true;
}

std::optional<std::string> query_driver(
    const std::filesystem::path& compiler,
    const std::string& argument,
    std::string& error) {
    int descriptors[2]{};
    if (::pipe2(descriptors, O_CLOEXEC) != 0) {
        error = std::string("Cannot create compiler probe pipe: ") + std::strerror(errno);
        return std::nullopt;
    }

    posix_spawn_file_actions_t actions{};
    int action_error = ::posix_spawn_file_actions_init(&actions);
    if (action_error == 0) {
        action_error = ::posix_spawn_file_actions_adddup2(
            &actions, descriptors[1], STDOUT_FILENO);
    }
    if (action_error == 0) {
        action_error = ::posix_spawn_file_actions_addclose(&actions, descriptors[0]);
    }
    if (action_error == 0) {
        action_error = ::posix_spawn_file_actions_addclose(&actions, descriptors[1]);
    }
    if (action_error == 0) {
        action_error = ::posix_spawn_file_actions_addopen(
            &actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    }
    if (action_error != 0) {
        (void)::posix_spawn_file_actions_destroy(&actions);
        (void)::close(descriptors[0]);
        (void)::close(descriptors[1]);
        error = std::string("Cannot configure compiler probe: ") +
                std::strerror(action_error);
        return std::nullopt;
    }

    std::string executable = compiler.string();
    std::string option = argument;
    std::array<char*, 3> argv{
        executable.data(), option.data(), nullptr
    };
    std::array<char*, 4> envp{
        const_cast<char*>("PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"),
        const_cast<char*>("LC_ALL=C"),
        const_cast<char*>("LANG=C"),
        nullptr
    };
    pid_t child = -1;
    const int spawn_error = ::posix_spawn(
        &child, compiler.c_str(), &actions, nullptr, argv.data(), envp.data());
    (void)::posix_spawn_file_actions_destroy(&actions);
    (void)::close(descriptors[1]);
    if (spawn_error != 0) {
        (void)::close(descriptors[0]);
        error = std::string("Cannot start compiler probe: ") + std::strerror(spawn_error);
        return std::nullopt;
    }

    std::string output;
    output.reserve(128);
    bool pipe_eof = false;
    bool child_reaped = false;
    int child_status = 0;
    const auto deadline = std::chrono::steady_clock::now() + kProbeTimeout;
    std::array<char, 512> buffer{};

    while (!pipe_eof || !child_reaped) {
        if (std::chrono::steady_clock::now() >= deadline) {
            (void)::kill(child, SIGKILL);
            while (::waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
            (void)::close(descriptors[0]);
            error = "Compiler helper discovery timed out";
            return std::nullopt;
        }

        pollfd descriptor{};
        descriptor.fd = descriptors[0];
        descriptor.events = POLLIN | POLLHUP;
        const int poll_result = ::poll(&descriptor, 1, 25);
        if (poll_result < 0 && errno != EINTR) {
            const int saved_errno = errno;
            (void)::kill(child, SIGKILL);
            while (::waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
            (void)::close(descriptors[0]);
            error = std::string("Compiler probe polling failed: ") +
                    std::strerror(saved_errno);
            return std::nullopt;
        }
        if (poll_result > 0 && (descriptor.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
            const auto count = ::read(descriptors[0], buffer.data(), buffer.size());
            if (count > 0) {
                output.append(buffer.data(), static_cast<std::size_t>(count));
                if (output.size() > kMaxProbeOutput) {
                    (void)::kill(child, SIGKILL);
                    while (::waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
                    (void)::close(descriptors[0]);
                    error = "Compiler helper discovery output exceeded its limit";
                    return std::nullopt;
                }
            } else if (count == 0) {
                pipe_eof = true;
            } else if (errno != EINTR) {
                const int saved_errno = errno;
                (void)::kill(child, SIGKILL);
                while (::waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
                (void)::close(descriptors[0]);
                error = std::string("Compiler probe read failed: ") +
                        std::strerror(saved_errno);
                return std::nullopt;
            }
        }
        if (!child_reaped) {
            const auto waited = ::waitpid(child, &child_status, WNOHANG);
            if (waited == child) child_reaped = true;
            else if (waited < 0 && errno != EINTR) {
                const int saved_errno = errno;
                (void)::kill(child, SIGKILL);
                (void)::close(descriptors[0]);
                error = std::string("Cannot collect compiler probe: ") +
                        std::strerror(saved_errno);
                return std::nullopt;
            }
        }
    }
    (void)::close(descriptors[0]);

    if (!WIFEXITED(child_status) || WEXITSTATUS(child_status) != 0) {
        error = "Compiler did not resolve the requested helper: " + argument;
        return std::nullopt;
    }
    const auto first = output.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        error = "Compiler returned an empty helper path for " + argument;
        return std::nullopt;
    }
    const auto last = output.find_last_not_of(" \t\r\n");
    output = output.substr(first, last - first + 1U);
    return output;
}

std::optional<std::filesystem::path> resolve_executable(
    const std::string& reported, std::string& error) {
    std::vector<std::filesystem::path> candidates;
    const std::filesystem::path reported_path(reported);
    if (reported_path.is_absolute()) {
        candidates.push_back(reported_path);
    } else {
        // Match BuildTestEngine's fixed child PATH. Never let a service user's
        // ambient PATH select a different assembler or linker at discovery time.
        constexpr std::string_view search_path = "/usr/bin:/bin";
        std::size_t start = 0;
        while (start <= search_path.size()) {
            const auto separator = search_path.find(':', start);
            const auto end = separator == std::string::npos
                ? search_path.size() : separator;
            if (end > start) {
                candidates.emplace_back(
                    std::filesystem::path(search_path.substr(start, end - start)) /
                    reported_path);
            }
            if (separator == std::string::npos) break;
            start = separator + 1U;
        }
    }

    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(candidate, ec) || ec ||
            ::access(candidate.c_str(), X_OK) != 0) continue;
        auto canonical = std::filesystem::canonical(candidate, ec);
        if (ec) continue;
        if (!path_is_within(canonical, "/usr")) continue;
        return canonical;
    }
    error = "Resolved compiler helper is not an executable file beneath /usr: " + reported;
    return std::nullopt;
}
#endif

} // namespace

std::optional<GnuCppToolchain> discover_gnu_cpp_toolchain(
    const std::filesystem::path& compiler, std::string& error) {
    error.clear();
#if defined(__linux__)
    if (compiler.empty()) {
        error = "Compiler path is empty";
        return std::nullopt;
    }
    std::error_code ec;
    const auto canonical_compiler = std::filesystem::canonical(compiler, ec);
    if (ec || !std::filesystem::is_regular_file(canonical_compiler, ec) || ec ||
        ::access(canonical_compiler.c_str(), X_OK) != 0 ||
        !path_is_within(canonical_compiler, "/usr")) {
        error = "Compiler must resolve to an executable regular file beneath /usr";
        return std::nullopt;
    }

    GnuCppToolchain result;
    result.compiler = canonical_compiler;
    constexpr std::array<std::string_view, 4> helpers{
        "cc1plus", "as", "collect2", "ld"
    };
    for (const auto helper : helpers) {
        const std::string option = "-print-prog-name=" + std::string(helper);
        const auto reported = query_driver(canonical_compiler, option, error);
        if (!reported) return std::nullopt;
        const auto resolved = resolve_executable(*reported, error);
        if (!resolved) return std::nullopt;
        if (std::find(result.helper_executables.begin(),
                      result.helper_executables.end(), *resolved) ==
            result.helper_executables.end()) {
            result.helper_executables.push_back(*resolved);
        }
    }
    if (result.helper_executables.size() != helpers.size()) {
        error = "Compiler helper resolution returned an incomplete toolchain";
        return std::nullopt;
    }
    return result;
#else
    (void)compiler;
    error = "GNU C++ toolchain discovery is supported only on Linux";
    return std::nullopt;
#endif
}

} // namespace automindai
