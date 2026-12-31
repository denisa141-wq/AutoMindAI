#include "automindai/build_test_engine.hpp"
#include "automindai/compiler_toolchain.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#if defined(__linux__)
#include <cerrno>
#include <linux/landlock.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {

using namespace automindai;

std::filesystem::path make_root() {
    const auto root = automindai::test_support::unique_temp_path("automindai_build_test_engine_tests");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    return root;
}

BuildTestEngineConfig make_config() {
    BuildTestEngineConfig config;
    std::string toolchain_error;
    const auto toolchain = discover_gnu_cpp_toolchain("/usr/bin/g++", toolchain_error);
    assert(toolchain.has_value());
    config.compiler = toolchain->compiler;
    config.compiler_executables = toolchain->helper_executables;
    config.memory_limit_bytes = 256ULL * 1024ULL * 1024ULL;
    config.minimum_available_memory_bytes = 64ULL * 1024ULL * 1024ULL;
    config.file_size_limit_bytes = 8ULL * 1024ULL * 1024ULL;
    config.workspace_limit_bytes = 16ULL * 1024ULL * 1024ULL;
    config.cpu_time_limit_seconds = 15;
    config.max_processes = 512; // RLIMIT_NPROC counts all host threads for the shared CTest UID; production default remains 16.
    config.wall_timeout = std::chrono::seconds(30);
    config.max_output_bytes = 64ULL * 1024ULL;
    return config;
}

void write_source(const std::filesystem::path& path, const std::string& contents) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path);
    assert(output.good());
    output << contents;
    assert(output.good());
}

void verify_pass_routes_to_review_and_blocks_network() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto project = workspace.in_progress_directory() / "pass-project";
    write_source(project / "main.cpp",
        "#include <cerrno>\n"
        "#include <sys/socket.h>\n"
        "#include <sched.h>\n"
        "#include <sys/wait.h>\n"
        "#include <unistd.h>\n"
        "int main() {\n"
        "  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);\n"
        "  const bool network_creation_blocked = fd == -1 && errno == EPERM;\n"
        "  cpu_set_t cpus; CPU_ZERO(&cpus);\n"
        "  if (::sched_getaffinity(0, sizeof(cpus), &cpus) != 0) return 18;\n"
        "  int count = 0; for (int i = 0; i < CPU_SETSIZE; ++i) if (CPU_ISSET(i, &cpus)) ++count;\n"
        "  const pid_t child = ::fork();\n"
        "  const bool process_creation_blocked = child == -1 && errno == EPERM;\n"
        "  if (child == 0) _exit(19);\n"
        "  if (child > 0) { int status = 0; ::waitpid(child, &status, 0); return 20; }\n"
        "  char compiler_name[] = \"g++\"; char invalid_flag[] = \"--automindai-invalid-option\";\n"
        "  char* compiler_args[] = {compiler_name, invalid_flag, nullptr}; char* compiler_env[] = {nullptr};\n"
        "  errno = 0; const int exec_result = ::execve(\"/usr/bin/g++\", compiler_args, compiler_env);\n"
        "  const bool compiler_exec_blocked = exec_result == -1 && errno == EACCES;\n"
        "  return (network_creation_blocked && count == 1 && process_creation_blocked && compiler_exec_blocked) ? 0 : 17;\n"
        "}\n");

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "pass-project";
    request.source_files = {"main.cpp"};
    request.run_id = "pass-case";
    const auto result = engine.run(request);
    if (result.status != BuildTestStatus::ReviewRequired) {
        std::cerr << "pass-case status=" << static_cast<int>(result.status)
                  << " error=" << result.error
                  << " build_status=" << static_cast<int>(result.build.status)
                  << " build_exit=" << result.build.exit_code
                  << " build_error=" << result.build.error
                  << " build_output=" << result.build.output
                  << " test_status=" << static_cast<int>(result.test.status)
                  << " test_exit=" << result.test.exit_code
                  << " test_error=" << result.test.error
                  << " test_output=" << result.test.output << '\n';
    }

    assert(result.status == BuildTestStatus::ReviewRequired);
    assert(result.build.status == RestrictedProcessExecutor::Status::Exited);
    assert(result.build.exit_code == 0);
    assert(result.test.status == RestrictedProcessExecutor::Status::Exited);
    assert(result.test.exit_code == 0);
    assert(result.retained_directory.parent_path() == workspace.review_directory());
    assert(std::filesystem::exists(result.retained_directory / "build-test-result.txt"));
    assert(!std::filesystem::exists(workspace.verified_directory() / "pass-case"));
    std::filesystem::remove_all(root);
}

void verify_failed_test_routes_to_rejected_and_never_verified() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto project = workspace.in_progress_directory() / "fail-project";
    write_source(project / "main.cpp", "int main() { return 7; }\n");

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "fail-project";
    request.source_files = {"main.cpp"};
    request.run_id = "fail-case";
    const auto result = engine.run(request);

    assert(result.status == BuildTestStatus::TestFailed);
    assert(result.build.exit_code == 0);
    assert(result.test.status == RestrictedProcessExecutor::Status::Exited);
    assert(result.test.exit_code == 7);
    assert(result.retained_directory.parent_path() == workspace.rejected_directory());
    assert(std::filesystem::exists(result.retained_directory / "build-test-result.txt"));
    assert(!std::filesystem::exists(workspace.verified_directory() / "fail-case"));
    std::filesystem::remove_all(root);
}

