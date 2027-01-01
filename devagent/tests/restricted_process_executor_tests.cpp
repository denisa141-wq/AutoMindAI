#include "automindai/restricted_process_executor.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <stdexcept>
#include <iostream>
#if defined(__linux__)
#include <sys/resource.h>
#endif
#include <string_view>
#include <cerrno>
#if defined(__linux__)
#include <cstddef>
#include <linux/landlock.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {

using Executor = automindai::RestrictedProcessExecutor;

std::filesystem::path make_root() {
    const auto root = automindai::test_support::unique_temp_path("automindai_restricted_process_executor_tests");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "work");
    return root;
}

std::filesystem::path install_test_helper(
    const std::filesystem::path& root, Executor::Config& config) {
    const auto source = std::filesystem::path(AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH);
    const auto target = root / "work" / "executor-test-helper";
    std::filesystem::copy_file(source, target);
    std::filesystem::permissions(
        target,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
            std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);
    config.allowed_executables.push_back(target);
    return target;
}

Executor::Config make_config(const std::filesystem::path& root) {
    Executor::Config config;
    config.sandbox_root = root;
    // The test suite uses a deterministic helper for commands under the
    // sandbox. Keep only the utility needed by the isolated Landlock-failure probe.
    config.allowed_executables = {"/usr/bin/printf"};
    config.allowed_environment_keys = {"SAFE_VALUE"};
    config.timeout = std::chrono::milliseconds(1000);
    config.max_output_bytes = 1024;
    config.memory_limit_bytes = 256ULL * 1024ULL * 1024ULL;
#if defined(__SANITIZE_ADDRESS__)
    // ASan reserves large virtual shadow ranges in the child process. A
    // 256 MiB RLIMIT_AS prevents its runtime from mapping that shadow memory,
    // so the sanitizer-only test fixture disables only RLIMIT_AS. The
    // production executor and all other sandbox limits remain unchanged.
    config.memory_limit_bytes = static_cast<std::uint64_t>(RLIM_INFINITY);
#endif
    config.file_size_limit_bytes = 1024ULL * 1024ULL;
    config.cpu_time_limit_seconds = 2;
    config.max_processes = 8;
    return config;
}

void verify_allowlisted_execution_does_not_invoke_a_shell() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf", "$(touch SHOULD_NOT_EXIST)"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    if (result.status != Executor::Status::Exited || result.exit_code != 0) {
        std::cerr << "allowlisted helper failed: status="
                  << static_cast<int>(result.status)
                  << " exit=" << result.exit_code
                  << " signal=" << result.signal_number
                  << " error=" << result.error
                  << " output=" << result.output << '\n';
    }
    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code == 0);
    assert(result.output == "$(touch SHOULD_NOT_EXIST)");
    assert(!std::filesystem::exists(root / "work" / "SHOULD_NOT_EXIST"));
    std::filesystem::remove_all(root);
}

void verify_non_allowlisted_binary_is_rejected() {
    const auto root = make_root();
    auto config = make_config(root);
    Executor executor(config);

    Executor::Request request;
    request.executable = "/usr/bin/id";
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::InvalidRequest);
    std::filesystem::remove_all(root);
}

void verify_nonzero_exit_status_is_preserved() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"false"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code == 1);
    std::filesystem::remove_all(root);
}

void verify_working_directory_cannot_escape_root() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf", "ok"};
    const auto outside = automindai::test_support::unique_temp_path("automindai_restricted_process_executor_outside");
    std::filesystem::remove_all(outside);
    std::filesystem::create_directories(outside);
    request.working_directory = outside;
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::InvalidRequest);
    assert(result.output.empty());
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(
        automindai::test_support::unique_temp_path("automindai_restricted_process_executor_outside"));
}

void verify_environment_is_explicitly_allowlisted() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf", "safe"};
    request.working_directory = root / "work";
    request.environment.emplace("UNEXPECTED", "value");
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::InvalidRequest);
    std::filesystem::remove_all(root);
}

void verify_allowlisted_environment_is_passed_without_host_environment() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"env"};
    request.working_directory = root / "work";
    request.environment.emplace("SAFE_VALUE", "only-explicit-value");
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code == 0);
    assert(result.output == "SAFE_VALUE=only-explicit-value\n");
    std::filesystem::remove_all(root);
}

void verify_embedded_nul_arguments_are_rejected() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf"};
    request.arguments = {std::string("safe\0unsafe", 11)};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::InvalidRequest);
    std::filesystem::remove_all(root);
}

void verify_prelaunch_cancellation_does_not_start_a_process() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf", "must-not-run"};
    request.working_directory = root / "work";
    request.cancellation_requested = [] { return true; };
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::Cancelled);
    assert(result.output.empty());
    std::filesystem::remove_all(root);
}

