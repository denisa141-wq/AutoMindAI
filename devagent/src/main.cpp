#include "automindai/runtime_control.hpp"
#include "automindai/adaptive_workspace.hpp"
#include "automindai/build_test_engine.hpp"
#if defined(__linux__)
#include "automindai/candidate_snapshot_engine.hpp"
#endif
#include "automindai/compiler_toolchain.hpp"
#include "automindai/systemd_notifier.hpp"
#include "automindai/task_handler_registry.hpp"
#include "automindai/restricted_process_executor.hpp"
#include "automindai/rust_evolution_audit.hpp"
#include "automindai/rust_evolution_qa.hpp"
#include "automindai/rust_evolution_source_qa.hpp"
#if defined(AUTOMINDAI_HAS_LOCAL_LLM)
#include "ai/openai_compatible_provider.hpp"
#include "automindai/code_proposal_engine.hpp"
#include "automindai/local_model_http_transport.hpp"
#endif

#include <atomic>
#include <algorithm>
#include <cctype>
#include <exception>
#include <fstream>
#include <iterator>
#include <chrono>
#include <charconv>
#include <iomanip>
#include <sstream>
#include <condition_variable>
#include <cstdlib>
#if defined(AUTOMINDAI_HAS_LOCAL_LLM)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#endif
#include <csignal>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>
#if defined(__linux__)
#include <linux/landlock.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#ifndef AUTOMINDAI_VERSION
#define AUTOMINDAI_VERSION "0.1.0"
#endif
#ifndef AUTOMINDAI_DEFAULT_CXX_COMPILER
#define AUTOMINDAI_DEFAULT_CXX_COMPILER "/usr/bin/g++"
#endif
#ifndef AUTOMINDAI_DEFAULT_CXX_COMPILER_ID
#define AUTOMINDAI_DEFAULT_CXX_COMPILER_ID "GNU"
#endif

namespace {

std::atomic_bool g_stop_requested{false};
static_assert(std::atomic_bool::is_always_lock_free);

void handle_signal(int) {
    g_stop_requested.store(true, std::memory_order_relaxed);
}

struct Options {
    std::filesystem::path data_directory{"data/automindai-devagent"};
    std::filesystem::path workspace_directory;
    std::string type;
    std::string id;
    std::string payload;
    std::string priority{"normal"};
    std::string title, goal_priority{"50"}, resources{"1"}, risk{"internal"};
    std::string evidence_source, evidence_observation, step_id, step_description;
    std::string requires_approval{"0"};
    std::vector<std::string> apsds_domains{"engineering"};
    std::filesystem::path control_socket;
    std::vector<std::uint32_t> allowed_client_uids;
};

#if defined(AUTOMINDAI_HAS_LOCAL_LLM)
std::optional<std::string> read_local_model_api_key(const char* key_file) {
    if (!key_file || *key_file == '\0') return std::nullopt;
    const int fd = ::open(key_file, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return std::nullopt;
    struct stat status{};
    if (::fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) ||
        status.st_uid != ::geteuid() || (status.st_mode & 0077) != 0 ||
        status.st_size < 16 || status.st_size > 257) {
        ::close(fd);
        return std::nullopt;
    }
    std::string key;
    key.reserve(static_cast<std::size_t>(status.st_size));
    char buffer[128];
    for (;;) {
        const ssize_t count = ::read(fd, buffer, sizeof(buffer));
        if (count == 0) break;
        if (count < 0) {
            if (errno == EINTR) continue;
            ::close(fd);
            return std::nullopt;
        }
        if (key.size() + static_cast<std::size_t>(count) > 257) {
            ::close(fd);
            return std::nullopt;
        }
        key.append(buffer, static_cast<std::size_t>(count));
    }
    ::close(fd);
    if (!key.empty() && key.back() == '\n') key.pop_back();
    if (!key.empty() && key.back() == '\r') key.pop_back();
    if (key.size() < 16 || key.size() > 256 ||
        std::any_of(key.begin(), key.end(), [](unsigned char ch) {
            return !(std::isalnum(ch) || ch == '-' || ch == '_');
        })) return std::nullopt;
    return key;
}
#endif


void print_usage(std::ostream& output) {
    output << "AutoMindAI DevAgent " << AUTOMINDAI_VERSION << "\n"
           << "Usage:\n"
           << "  automindai-devagent run [--data-dir PATH] [--workspace PATH] [--apsds-domain DOMAIN ...] [--control-socket PATH] [--allow-client-uid UID ...]\n"
           << "  automindai-devagent snapshot --workspace PATH\n"
           << "  automindai-devagent offline-audit --workspace PATH [--data-dir PATH]\n"
           << "  automindai-devagent audit --workspace PATH [--id ID] [--priority low|normal|high|critical] [--data-dir PATH]\n"
           << "  automindai-devagent status [--data-dir PATH]\n"
           << "  automindai-devagent enqueue --type TYPE --id ID --payload TEXT "
              "[--priority low|normal|high|critical] [--data-dir PATH]\n"
           << "  automindai-devagent task --type TYPE --id ID [--data-dir PATH]\n"
           << "  automindai-devagent quarantine [--data-dir PATH]\n"
           << "  automindai-devagent cancel --type TYPE --id ID [--data-dir PATH]\n"
           << "  automindai-devagent goals [--data-dir PATH]\n"
           << "  automindai-devagent authorize --id GOAL_ID --type STEP_ID [--data-dir PATH]\n"
           << "  automindai-devagent goal-submit --id ID --type DOMAIN --title TEXT --goal-priority 0..100 --resources N --risk internal|external|irreversible|safety-critical --evidence-source TEXT --evidence TEXT --step-id ID --step-description TEXT [--requires-approval 0|1] [--data-dir PATH]\n"
           << "  automindai-devagent run [--apsds-domain DOMAIN ...] [--data-dir PATH] [--workspace PATH]\n"
           << "  automindai-devagent restart [--data-dir PATH]\n"
           << "  automindai-devagent stop [--data-dir PATH]\n"
           << "  automindai-devagent --help | --version\n\n"
           << "Built-in handler: diagnostics.ping (payload must be 'ping').\n"
           << "Read-only handler: rust_evolution.audit (requires --workspace).\n"
#if defined(__linux__)
           << "Candidate handler: code.apply_candidate (requires --workspace; payload: candidate-v1; applies only inside an isolated snapshot).\n"
#endif
           << "Sandbox handler: build_test.run (Linux; payload: v=1\nproject=RELATIVE_DIR\nsource=FILE.cpp\n[repeat source=...]\n[run_id=ID]).\n"
           << "Candidate verification handler: code.verify_candidate (requires Landlock and test_source=*.cpp in proposal manifest; payload: candidate-verify-v1).\n"
#if defined(AUTOMINDAI_HAS_LOCAL_LLM)
           << "Local model handler: code.propose_patch (requires --workspace and loopback model environment).\n"
#endif
           << "APSDS handler: engineering/workspace-audit (requires --workspace; independent QA).\n"
           << "APSDS handler: engineering/sandbox-smoke (requires --workspace; Landlock isolated process check).\n"
           << "Task payloads are data and are never executed as shell commands.\n";
}

bool parse_options(
    const int argc,
    char** argv,
    const int first_argument,
    Options& options,
    std::string& error) {
    for (int index = first_argument; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--data-dir" || argument == "--workspace" ||
            argument == "--type" || argument == "--id" ||
            argument == "--payload" || argument == "--priority" ||
            argument == "--title" || argument == "--goal-priority" ||
            argument == "--resources" || argument == "--risk" ||
            argument == "--evidence-source" || argument == "--evidence" ||
            argument == "--step-id" || argument == "--step-description" ||
            argument == "--requires-approval" || argument == "--apsds-domain" ||
            argument == "--control-socket" || argument == "--allow-client-uid") {
            if (index + 1 >= argc) {
                error = "Missing value for " + std::string(argument);
                return false;
            }
            const std::string value(argv[++index]);
            if (argument == "--data-dir") {
                options.data_directory = value;
            } else if (argument == "--workspace") {
                options.workspace_directory = value;
            } else if (argument == "--type") {
                options.type = value;
            } else if (argument == "--id") {
                options.id = value;
            } else if (argument == "--payload") {
                options.payload = value;
            } else if (argument == "--title") {
                options.title = value;
            } else if (argument == "--goal-priority") {
                options.goal_priority = value;
            } else if (argument == "--resources") {
                options.resources = value;
            } else if (argument == "--risk") {
                options.risk = value;
            } else if (argument == "--evidence-source") {
                options.evidence_source = value;
            } else if (argument == "--evidence") {
                options.evidence_observation = value;
            } else if (argument == "--step-id") {
                options.step_id = value;
            } else if (argument == "--step-description") {
                options.step_description = value;
            } else if (argument == "--requires-approval") {
                options.requires_approval = value;
            } else if (argument == "--apsds-domain") {
                options.apsds_domains.push_back(value);
            } else if (argument == "--control-socket") {
                options.control_socket = value;
            } else if (argument == "--allow-client-uid") {
                std::uint32_t uid=0;
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),uid);
                if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size()) {
                    error = "Invalid UID for --allow-client-uid";
                    return false;
                }
                options.allowed_client_uids.push_back(uid);
            } else {
                options.priority = value;
            }
        } else {
            error = "Unknown argument: " + std::string(argument);
            return false;
        }
    }
    return true;
}

