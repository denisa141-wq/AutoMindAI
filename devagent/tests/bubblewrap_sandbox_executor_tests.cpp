#include "automindai/bubblewrap_sandbox_executor.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>

namespace {
using Sandbox = automindai::BubblewrapSandboxExecutor;

std::filesystem::path make_root() {
    const auto root = automindai::test_support::unique_temp_path("automindai_bubblewrap_sandbox_tests");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "work");
    return root;
}

Sandbox::Config make_config(const std::filesystem::path& root) {
    Sandbox::Config config;
    config.sandbox_root = root;
    config.bubblewrap_executable = "/definitely/missing/bwrap";
    config.allowed_executables = {"/usr/bin/printf"};
    config.timeout = std::chrono::seconds(2);
    return config;
}

void verify_missing_bubblewrap_fails_closed() {
    const auto root = make_root();
    Sandbox sandbox(make_config(root));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.arguments = {"%s", "sandbox"};
    request.working_directory = root / "work";
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::SandboxUnavailable);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_target_executable_must_be_allowlisted() {
    const auto root = make_root();
    auto config = make_config(root);
    config.allowed_executables.clear();
    Sandbox sandbox(std::move(config));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.working_directory = root / "work";
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_workspace_cannot_escape_sandbox_root() {
    const auto root = make_root();
    const auto outside = automindai::test_support::unique_temp_path("automindai_bubblewrap_outside");
    std::filesystem::create_directories(outside);
    Sandbox sandbox(make_config(root));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.working_directory = outside;
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(outside);
}

void verify_environment_is_explicitly_allowlisted() {
    const auto root = make_root();
    auto config = make_config(root);
    config.allowed_environment_keys = {"LANG"};
    Sandbox sandbox(std::move(config));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.working_directory = root / "work";
    request.environment.emplace("LD_PRELOAD", "/tmp/evil.so");
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_reserved_environment_keys_cannot_be_overridden() {
    const auto root = make_root();
    auto config = make_config(root);
    config.allowed_environment_keys = {"LD_PRELOAD", "PATH"};
    Sandbox sandbox(std::move(config));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.working_directory = root / "work";
    request.environment.emplace("LD_PRELOAD", "/tmp/untrusted.so");
    request.environment.emplace("PATH", "/workspace/bin");
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_environment_values_are_bounded() {
    const auto root = make_root();
    auto config = make_config(root);
    config.allowed_environment_keys = {"LANG"};
    Sandbox sandbox(std::move(config));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.working_directory = root / "work";
    request.environment.emplace("LANG", std::string(4097, 'x'));
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_embedded_nul_arguments_are_rejected() {
    const auto root = make_root();
    Sandbox sandbox(make_config(root));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.arguments = {std::string("safe\0unsafe", 11)};
    request.working_directory = root / "work";
    const auto result = sandbox.run(request);
#if defined(__linux__)
    assert(result.status == Sandbox::Status::InvalidRequest);
#else
    assert(result.status == Sandbox::Status::UnsupportedPlatform);
#endif
    std::filesystem::remove_all(root);
}

void verify_real_bubblewrap_when_explicitly_enabled() {
#if defined(__linux__)
    const char* const enabled = std::getenv("AUTOMINDAI_RUN_BWRAP_INTEGRATION_TESTS");
    if (enabled == nullptr || std::string(enabled) != "1" ||
        !std::filesystem::exists("/usr/bin/bwrap") ||
        !std::filesystem::exists("/usr/bin/printf")) {
        return;
    }
    const auto root = make_root();
    auto config = make_config(root);
    config.bubblewrap_executable = "/usr/bin/bwrap";
    Sandbox sandbox(std::move(config));
    Sandbox::Request request;
    request.executable = "/usr/bin/printf";
    request.arguments = {"%s", "sandbox-ok"};
    request.working_directory = root / "work";
    const auto result = sandbox.run(request);
    assert(result.status == Sandbox::Status::Completed);
    assert(result.exit_code == 0);
    assert(result.output == "sandbox-ok");

    config.allowed_executables.push_back("/usr/bin/sleep");
    Sandbox cancellable_sandbox(config);
    int cancellation_checks = 0;
    Sandbox::Request cancellable_request;
    cancellable_request.executable = "/usr/bin/sleep";
    cancellable_request.arguments = {"5"};
    cancellable_request.working_directory = root / "work";
    cancellable_request.cancellation_requested = [&cancellation_checks] {
        ++cancellation_checks;
        return cancellation_checks >= 2;
    };
    const auto cancelled = cancellable_sandbox.run(cancellable_request);
    assert(cancelled.status == Sandbox::Status::Cancelled);
    std::filesystem::remove_all(root);
#endif
}
} // namespace

int main() {
    verify_missing_bubblewrap_fails_closed();
    verify_target_executable_must_be_allowlisted();
    verify_workspace_cannot_escape_sandbox_root();
    verify_environment_is_explicitly_allowlisted();
    verify_environment_values_are_bounded();
    verify_reserved_environment_keys_cannot_be_overridden();
    verify_embedded_nul_arguments_are_rejected();
    verify_real_bubblewrap_when_explicitly_enabled();
    return 0;
}