void verify_compile_failure_routes_to_rejected() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto project = workspace.in_progress_directory() / "compile-fail-project";
    write_source(project / "main.cpp", "int main( { this is not valid C++; }\n");

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "compile-fail-project";
    request.source_files = {"main.cpp"};
    request.run_id = "compile-fail-case";
    const auto result = engine.run(request);

    assert(result.status == BuildTestStatus::BuildFailed);
    assert(result.build.status == RestrictedProcessExecutor::Status::Exited);
    assert(result.build.exit_code != 0);
    assert(result.retained_directory.parent_path() == workspace.rejected_directory());
    assert(!std::filesystem::exists(workspace.verified_directory() / "compile-fail-case"));
    std::filesystem::remove_all(root);
}

void verify_aggregate_disk_overflow_is_rejected() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto project = workspace.in_progress_directory() / "disk-project";
    write_source(project / "main.cpp",
        "#include <fstream>\n"
        "int main() {\n"
        "  std::ofstream out(\".automindai-build/overflow.bin\", std::ios::binary);\n"
        "  for (int i = 0; i < 256 * 1024; ++i) out.put('x');\n"
        "  return out ? 0 : 9;\n"
        "}\n");

    auto config = make_config();
    config.file_size_limit_bytes = 512ULL * 1024ULL;
    config.workspace_limit_bytes = 128ULL * 1024ULL;
    BuildTestEngine engine(workspace, config);
    BuildTestRequest request;
    request.project_directory = "disk-project";
    request.source_files = {"main.cpp"};
    request.run_id = "disk-overflow-case";
    const auto result = engine.run(request);

    assert(result.status == BuildTestStatus::ResourceLimitExceeded);
    assert(result.test.status == RestrictedProcessExecutor::Status::WorkspaceLimitExceeded);
    assert(result.retained_directory.parent_path() == workspace.rejected_directory());
    assert(!std::filesystem::exists(workspace.verified_directory() / "disk-overflow-case"));
    std::filesystem::remove_all(root);
}

void verify_source_symlink_is_rejected_before_build() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto project = workspace.in_progress_directory() / "symlink-project";
    std::filesystem::create_directories(project);
    const auto outside = root / "outside.cpp";
    write_source(outside, "int main() { return 0; }\n");
    std::filesystem::create_symlink(outside, project / "main.cpp");

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "symlink-project";
    request.source_files = {"main.cpp"};
    const auto result = engine.run(request);
    if (result.status != BuildTestStatus::InvalidRequest) {
        std::cerr << "symlink-case status=" << static_cast<int>(result.status)
                  << " error=" << result.error
                  << " build_status=" << static_cast<int>(result.build.status)
                  << " build_error=" << result.build.error << '\n';
    }
    assert(result.status == BuildTestStatus::InvalidRequest);
    assert(result.build.status == RestrictedProcessExecutor::Status::LaunchFailed);
    std::filesystem::remove_all(root);
}

void verify_run_parent_symlink_is_rejected() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto outside = root / "outside";
    std::filesystem::create_directories(outside);
    std::filesystem::create_directory_symlink(
        outside, workspace.in_progress_directory() / "build-test-runs");
    const auto project = workspace.in_progress_directory() / "parent-symlink-project";
    write_source(project / "main.cpp", "int main() { return 0; }\n");

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "parent-symlink-project";
    request.source_files = {"main.cpp"};
    request.run_id = "parent-symlink-case";
    const auto result = engine.run(request);

    assert(result.status == BuildTestStatus::InvalidRequest);
    assert(std::filesystem::is_empty(outside));
    std::filesystem::remove_all(root);
}

void verify_manifest_symlink_cannot_overwrite_outside_file() {
    const auto root = make_root();
    AdaptiveWorkspaceConfig workspace_config;
    workspace_config.state_directory = root / "state";
    AdaptiveWorkspace workspace(workspace_config);
    (void)workspace.initialize();

    const auto outside = root / "outside.txt";
    write_source(outside, "do-not-overwrite\n");
    const auto project = workspace.in_progress_directory() / "manifest-symlink-project";
    const auto source = std::string("#include <unistd.h>\nint main() { return ::symlink(\"") +
        outside.string() + "\", \"build-test-result.txt\") == 0 ? 0 : 19; }\n";
    write_source(project / "main.cpp", source);

    BuildTestEngine engine(workspace, make_config());
    BuildTestRequest request;
    request.project_directory = "manifest-symlink-project";
    request.source_files = {"main.cpp"};
    request.run_id = "manifest-symlink-case";
    const auto result = engine.run(request);

    assert(result.status == BuildTestStatus::InternalError);
    assert(result.retained_directory.parent_path() == workspace.rejected_directory());
    std::ifstream input(outside);
    std::string contents;
    std::getline(input, contents);
    assert(contents == "do-not-overwrite");
    std::filesystem::remove_all(root);
}

} // namespace

int main() {
#if defined(__linux__)
    errno = 0;
    const long landlock_abi = ::syscall(
        SYS_landlock_create_ruleset, nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION);
    if (landlock_abi < 1) {
        std::cout << "SKIP: Landlock is unavailable; Build/Test Engine execution remains fail-closed.\n";
        return 77;
    }
    std::string toolchain_error;
    if (!discover_gnu_cpp_toolchain("/usr/bin/g++", toolchain_error)) {
        std::cout << "SKIP: GNU C++ toolchain unavailable: " << toolchain_error << '\n';
        return 77;
    }
    const auto config = make_config();
    verify_pass_routes_to_review_and_blocks_network();
    verify_failed_test_routes_to_rejected_and_never_verified();
    verify_compile_failure_routes_to_rejected();
    verify_aggregate_disk_overflow_is_rejected();
    verify_source_symlink_is_rejected_before_build();
    verify_run_parent_symlink_is_rejected();
    verify_manifest_symlink_cannot_overwrite_outside_file();
#endif
    return 0;
}