std::optional<automindai::TaskPriority> parse_priority(const std::string& value) {
    if (value == "low") return automindai::TaskPriority::Low;
    if (value == "normal") return automindai::TaskPriority::Normal;
    if (value == "high") return automindai::TaskPriority::High;
    if (value == "critical") return automindai::TaskPriority::Critical;
    return std::nullopt;
}

bool parse_build_test_payload(
    const std::string& payload,
    automindai::BuildTestRequest& request) {
    if (payload.empty() || payload.size() > 16U * 1024U) return false;

    bool version_seen = false;
    bool project_seen = false;
    bool run_id_seen = false;
    std::istringstream input(payload);
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line.size() > 4096 ||
            line.find('\r') != std::string::npos) return false;
        const auto separator = line.find('=');
        if (separator == std::string::npos) return false;
        const auto key = line.substr(0, separator);
        const auto value = line.substr(separator + 1);
        if (value.empty()) return false;

        if (key == "v") {
            if (version_seen || value != "1") return false;
            version_seen = true;
        } else if (key == "project") {
            if (project_seen) return false;
            request.project_directory = value;
            project_seen = true;
        } else if (key == "source") {
            if (request.source_files.size() >= 64) return false;
            request.source_files.emplace_back(value);
        } else if (key == "run_id") {
            if (run_id_seen || value.size() > 64 ||
                !std::all_of(value.begin(), value.end(), [](const unsigned char c) {
                    return std::isalnum(c) != 0 || c == '-' || c == '_';
                })) return false;
            request.run_id = value;
            run_id_seen = true;
        } else {
            return false;
        }
    }

    return version_seen && project_seen && !request.source_files.empty() &&
           !request.project_directory.is_absolute();
}

