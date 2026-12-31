#include "automindai/adaptive_workspace.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <stdexcept>

int main() {
    namespace fs = std::filesystem;
    const auto root = automindai::test_support::unique_temp_path("automindai-adaptive-workspace-test");
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root);
    automindai::AdaptiveWorkspace workspace({
        root, 15.0, 25.0, 1ULL, 1024ULL * 1024ULL * 1024ULL});
    const auto status = workspace.initialize();
    assert(status.root == fs::canonical(root / "self-development"));
    assert(fs::is_directory(status.root / "knowledge"));
    assert(fs::is_directory(status.root / "experiments"));
    assert(fs::is_directory(status.root / "checkpoints"));
    assert(fs::is_directory(status.root / "builds"));
    assert(fs::is_directory(status.root / "test-results"));
    assert(fs::is_directory(status.root / "reports"));
    assert(fs::is_directory(status.root / "cache"));
    assert(fs::is_directory(workspace.verified_directory()));
    assert(fs::is_directory(workspace.in_progress_directory()));
    assert(fs::is_directory(workspace.review_directory()));
    assert(fs::is_directory(workspace.rejected_directory()));
    assert(fs::is_directory(workspace.archive_directory()));
    assert(fs::is_regular_file(status.root / "workspace-status.txt"));
    assert(status.filesystem_capacity_bytes > 0);
    assert(status.filesystem_available_bytes > 0);
    assert(status.budget_bytes <= status.filesystem_available_bytes);
    assert(status.remaining_budget_bytes <= status.budget_bytes);
    assert(workspace.can_allocate(1));
    {
        std::ofstream sample(status.root / "knowledge" / "sample.txt");
        sample << "persisted learning note";
    }
    const auto after_write = workspace.refresh();
    assert(after_write.current_usage_bytes > 0);
    assert(after_write.remaining_budget_bytes < status.remaining_budget_bytes);
    assert(status.budget_bytes <= 1024ULL * 1024ULL * 1024ULL);
    const auto refreshed = workspace.refresh();
    assert(refreshed.root == status.root);

    bool rejected = false;
    try {
        automindai::AdaptiveWorkspace invalid({root, 95.0, 25.0, 1, 100});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    const auto candidate = workspace.in_progress_directory() / "candidate.cpp";
    {
        std::ofstream source(candidate);
        source << "int candidate() { return 42; }\n";
    }
    std::string promotion_error;
    automindai::VerificationEvidence incomplete{true, false, true, "snapshot-1"};
    assert(!workspace.promote_verified("candidate.cpp", incomplete, promotion_error));
    assert(fs::exists(candidate));
    assert(!fs::exists(workspace.verified_directory() / "candidate.cpp"));

    automindai::VerificationEvidence complete{true, true, true, "snapshot-1"};
    assert(workspace.promote_verified("candidate.cpp", complete, promotion_error));
    assert(!fs::exists(candidate));
    assert(fs::is_regular_file(workspace.verified_directory() / "candidate.cpp"));
    assert(fs::is_regular_file(
        workspace.verified_directory() / "candidate.cpp.verification.txt"));
    assert(!workspace.promote_verified("../candidate.cpp", complete, promotion_error));
    const auto outside = root / "outside";
    fs::create_directories(outside);
    { std::ofstream outside_file(outside / "escape.cpp"); outside_file << "unsafe"; }
    fs::create_directory_symlink(outside,
        workspace.in_progress_directory() / "linked-outside", error);
    if (!error) {
        assert(!workspace.promote_verified("linked-outside/escape.cpp", complete, promotion_error));
    }
    const auto directory_candidate = workspace.in_progress_directory() / "directory-candidate";
    fs::create_directories(directory_candidate);
    fs::create_symlink(outside / "escape.cpp", directory_candidate / "linked.cpp", error);
    if (!error) {
        assert(!workspace.promote_verified("directory-candidate", complete, promotion_error));
    }
    assert(fs::exists(directory_candidate));
    assert(!workspace.promote_verified("candidate2.cpp",
        automindai::VerificationEvidence{true, true, true, "bad\nsnapshot"},
        promotion_error));

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    const auto external_verified = automindai::test_support::unique_temp_path("automindai-adaptive-workspace-verified-escape");
    fs::remove_all(external_verified, error);
    error.clear();
    fs::create_directories(external_verified, error);
    assert(!error);

    const auto verified_link = workspace.verified_directory() / "linked-parent";
    fs::create_directory_symlink(external_verified, verified_link, error);
    assert(!error);
    const auto linked_source_parent = workspace.in_progress_directory() / "linked-parent";
    fs::create_directories(linked_source_parent);
    {
        std::ofstream linked_source(linked_source_parent / "escape.cpp");
        assert(linked_source);
        linked_source << "unsafe";
    }
    assert(!workspace.promote_verified("linked-parent/escape.cpp", complete, promotion_error));
    assert(fs::exists(linked_source_parent / "escape.cpp"));
    assert(!fs::exists(external_verified / "escape.cpp"));
    fs::remove(verified_link, error);
    assert(!error);
    fs::remove_all(linked_source_parent, error);
    assert(!error);

    const auto candidate3 = workspace.in_progress_directory() / "candidate3.cpp";
    { std::ofstream candidate_file(candidate3); assert(candidate_file); candidate_file << "safe"; }
    const auto dangling_target = external_verified / "missing-evidence";
    const auto dangling_evidence = workspace.verified_directory() /
        "candidate3.cpp.verification.txt";
    fs::create_symlink(dangling_target, dangling_evidence, error);
    assert(!error);
    assert(!workspace.promote_verified("candidate3.cpp", complete, promotion_error));
    assert(fs::exists(candidate3));
    assert(!fs::exists(dangling_target));
    fs::remove(dangling_evidence, error);
    assert(!error);

    const auto external_source_root = external_verified / "source-root";
    fs::create_directories(external_source_root, error);
    assert(!error);
    { std::ofstream external_source(external_source_root / "root-escape.cpp");
      assert(external_source); external_source << "unsafe"; }
    const auto original_source_root = workspace.in_progress_directory();
    const auto saved_source_root = original_source_root.string() + "-saved";
    fs::rename(original_source_root, saved_source_root, error);
    assert(!error);
    fs::create_directory_symlink(external_source_root, original_source_root, error);
    assert(!error);
    assert(!workspace.promote_verified("root-escape.cpp", complete, promotion_error));
    assert(fs::exists(external_source_root / "root-escape.cpp"));
    fs::remove(original_source_root, error);
    assert(!error);
    fs::rename(saved_source_root, original_source_root, error);
    assert(!error);

    const std::string long_name = std::string(220, 'x') + ".cpp";
    { std::ofstream long_source(workspace.in_progress_directory() / long_name);
      assert(long_source); long_source << "safe"; }
    assert(!workspace.promote_verified(long_name, complete, promotion_error));
    assert(fs::exists(workspace.in_progress_directory() / long_name));
    assert(!fs::exists(workspace.verified_directory() / long_name));
    fs::remove_all(external_verified, error);
    assert(!error);

    const auto escaped_root = automindai::test_support::unique_temp_path("automindai-adaptive-workspace-root-escape");
    fs::remove_all(escaped_root, error);
    error.clear();
    fs::create_directories(escaped_root, error);
    assert(!error);
    fs::remove_all(root / "self-development", error);
    assert(!error);
    fs::create_directory_symlink(escaped_root, root / "self-development", error);
    assert(!error);
    bool root_symlink_rejected = false;
    try {
        automindai::AdaptiveWorkspace escaped({root, 15.0, 25.0, 1ULL,
            1024ULL * 1024ULL * 1024ULL});
        (void)escaped.initialize();
    } catch (const std::runtime_error&) {
        root_symlink_rejected = true;
    }
    assert(root_symlink_rejected);
    assert(!fs::exists(escaped_root / "knowledge"));
    fs::remove_all(root, error);
    fs::remove_all(escaped_root, error);
#else
    fs::remove_all(root, error);
#endif
    return 0;
}