void verify_cancellation_terminates_a_running_process() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    int cancellation_checks = 0;
    Executor::Request request;
    request.executable = helper;
    request.arguments = {"sleep"};
    request.working_directory = root / "work";
    request.cancellation_requested = [&cancellation_checks] {
        ++cancellation_checks;
        return cancellation_checks >= 2;
    };
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::Cancelled);
    assert(result.elapsed < std::chrono::milliseconds(2000));
    std::filesystem::remove_all(root);
}

void verify_cancellation_probe_exception_fails_closed() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"printf", "must-not-run"};
    request.working_directory = root / "work";
    request.cancellation_requested = []() -> bool {
        throw std::runtime_error("probe failure");
    };
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::Cancelled);
    assert(result.output.empty());
    std::filesystem::remove_all(root);
}

void verify_timeout_terminates_the_process_group() {
    const auto root = make_root();
    auto config = make_config(root);
    config.timeout = std::chrono::milliseconds(100);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"sleep"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::TimedOut);
    assert(result.elapsed < std::chrono::milliseconds(2000));
    std::filesystem::remove_all(root);
}

void verify_child_cannot_execute_an_unallowlisted_binary() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);

    const auto unlisted_executable = root / "work" / "unlisted-child";
    std::filesystem::copy_file(helper, unlisted_executable);
    std::filesystem::permissions(
        unlisted_executable,
        std::filesystem::perms::owner_read |
            std::filesystem::perms::owner_write |
            std::filesystem::perms::owner_exec |
            std::filesystem::perms::group_read |
            std::filesystem::perms::group_exec |
            std::filesystem::perms::others_read |
            std::filesystem::perms::others_exec,
        std::filesystem::perm_options::replace);

    // The copied inode is inside the writable workspace, but its path is not
    // in the executable allowlist. A successful child exec would create a
    // marker file; Landlock must deny execution before the child can run.
    assert(!std::filesystem::exists(root / "work" / "unlisted-child-ran.txt"));
    Executor executor(config);
    Executor::Request request;
    request.executable = helper;
    request.arguments = {"exec-unlisted", unlisted_executable.string()};
    request.working_directory = root / "work";
    const auto result = executor.run(request);
    if (result.status != Executor::Status::Exited || result.exit_code == 0) {
        std::cerr << "unlisted child execution was not denied: status="
                  << static_cast<int>(result.status)
                  << " exit=" << result.exit_code
                  << " error=" << result.error
                  << " output=" << result.output
                  << " target=" << unlisted_executable << '\n';
    }
    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code != 0);
    assert(!std::filesystem::exists(root / "work" / "unlisted-child-ran.txt"));
    std::filesystem::remove_all(root);
}

void verify_workspace_is_the_only_writable_location() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request inside;
    inside.executable = helper;
    inside.arguments = {"touch", "created-inside.txt"};
    inside.working_directory = root / "work";
    const auto inside_result = executor.run(inside);
    assert(inside_result.status == Executor::Status::Exited);
    assert(inside_result.exit_code == 0);
    assert(std::filesystem::exists(root / "work" / "created-inside.txt"));

    Executor::Request traversal = inside;
    traversal.arguments = {"touch", "../created-outside.txt"};
    const auto traversal_result = executor.run(traversal);
    assert(traversal_result.status == Executor::Status::Exited);
    assert(traversal_result.exit_code != 0);
    assert(!std::filesystem::exists(root / "created-outside.txt"));

    const auto outside = root.parent_path() / "automindai-landlock-absolute-outside.txt";
    std::filesystem::remove(outside);
    Executor::Request absolute = inside;
    absolute.arguments = {"touch", outside.string()};
    const auto absolute_result = executor.run(absolute);
    assert(absolute_result.status == Executor::Status::Exited);
    assert(absolute_result.exit_code != 0);
    assert(!std::filesystem::exists(outside));
    std::filesystem::remove_all(root);
}

void verify_symlink_cannot_escape_workspace() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);
    const auto outside = root / "symlink-target-outside-workspace.txt";
    std::filesystem::remove(outside);
    std::filesystem::create_symlink(outside, root / "work" / "escape-link");

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"touch", "escape-link"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);
    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code != 0);
    assert(!std::filesystem::exists(outside));
    std::filesystem::remove_all(root);
}

void verify_reads_outside_workspace_are_denied() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);
    const auto outside = root / "outside-readable.txt";
    {
        std::ofstream file(outside);
        assert(file.good());
        file << "must-not-be-readable";
    }

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"read", outside.string()};
    request.working_directory = root / "work";
    const auto result = executor.run(request);
    assert(result.status == Executor::Status::Exited);
    assert(result.exit_code != 0);
    assert(result.output.find("must-not-be-readable") == std::string::npos);
    std::filesystem::remove_all(root);
}