bool parse_candidate_build_request(
    automindai::AdaptiveWorkspace& workspace,
    const std::string& proposal_id,
    automindai::BuildTestRequest& request) {
    if (proposal_id.empty() || proposal_id.size() > 96 ||
        !std::all_of(proposal_id.begin(), proposal_id.end(), [](const unsigned char ch) {
            return std::isalnum(ch) != 0 || ch == '-' || ch == '_' || ch == '.';
        })) return false;
    const auto candidate_directory = workspace.in_progress_directory() /
        "candidate-snapshots" / proposal_id;
    const auto metadata_path = candidate_directory / "candidate-metadata.txt";
    std::error_code fs_error;
    const auto candidate_status = std::filesystem::symlink_status(candidate_directory, fs_error);
    if (fs_error || std::filesystem::is_symlink(candidate_status) ||
        !std::filesystem::is_directory(candidate_status)) return false;
    fs_error.clear();
    const auto metadata_status = std::filesystem::symlink_status(metadata_path, fs_error);
    if (fs_error || std::filesystem::is_symlink(metadata_status) ||
        !std::filesystem::is_regular_file(metadata_status)) return false;
    const auto metadata_size = std::filesystem::file_size(metadata_path, fs_error);
    if (fs_error || metadata_size > 64U * 1024U) return false;
    std::ifstream input(metadata_path, std::ios::binary);
    if (!input) return false;
    const std::string metadata{std::istreambuf_iterator<char>(input),
                               std::istreambuf_iterator<char>()};
    if (input.bad() || metadata.find('\0') != std::string::npos) return false;

    const std::string expected_project = "candidate-snapshots/" + proposal_id + "/project";
    bool format_ok = false;
    bool id_ok = false;
    bool status_ok = false;
    bool applied_candidate = false;
    bool source_unmodified = false;
    bool commands_not_executed = false;
    std::string project;
    std::vector<std::string> changed_files;
    std::vector<std::string> test_sources;
    std::istringstream lines(metadata);
    std::string line;
    while (std::getline(lines, line)) {
        if (line == "format=1") format_ok = true;
        else if (line == "proposal_id=" + proposal_id) id_ok = true;
        else if (line == "status=ready_for_build_test") status_ok = true;
        else if (line == "patch_applied_to_candidate=true") applied_candidate = true;
        else if (line == "patch_applied_to_source=false") source_unmodified = true;
        else if (line == "commands_executed=false") commands_not_executed = true;
        else if (line.rfind("project_directory=", 0) == 0) {
            if (!project.empty()) return false;
            project = line.substr(18);
        } else if (line.rfind("file=", 0) == 0) {
            changed_files.push_back(line.substr(5));
        } else if (line.rfind("test_source=", 0) == 0) {
            test_sources.push_back(line.substr(12));
        }
    }
    if (!format_ok || !id_ok || !status_ok || !applied_candidate || !source_unmodified ||
        !commands_not_executed || project != expected_project || test_sources.empty() ||
        test_sources.size() > 4 || changed_files.size() > 8) return false;

    request.project_directory = project;
    request.run_id = proposal_id.substr(0, 55) + "-verify";
    const auto add_source = [&](const std::string& source, const bool require_cpp) {
        if (source.empty() || source.size() > 512 || source.front() == '/' ||
            source.find('\\') != std::string::npos || source.find("..") != std::string::npos ||
            source.find('\n') != std::string::npos || source.find('\r') != std::string::npos) return false;
        const auto extension = std::filesystem::path(source).extension().string();
        if (require_cpp && extension != ".cpp" && extension != ".cc" && extension != ".cxx") return false;
        const auto project_root = workspace.in_progress_directory() / project;
        fs_error.clear();
        const auto source_status = std::filesystem::symlink_status(project_root / source, fs_error);
        if (fs_error || std::filesystem::is_symlink(source_status) ||
            !std::filesystem::is_regular_file(source_status)) return false;
        if (std::find(request.source_files.begin(), request.source_files.end(), source) ==
            request.source_files.end()) request.source_files.push_back(source);
        return request.source_files.size() <= 12;
    };
    for (const auto& source : test_sources) {
        if (!add_source(source, true)) return false;
    }
    for (const auto& source : changed_files) {
        const auto extension = std::filesystem::path(source).extension().string();
        if (extension == ".cpp" || extension == ".cc" || extension == ".cxx") {
            if (!add_source(source, true)) return false;
        }
    }
    return !request.source_files.empty();
}

int run_service(const Options& options) {
    automindai::AdaptiveWorkspace adaptive_workspace({options.data_directory});
    const auto workspace_status = adaptive_workspace.initialize();
    std::cout << "Self-development workspace: " << workspace_status.root.string()
              << " (adaptive budget: " << workspace_status.budget_bytes
              << " bytes, remaining: " << workspace_status.remaining_budget_bytes << " bytes)"
              << (workspace_status.growth_allowed ? "" : " [growth paused: disk reserve protected]")
              << '\n';

    automindai::RuntimeHostConfig config;
    config.data_directory = options.data_directory;
    config.apsds_policy.allowed_domains = options.apsds_domains;

    automindai::TaskHandlerRegistry registry(
        [](const automindai::ScheduledTask& task) -> std::optional<std::string> {
            const auto separator = task.id.find('/');
            if (separator == std::string::npos) {
                return std::nullopt;
            }
            return task.id.substr(0, separator);
        });

    const bool registered = registry.register_handler(
        "diagnostics.ping",
        [](const automindai::ScheduledTask& task,
           const automindai::RuntimeService::CancellationProbe& cancelled,
           const automindai::RuntimeService::PauseCheckpoint& pause_checkpoint) {
            if (cancelled && cancelled()) {
                return false;
            }
            if (pause_checkpoint && !pause_checkpoint()) {
                return false;
            }
            return task.payload == "ping";
        });
    if (!registered) {
        std::cerr << "Failed to register built-in diagnostics.ping handler\n";
        return 2;
    }

#if defined(__linux__)
    {
        automindai::BuildTestEngineConfig build_config;
        std::string toolchain_error;
        const long landlock_abi = ::syscall(
            SYS_landlock_create_ruleset, nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION);
        std::optional<automindai::GnuCppToolchain> toolchain;
        if (landlock_abi >= 1 &&
            std::string_view(AUTOMINDAI_DEFAULT_CXX_COMPILER_ID) == "GNU") {
            toolchain = automindai::discover_gnu_cpp_toolchain(
                AUTOMINDAI_DEFAULT_CXX_COMPILER, toolchain_error);
            if (toolchain) {
                build_config.compiler = toolchain->compiler;
                build_config.compiler_executables = toolchain->helper_executables;
            }
        } else if (landlock_abi >= 1) {
            toolchain_error = "Landlock is available but the configured compiler is not GNU C++";
        } else {
            toolchain_error = "Landlock kernel support is unavailable";
        }
        if (const char* root = std::getenv("AUTOMINDAI_DEVAGENT_CHROOT_TOOLCHAIN_ROOT")) {
            if (*root != '\0') build_config.chroot_toolchain_root = root;
        }
        if (const char* scratch = std::getenv("AUTOMINDAI_DEVAGENT_CHROOT_SCRATCH")) {
            if (*scratch != '\0') build_config.chroot_scratch_directory = scratch;
        }
        const auto parse_sandbox_id = [](const char* value, const std::uint32_t fallback) {
            if (!value || *value == '\0') return fallback;
            char* end = nullptr;
            const auto parsed = std::strtoul(value, &end, 10);
            if (end == value || *end != '\0' || parsed == 0 || parsed > 65534) return fallback;
            return static_cast<std::uint32_t>(parsed);
        };
        build_config.sandbox_uid = parse_sandbox_id(
            std::getenv("AUTOMINDAI_DEVAGENT_SANDBOX_UID"), build_config.sandbox_uid);
        build_config.sandbox_gid = parse_sandbox_id(
            std::getenv("AUTOMINDAI_DEVAGENT_SANDBOX_GID"), build_config.sandbox_gid);
        auto build_test_engine = std::make_shared<automindai::BuildTestEngine>(
            adaptive_workspace, std::move(build_config));
        if (build_test_engine->available()) {
            const bool build_handler_registered = registry.register_handler(
                "build_test.run",
                [&adaptive_workspace, build_test_engine](
                    const automindai::ScheduledTask& task,
                    const automindai::RuntimeService::CancellationProbe& cancelled,
                    const automindai::RuntimeService::PauseCheckpoint& pause) {
                    automindai::BuildTestRequest request;
                    if (!parse_build_test_payload(task.payload, request)) return false;
                    request.cancellation_requested = [cancelled, pause] {
                        try {
                            if (cancelled && cancelled()) return true;
                            return pause && !pause();
                        } catch (...) {
                            return true;
                        }
                    };
                    if (request.cancellation_requested()) return false;
                    constexpr std::uint64_t minimum_budget = 64ULL * 1024ULL * 1024ULL;
                    if (!adaptive_workspace.can_allocate(minimum_budget)) return false;
                    const auto result = build_test_engine->run(request);
                    // A completed validation attempt is a completed task even when
                    // the build/tests are rejected; the durable artifact records the verdict.
                    return !result.retained_directory.empty() &&
                           std::filesystem::exists(result.retained_directory /
                                                   "build-test-result.txt");
                });
            if (!build_handler_registered) {
                std::cerr << "Failed to register build_test.run handler\n";
                return 2;
            }
            if (!options.workspace_directory.empty()) {
                try {
                    automindai::CandidateSnapshotEngineConfig candidate_config;
                    candidate_config.source_workspace = options.workspace_directory;
                    auto candidate_verifier = std::make_shared<automindai::CandidateSnapshotEngine>(
                        adaptive_workspace, std::move(candidate_config));
                    const bool candidate_verify_registered = registry.register_handler(
                        "code.verify_candidate",
                        [&adaptive_workspace, build_test_engine, candidate_verifier](
                            const automindai::ScheduledTask& task,
                            const automindai::RuntimeService::CancellationProbe& cancelled,
                            const automindai::RuntimeService::PauseCheckpoint& pause) {
                            if (task.payload != "candidate-verify-v1") return false;
                            const auto separator = task.id.find('/');
                            if (separator == std::string::npos ||
                                task.id.substr(0, separator) != "code.verify_candidate") return false;
                            const auto proposal_id = task.id.substr(separator + 1);
                            const auto should_cancel = [cancelled, pause] {
                                try {
                                    if (cancelled && cancelled()) return true;
                                    return pause && !pause();
                                } catch (...) {
                                    return true;
                                }
                            };
                            const auto verified_candidate = candidate_verifier->create(
                                proposal_id, should_cancel);
                            if (!verified_candidate.accepted || !verified_candidate.retained) return false;
                            automindai::BuildTestRequest request;
                            if (!parse_candidate_build_request(adaptive_workspace, proposal_id, request)) return false;
                            request.cancellation_requested = should_cancel;
                            if (request.cancellation_requested()) return false;
                            constexpr std::uint64_t minimum_budget = 64ULL * 1024ULL * 1024ULL;
                            if (!adaptive_workspace.can_allocate(minimum_budget)) return false;
                            const auto result = build_test_engine->run(request);
                            return !result.retained_directory.empty() &&
                                   std::filesystem::exists(result.retained_directory /
                                                           "build-test-result.txt");
                        });
                    if (!candidate_verify_registered) {
                        std::cerr << "Failed to register code.verify_candidate handler\n";
                        return 2;
                    }
                    std::cout << "Candidate C++ verification handler: enabled\n";
                } catch (const std::exception& exception) {
                    std::cerr << "Candidate C++ verification handler: unavailable ("
                              << exception.what() << ")\n";
                }
            }
            std::cout << "Isolated C++ build/test handler: enabled ("
                      << build_test_engine->backend_name() << ")\n";
        } else {
            const auto reason = build_test_engine->unavailable_reason().empty()
                ? toolchain_error : build_test_engine->unavailable_reason();
            std::cerr << "Isolated C++ build/test handler: unavailable ("
                      << reason << ")\n";
        }
    }
#endif

    if (!options.workspace_directory.empty()) {
        const auto report_directory = adaptive_workspace.in_progress_directory() /
            "rust-evolution-reports";
        auto audit_handler = automindai::rust_evolution::make_audit_handler(
            options.workspace_directory, report_directory);
        if (!registry.register_handler(
                "rust_evolution.audit",
                [&adaptive_workspace, audit_handler = std::move(audit_handler)](
                    const automindai::ScheduledTask& task,
                    const automindai::RuntimeService::CancellationProbe& cancelled,
                    const automindai::RuntimeService::PauseCheckpoint& pause) {
                    constexpr std::uint64_t maximum_report_bytes = 4ULL * 1024ULL * 1024ULL;
                    if (!adaptive_workspace.can_allocate(maximum_report_bytes)) return false;
                    return audit_handler(task, cancelled, pause);
                })) {
            std::cerr << "Failed to register read-only rust_evolution.audit handler" << std::endl;
            return 2;
        }
    }
#if defined(__linux__)
    if (!options.workspace_directory.empty()) {
        try {
            automindai::CandidateSnapshotEngineConfig candidate_config;
            candidate_config.source_workspace = options.workspace_directory;
            auto candidate_engine = std::make_shared<automindai::CandidateSnapshotEngine>(
                adaptive_workspace, std::move(candidate_config));
            if (!registry.register_handler(
                    "code.apply_candidate",
                    [candidate_engine](
                        const automindai::ScheduledTask& task,
                        const automindai::RuntimeService::CancellationProbe& cancelled,
                        const automindai::RuntimeService::PauseCheckpoint& pause) {
                        if (task.payload != "candidate-v1") return false;
                        const auto separator = task.id.find('/');
                        if (separator == std::string::npos ||
                            task.id.substr(0, separator) != "code.apply_candidate") return false;
                        const auto should_cancel = [cancelled, pause] {
                            try {
                                if (cancelled && cancelled()) return true;
                                return pause && !pause();
                            } catch (...) {
                                return true;
                            }
                        };
                        const auto result = candidate_engine->create(
                            task.id.substr(separator + 1), should_cancel);
                        return result.retained;
                    })) {
                std::cerr << "Failed to register code.apply_candidate handler\n";
                return 2;
            }
            std::cout << "Isolated candidate snapshot handler: enabled\n";
        } catch (const std::exception& exception) {
            std::cerr << "Isolated candidate snapshot handler: unavailable ("
                      << exception.what() << ")\n";
        }
    }
#endif
#if defined(AUTOMINDAI_HAS_LOCAL_LLM)
    {
        const char* model_url = std::getenv("AUTOMINDAI_DEVAGENT_MODEL_URL");
        const char* model_id = std::getenv("AUTOMINDAI_DEVAGENT_MODEL");
        const char* model_key_file = std::getenv("AUTOMINDAI_DEVAGENT_MODEL_API_KEY_FILE");
        const auto model_key = read_local_model_api_key(model_key_file);
        const auto valid_model_id = [](const std::string& value) {
            return !value.empty() && value.size() <= 128 &&
                std::all_of(value.begin(), value.end(), [](unsigned char ch) {
                    return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == ':';
                });
        };
        if (model_url && model_id && model_key.has_value() && !options.workspace_directory.empty() &&
            (std::string_view(model_url).rfind("http://127.0.0.1:", 0) == 0 ||
             std::string_view(model_url).rfind("http://[::1]:", 0) == 0) &&
            valid_model_id(model_id)) {
            try {
                automind::ai::OpenAICompatibleSettings model_settings;
                model_settings.base_url = model_url;
                model_settings.model = model_id;
                model_settings.api_key = *model_key;
                model_settings.timeout = std::chrono::milliseconds{180000};
                auto transport = std::make_shared<automindai::LocalModelHttpTransport>();
                auto provider = std::make_shared<automind::ai::OpenAICompatibleProvider>(
                    transport, std::move(model_settings));
                automindai::CodeProposalEngineConfig proposal_config;
                proposal_config.source_workspace = options.workspace_directory;
                auto proposal_engine = std::make_shared<automindai::CodeProposalEngine>(
                    adaptive_workspace, provider, std::move(proposal_config));
                if (!registry.register_handler(
                        "code.propose_patch",
                        [proposal_engine](
                            const automindai::ScheduledTask& task,
                            const automindai::RuntimeService::CancellationProbe& cancelled,
                            const automindai::RuntimeService::PauseCheckpoint& pause) {
                            if (cancelled && cancelled()) return false;
                            if (pause && !pause()) return false;
                            if (task.payload != "proposal-v1") return false;
                            const auto separator = task.id.find('/');
                            if (separator == std::string::npos ||
                                task.id.substr(0, separator) != "code.propose_patch") return false;
                            std::stop_source cancellation;
                            std::jthread monitor([&](std::stop_token stop) {
                                while (!stop.stop_requested()) {
                                    try {
                                        if (cancelled && cancelled()) {
                                            cancellation.request_stop();
                                            return;
                                        }
                                    } catch (...) {
                                        cancellation.request_stop();
                                        return;
                                    }
                                    std::this_thread::sleep_for(std::chrono::milliseconds{50});
                                }
                            });
                            try {
                                const auto result = proposal_engine->propose(
                                    task.id.substr(separator + 1), cancellation.get_token());
                                monitor.request_stop();
                                return result.retained;
                            } catch (...) {
                                monitor.request_stop();
                                return false;
                            }
                        })) {
                    std::cerr << "Failed to register code.propose_patch handler\n";
                    return 2;
                }
                std::cout << "Local model code proposal handler: enabled (review-only; no patch application)\n";
            } catch (const std::exception& exception) {
                std::cerr << "Local model code proposal handler: unavailable ("
                          << exception.what() << ")\n";
                return 2;
            }
        } else {
            std::cerr << "Local model code proposal handler: disabled (configure a valid loopback endpoint, model id, owner-only API key file, and --workspace)\n";
        }
    }
#endif

    automindai::RuntimeHost host(config, registry.executor());
    if (!options.workspace_directory.empty()) {
        const auto workspace = options.workspace_directory;
        const auto run_landlock_smoke = [workspace](
            const automindai::DeveloperAgent::CancellationProbe& cancelled,
            const automindai::DeveloperAgent::PauseCheckpoint& pause,
            std::string& error) -> std::optional<std::string> {
            automindai::RestrictedProcessExecutor::Config sandbox_config;
            sandbox_config.sandbox_root = workspace;
            sandbox_config.allowed_executables = {"/usr/bin/printf"};
            sandbox_config.timeout = std::chrono::seconds(3);
            sandbox_config.max_output_bytes = 1024;
            sandbox_config.memory_limit_bytes = 128ULL * 1024ULL * 1024ULL;
            sandbox_config.file_size_limit_bytes = 1024ULL * 1024ULL;
            sandbox_config.cpu_time_limit_seconds = 2;
            sandbox_config.max_processes = 4;
            automindai::RestrictedProcessExecutor sandbox(std::move(sandbox_config));

            automindai::RestrictedProcessExecutor::Request request;
            request.executable = "/usr/bin/printf";
            request.arguments = {"%s", "automindai-landlock-ok"};
            request.working_directory = workspace;
            request.cancellation_requested = [cancelled, pause] {
                try {
                    if (cancelled && cancelled()) return true;
                    return pause && !pause();
                } catch (...) {
                    return true;
                }
            };
            const auto result = sandbox.run(request);
            if (result.status != automindai::RestrictedProcessExecutor::Status::Exited ||
                result.exit_code != 0) {
                error = "Landlock process boundary rejected the smoke test: " +
                    result.error;
                return std::nullopt;
            }
            return result.output;
        };

        const bool sandbox_smoke_registered = host.register_apsds_step_handler(
            "engineering", "sandbox-smoke",
            [run_landlock_smoke](
                const automindai::DeveloperAgent::StepContext&,
                const automindai::DeveloperAgent::CancellationProbe& cancelled,
                const automindai::DeveloperAgent::PauseCheckpoint& pause,
                std::string& artifact_id, std::string& error) {
                const auto output = run_landlock_smoke(cancelled, pause, error);
                if (!output) return false;
                artifact_id = "landlock-smoke-v1:" + *output;
                return true;
            },
            [run_landlock_smoke](
                const automindai::DeveloperAgent::StepContext&,
                const std::string& artifact_id,
                const automindai::DeveloperAgent::CancellationProbe& cancelled,
                const automindai::DeveloperAgent::PauseCheckpoint& pause,
                std::string& error) {
                constexpr std::string_view expected = "landlock-smoke-v1:automindai-landlock-ok";
                if (artifact_id != expected) {
                    error = "Landlock smoke artifact did not match the expected output";
                    return false;
                }
                const auto output = run_landlock_smoke(cancelled, pause, error);
                return output && *output == "automindai-landlock-ok";
            });
        if (!sandbox_smoke_registered) {
            std::cerr << "Failed to register Landlock sandbox-smoke APSDS handler\n";
            return 2;
        }

        const auto report_directory = adaptive_workspace.in_progress_directory() /
            "apsds-workspace-audit-reports";
        const bool audit_registered = host.register_apsds_step_handler(
            "engineering", "workspace-audit",
            [workspace, report_directory, &adaptive_workspace](
                const automindai::DeveloperAgent::StepContext&,
                const automindai::DeveloperAgent::CancellationProbe& cancelled,
                const automindai::DeveloperAgent::PauseCheckpoint& pause,
                std::string& artifact_id, std::string& error) {
                constexpr std::uint64_t maximum_report_bytes = 4ULL * 1024ULL * 1024ULL;
                if (!adaptive_workspace.can_allocate(maximum_report_bytes)) {
                    error = "Adaptive workspace budget does not allow another audit artifact";
                    return false;
                }
                const auto report = automindai::rust_evolution::inspect_workspace(
                    workspace, cancelled, pause, error);
                if (!report) return false;
                if (!automindai::rust_evolution::write_audit_report(
                        report_directory, *report, error)) return false;
                artifact_id = report->snapshot_id;
                return true;
            },
            [workspace, report_directory](
                const automindai::DeveloperAgent::StepContext&, const std::string& artifact_id,
                const automindai::DeveloperAgent::CancellationProbe& cancelled,
                const automindai::DeveloperAgent::PauseCheckpoint& pause,
                std::string& error) {
                if (!automindai::rust_evolution::verify_workspace_snapshot(
                        workspace, artifact_id, cancelled, pause, error)) return false;
                const auto expected = automindai::rust_evolution::inspect_workspace(
                    workspace, cancelled, pause, error);
                if (!expected || expected->snapshot_id != artifact_id) return false;
                const auto verified = automindai::rust_evolution::verify_audit_artifact(
                    report_directory, *expected, cancelled, pause, error);
                return verified.has_value();
            });
        if (!audit_registered) {
            std::cerr << "Failed to register read-only APSDS workspace-audit handler\n";
            return 2;
        }
    }
    const auto control_path = options.control_socket.empty()
        ? host.data_directory() / "control.sock" : options.control_socket;
    automindai::RuntimeControlServer control(
        host, control_path, options.allowed_client_uids);
    std::string error;
    if (!control.start(error)) {
        std::cerr << "Cannot start local control endpoint: " << error << '\n';
        return 2;
    }

    g_stop_requested.store(false, std::memory_order_relaxed);
    if (std::signal(SIGINT, handle_signal) == SIG_ERR ||
        std::signal(SIGTERM, handle_signal) == SIG_ERR) {
        std::cerr << "Cannot install SIGINT/SIGTERM handlers\n";
        control.stop();
        return 2;
    }

    std::jthread signal_watcher([&host](const std::stop_token stop_token) {
        while (!stop_token.stop_requested()) {
            if (g_stop_requested.load(std::memory_order_relaxed)) {
                host.request_stop();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    });

    std::atomic_bool runtime_finished{false};
    std::atomic_bool runtime_success{false};
    std::jthread runtime_thread([&host, &runtime_finished, &runtime_success]() {
        bool success = false;
        try {
            success = host.run();
        } catch (const std::exception& exception) {
            std::cerr << "Runtime execution failed: " << exception.what() << '\n';
        } catch (...) {
            std::cerr << "Runtime execution failed with an unknown exception\n";
        }
        runtime_success.store(success, std::memory_order_relaxed);
        runtime_finished.store(true, std::memory_order_release);
    });

    std::cout << "AutoMindAI DevAgent starting. Data: "
              << host.data_directory().string() << '\n';
    while (!host.healthy() &&
           !runtime_finished.load(std::memory_order_acquire) &&
           !g_stop_requested.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::jthread apsds_worker([&host](const std::stop_token stop_token) {
        while (!stop_token.stop_requested()) {
            if (!host.healthy()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            std::string error;
            const auto result = host.execute_goal_step(
                false,
                [&stop_token] { return stop_token.stop_requested(); },
                [&stop_token] { return !stop_token.stop_requested(); },
                error);
            if (result == automindai::DeveloperAgent::ExecutionResult::NoTask ||
                result == automindai::DeveloperAgent::ExecutionResult::Retried) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            } else if (result == automindai::DeveloperAgent::ExecutionResult::Failed ||
                       result == automindai::DeveloperAgent::ExecutionResult::Rejected) {
                std::cerr << "APSDS step was not completed: " << error << '\n';
            }
        }
    });

    bool ready_notified = false;
    bool readiness_failed = false;
    if (host.healthy()) {
        if (!automindai::SystemdNotifier::notify("READY=1")) {
            std::cerr << "Cannot notify systemd that RuntimeHost is ready\n";
            readiness_failed = true;
            host.request_stop();
        } else {
            ready_notified = true;
        }
    }

    std::jthread watchdog_thread;
    const auto watchdog_interval = automindai::SystemdNotifier::watchdog_interval();
    if (ready_notified && watchdog_interval) {
        watchdog_thread = std::jthread(
            [&host, interval = *watchdog_interval](const std::stop_token stop_token) {
                std::mutex wait_mutex;
                std::condition_variable_any wake;
                std::unique_lock lock(wait_mutex);
                while (!stop_token.stop_requested()) {
                    (void)wake.wait_for(lock, stop_token, interval, [] { return false; });
                    if (stop_token.stop_requested()) {
                        return;
                    }
                    if (host.watchdog_healthy() &&
                        !automindai::SystemdNotifier::notify("WATCHDOG=1")) {
                        return;
                    }
                }
            });
    }

    while (!runtime_finished.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    apsds_worker.request_stop();
    if (apsds_worker.joinable()) {
        apsds_worker.join();
    }
    watchdog_thread.request_stop();
    if (watchdog_thread.joinable()) {
        watchdog_thread.join();
    }
    signal_watcher.request_stop();
    if (signal_watcher.joinable()) {
        signal_watcher.join();
    }
    if (runtime_thread.joinable()) {
        runtime_thread.join();
    }
    if (ready_notified) {
        (void)automindai::SystemdNotifier::notify("STOPPING=1");
    }
    control.stop();

    const bool success = runtime_success.load(std::memory_order_relaxed);
    if (readiness_failed) {
        return 2;
    }
    if (!success) {
        const auto status = host.status();
        std::cerr << "Runtime stopped after supervisor failure: "
                  << status.last_error << '\n';
        return 1;
    }
    std::cout << "AutoMindAI DevAgent stopped cleanly\n";
    return 0;
}

std::string hex_encode(const std::string& value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string encoded;
    encoded.reserve(value.size() * 2U);
    for (const unsigned char ch : value) {
        encoded.push_back(digits[ch >> 4U]);
        encoded.push_back(digits[ch & 0x0fU]);
    }
    return encoded;
}

bool parse_bounded_unsigned(const std::string& text, unsigned maximum, unsigned& value) {
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    return parsed.ec==std::errc{} && parsed.ptr==text.data()+text.size() && value<=maximum;
}

int send_control_request(
    const Options& options,
    const automindai::RuntimeControlRequest& request) {
    const auto socket_path = options.control_socket.empty()
        ? options.data_directory / "control.sock" : options.control_socket;
    std::string error;
    const auto response = automindai::RuntimeControlClient::request(
        socket_path, request, error);
    if (!response) {
        std::cerr << error << '\n';
        return 2;
    }
    std::cout << response->message << '\n';
    return response->success ? 0 : 3;
}

} // namespace

int main(const int argc, char** argv) {
    if (argc < 2) {
        print_usage(std::cout);
        return 0;
    }

    const std::string command(argv[1]);
    if (command == "--help" || command == "help") {
        print_usage(std::cout);
        return 0;
    }
    if (command == "--version" || command == "version") {
        std::cout << "AutoMindAI DevAgent " << AUTOMINDAI_VERSION << '\n';
        return 0;
    }

    Options options;
    std::string error;
    if (!parse_options(argc, argv, 2, options, error)) {
        std::cerr << error << '\n';
        print_usage(std::cerr);
        return 2;
    }

    if (command != "run" && command != "snapshot" && command != "audit" &&
        command != "offline-audit" && !options.workspace_directory.empty()) {
        std::cerr << "--workspace is supported only by run, snapshot, audit and offline-audit" << std::endl;
        return 2;
    }
    if (command == "snapshot") {
        if (options.workspace_directory.empty() || !options.type.empty() ||
            !options.id.empty() || !options.payload.empty() ||
            options.priority != "normal") {
            std::cerr << "snapshot requires only --workspace PATH" << std::endl;
            return 2;
        }
        std::string snapshot_error;
        const auto audit = automindai::rust_evolution::inspect_workspace(
            options.workspace_directory, [] { return false; }, [] { return true; },
            snapshot_error);
        if (!audit) {
            std::cerr << snapshot_error << std::endl;
            return 1;
        }
        std::cout << audit->snapshot_id << std::endl;
        return 0;
    }
    if (command == "offline-audit") {
        if (options.workspace_directory.empty() || !options.type.empty() ||
            !options.id.empty() || !options.payload.empty() ||
            options.priority != "normal") {
            std::cerr << "offline-audit requires --workspace and accepts only --data-dir" << std::endl;
            return 2;
        }
        std::string audit_error;
        const auto audit = automindai::rust_evolution::inspect_workspace(
            options.workspace_directory, [] { return false; }, [] { return true; },
            audit_error);
        if (!audit) {
            std::cerr << audit_error << std::endl;
            return 1;
        }
        if (!automindai::rust_evolution::verify_workspace_snapshot(
                options.workspace_directory, audit->snapshot_id,
                [] { return false; }, [] { return true; }, audit_error)) {
            std::cerr << "Offline audit source verification failed: "
                      << audit_error << std::endl;
            return 1;
        }
        automindai::AdaptiveWorkspace adaptive_workspace({options.data_directory});
        (void)adaptive_workspace.initialize();
        constexpr std::uint64_t maximum_report_bytes = 4ULL * 1024ULL * 1024ULL;
        if (!adaptive_workspace.can_allocate(maximum_report_bytes)) {
            std::cerr << "Adaptive workspace budget does not allow another audit artifact" << std::endl;
            return 1;
        }
        const auto report_directory = adaptive_workspace.in_progress_directory() /
            "rust-evolution-reports";
        if (!automindai::rust_evolution::write_audit_report(
                report_directory, *audit, audit_error)) {
            std::cerr << audit_error << std::endl;
            return 1;
        }
        const auto verified = automindai::rust_evolution::verify_audit_artifact(
            report_directory, *audit, [] { return false; }, [] { return true; },
            audit_error);
        if (!verified) {
            std::cerr << "Offline audit artifact verification failed: "
                      << audit_error << std::endl;
            return 1;
        }
        std::cout << "Offline read-only audit completed and verified. Snapshot: "
                  << audit->snapshot_id << "\nReport: "
                  << (report_directory / (audit->snapshot_id + ".md")).string()
                  << std::endl;
        return 0;
    }
    if (command == "audit") {
        if (options.workspace_directory.empty() || !options.type.empty() ||
            !options.payload.empty()) {
            std::cerr << "audit requires --workspace and accepts only --id, --priority and --data-dir" << std::endl;
            return 2;
        }
        const auto priority = parse_priority(options.priority);
        if (!priority) {
            std::cerr << "priority must be low, normal, high or critical" << std::endl;
            return 2;
        }
        std::string snapshot_error;
        const auto audit = automindai::rust_evolution::inspect_workspace(
            options.workspace_directory, [] { return false; }, [] { return true; },
            snapshot_error);
        if (!audit) {
            std::cerr << snapshot_error << std::endl;
            return 1;
        }
        automindai::RuntimeControlRequest request;
        request.command = automindai::RuntimeControlCommand::Enqueue;
        request.type = "rust_evolution.audit";
        request.id = options.id.empty() ? audit->snapshot_id : options.id;
        request.payload = "v=1\nop=audit\nsnapshot=" + audit->snapshot_id + "\n";
        request.priority = *priority;
        return send_control_request(options, request);
    }
    if (command == "run") {
        if (!options.type.empty() || !options.id.empty() ||
            !options.payload.empty() || options.priority != "normal" ||
            !options.title.empty() || !options.evidence_source.empty() ||
            !options.evidence_observation.empty() || !options.step_id.empty() ||
            !options.step_description.empty()) {
            std::cerr << "run accepts only --data-dir, --workspace, --apsds-domain, --control-socket and --allow-client-uid" << std::endl;
            return 2;
        }
        try {
            return run_service(options);
        } catch (const std::exception& exception) {
            std::cerr << "Runtime startup failed: " << exception.what() << '\n';
            return 1;
        }
    }

    automindai::RuntimeControlRequest request;
    if (command == "status") {
        request.command = automindai::RuntimeControlCommand::Status;
    } else if (command == "quarantine") {
        if (!options.type.empty() || !options.id.empty() || !options.payload.empty() ||
            options.priority != "normal") {
            std::cerr << "quarantine accepts only --data-dir\n";
            return 2;
        }
        request.command = automindai::RuntimeControlCommand::QuarantinedTasks;
    } else if (command == "restart") {
        request.command = automindai::RuntimeControlCommand::Restart;
    } else if (command == "stop") {
        request.command = automindai::RuntimeControlCommand::Stop;
    } else if (command == "goals") {
        if (!options.type.empty() || !options.id.empty() || !options.payload.empty() ||
            options.priority!="normal" || !options.title.empty() || !options.evidence_source.empty() ||
            !options.evidence_observation.empty() || !options.step_id.empty() ||
            !options.step_description.empty()) {
            std::cerr << "goals accepts only --data-dir\n"; return 2;
        }
        request.command = automindai::RuntimeControlCommand::ApsdsGoals;
    } else if (command == "authorize") {
        if (options.id.empty() || options.type.empty() || !options.payload.empty() ||
            options.priority!="normal") {
            std::cerr << "authorize requires --id GOAL_ID and --type STEP_ID\n"; return 2;
        }
        request.command = automindai::RuntimeControlCommand::ApsdsAuthorizeStep;
        request.id=options.id; request.type=options.type;
    } else if (command == "goal-submit") {
        if (options.id.empty() || options.type.empty() || options.title.empty() ||
            options.evidence_source.empty() || options.evidence_observation.empty() ||
            options.step_id.empty() || options.step_description.empty() ||
            !options.payload.empty() || options.priority!="normal" ||
            (options.requires_approval!="0" && options.requires_approval!="1")) {
            std::cerr << "goal-submit is missing required fields or has invalid flags\n"; return 2;
        }
        unsigned goal_priority=0, resource_units=0;
        if (!parse_bounded_unsigned(options.goal_priority,100U,goal_priority) ||
            !parse_bounded_unsigned(options.resources,100U,resource_units) || resource_units==0U) {
            std::cerr << "goal priority must be 0..100 and resources 1..100\n"; return 2;
        }
        if (options.risk!="internal" && options.risk!="external" &&
            options.risk!="irreversible" && options.risk!="safety-critical") {
            std::cerr << "invalid APSDS risk\n"; return 2;
        }
        request.command=automindai::RuntimeControlCommand::ApsdsSubmitGoal;
        request.id=options.id; request.type=options.type;
        request.payload="v=1\ntitle_hex="+hex_encode(options.title)+
            "\npriority="+std::to_string(goal_priority)+
            "\nresources="+std::to_string(resource_units)+
            "\nrisk="+options.risk+
            "\nevidence_source_hex="+hex_encode(options.evidence_source)+
            "\nevidence_observation_hex="+hex_encode(options.evidence_observation)+
            "\nstep_id_hex="+hex_encode(options.step_id)+
            "\nstep_description_hex="+hex_encode(options.step_description)+
            "\nrequires_approval="+options.requires_approval+"\n";
    } else if (command == "enqueue") {
        request.command = automindai::RuntimeControlCommand::Enqueue;
        if (options.type.empty() || options.id.empty()) {
            std::cerr << "enqueue requires --type and --id\n";
            return 2;
        }
        const auto priority = parse_priority(options.priority);
        if (!priority) {
            std::cerr << "priority must be low, normal, high or critical\n";
            return 2;
        }
        request.type = options.type;
        request.id = options.id;
        request.payload = options.payload;
        request.priority = *priority;
    } else if (command == "task") {
        request.command = automindai::RuntimeControlCommand::TaskStatus;
        if (options.type.empty() || options.id.empty()) {
            std::cerr << "task requires --type and --id\n";
            return 2;
        }
        if (!options.payload.empty() || options.priority != "normal") {
            std::cerr << "task accepts only --type, --id and --data-dir\n";
            return 2;
        }
        request.type = options.type;
        request.id = options.id;
    } else if (command == "cancel") {
        request.command = automindai::RuntimeControlCommand::CancelTask;
        if (options.type.empty() || options.id.empty()) {
            std::cerr << "cancel requires --type and --id\n";
            return 2;
        }
        if (!options.payload.empty() || options.priority != "normal") {
            std::cerr << "cancel accepts only --type, --id and --data-dir\n";
            return 2;
        }
        request.type = options.type;
        request.id = options.id;
    } else {
        std::cerr << "Unknown command: " << command << '\n';
        print_usage(std::cerr);
        return 2;
    }

    if (command != "enqueue" && command != "task" && command != "cancel" &&
        command != "authorize" && command != "goal-submit" &&
        (!options.type.empty() || !options.id.empty() ||
         !options.payload.empty() || options.priority != "normal")) {
        std::cerr << command << " accepts only --data-dir\n";
        return 2;
    }
    return send_control_request(options, request);
}