void verify_system_directories_are_read_only() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    Executor executor(config);

    Executor::Request read_request;
    read_request.executable = helper;
    read_request.arguments = {"read", "/etc/passwd"};
    read_request.working_directory = root / "work";
    const auto read_result = executor.run(read_request);
    assert(read_result.status == Executor::Status::Exited);
    assert(read_result.exit_code == 0);
    assert(!read_result.output.empty());

    Executor::Request write_request;
    write_request.executable = helper;
    write_request.arguments = {"touch", "/etc/automindai-landlock-must-not-exist"};
    write_request.working_directory = root / "work";
    const auto write_result = executor.run(write_request);
    assert(write_result.status == Executor::Status::Exited);
    assert(write_result.exit_code != 0);
    assert(!std::filesystem::exists("/etc/automindai-landlock-must-not-exist"));
    std::filesystem::remove_all(root);
}

#if defined(__linux__)
void verify_landlock_unavailable_fails_closed() {
    const sock_filter filter[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                 static_cast<unsigned int>(offsetof(seccomp_data, nr))),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                 static_cast<unsigned int>(SYS_landlock_create_ruleset), 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW)
    };
    sock_fprog program{};
    program.len = static_cast<unsigned short>(sizeof(filter) / sizeof(filter[0]));
    program.filter = const_cast<sock_filter*>(filter);
    assert(::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0);
    assert(::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0);

    const auto root = make_root();
    auto config = make_config(root);
    Executor executor(config);
    Executor::Request request;
    request.executable = "/usr/bin/printf";
    request.arguments = {"must-not-run"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);
    assert(result.status == Executor::Status::SandboxUnavailable);
    assert(result.output.empty());
    std::filesystem::remove_all(root);
}
#endif

void verify_aggregate_workspace_disk_limit_is_enforced() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    config.max_workspace_bytes = 1024;
    config.file_size_limit_bytes = 1024 * 1024;
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"disk"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::WorkspaceLimitExceeded);
    assert(result.output.empty());
    std::filesystem::remove_all(root);
}

void verify_output_limit_terminates_chatty_process() {
    const auto root = make_root();
    auto config = make_config(root);
    const auto helper = install_test_helper(root, config);
    config.max_output_bytes = 64;
    Executor executor(config);

    Executor::Request request;
    request.executable = helper;
    request.arguments = {"flood"};
    request.working_directory = root / "work";
    const auto result = executor.run(request);

    assert(result.status == Executor::Status::OutputLimitExceeded);
    assert(result.output.size() == 64);
    std::filesystem::remove_all(root);
}

} // namespace

int main(const int argc, char** argv) {
#if defined(__linux__)
    if (argc == 2 && std::string_view(argv[1]) == "--verify-landlock-unavailable") {
        verify_landlock_unavailable_fails_closed();
        return 0;
    }
    errno = 0;
    const long landlock_abi = ::syscall(
        SYS_landlock_create_ruleset, nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION);
    if (landlock_abi < 1) {
        std::cerr << "SKIP: Landlock syscall unavailable; fail-closed behavior is tested separately.\n";
        return 77;
    }
    if (!std::filesystem::exists("/usr/bin/printf")) {
        return 0;
    }
    verify_allowlisted_execution_does_not_invoke_a_shell();
    verify_non_allowlisted_binary_is_rejected();
    verify_nonzero_exit_status_is_preserved();
    verify_working_directory_cannot_escape_root();
    verify_environment_is_explicitly_allowlisted();
    verify_allowlisted_environment_is_passed_without_host_environment();
    verify_embedded_nul_arguments_are_rejected();
    verify_prelaunch_cancellation_does_not_start_a_process();
    verify_cancellation_terminates_a_running_process();
    verify_cancellation_probe_exception_fails_closed();
    verify_timeout_terminates_the_process_group();
    verify_output_limit_terminates_chatty_process();
    verify_aggregate_workspace_disk_limit_is_enforced();
    verify_child_cannot_execute_an_unallowlisted_binary();
    verify_workspace_is_the_only_writable_location();
    verify_symlink_cannot_escape_workspace();
    verify_reads_outside_workspace_are_denied();
    verify_system_directories_are_read_only();
#else
    const auto root = automindai::test_support::unique_temp_path("automindai_restricted_process_executor_unsupported");
    Executor::Config config;
    config.sandbox_root = root;
    config.allowed_executables = {"not-launched-on-unsupported-platform"};
    Executor executor(config);

    bool cancellation_probe_called = false;
    Executor::Request request;
    request.executable = "not-launched-on-unsupported-platform";
    request.working_directory = root;
    request.cancellation_requested = [&cancellation_probe_called] {
        cancellation_probe_called = true;
        return false;
    };
    const auto result = executor.run(request);
    assert(result.status == Executor::Status::UnsupportedPlatform);
    assert(!result.error.empty());
    assert(result.output.empty());
    assert(!cancellation_probe_called);
#endif
    return 0;
}
