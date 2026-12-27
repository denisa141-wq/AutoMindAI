#include "automindai/rust_evolution_qa.hpp"
#include "automindai/rust_evolution_source_qa.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;

namespace {
void write_file(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(value.data(), static_cast<std::streamsize>(value.size()));
    assert(output.good());
}

std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
}

int main() {
    const auto suffix = std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = fs::temp_directory_path() / ("automindai_rust_qa_" + suffix);
    const auto workspace = root / "workspace";
    const auto reports = root / "reports";
    write_file(workspace / "CMakeLists.txt",
        "cmake_minimum_required(VERSION 3.20)\n"
        "project(qa_fixture LANGUAGES CXX)\n"
        "add_library(core src/core.cpp)\n");
    write_file(workspace / "src/core.cpp", "int core() { return 7; }\n");

    std::string error;
    const auto audit = automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error);
    assert(audit && error.empty());
    assert(automindai::rust_evolution::verify_workspace_snapshot(
        workspace, audit->snapshot_id, [] { return false; }, [] { return true; }, error));
    assert(automindai::rust_evolution::write_audit_report(reports, *audit, error));

    const auto verified = automindai::rust_evolution::verify_audit_artifact(
        reports, *audit, [] { return false; }, [] { return true; }, error);
    assert(verified && error.empty());
    assert(verified->snapshot_id == audit->snapshot_id);
    assert(verified->report_bytes == audit->markdown.size());
    assert(verified->verified_sections == 9U);

    const auto report_path = reports / (audit->snapshot_id + ".md");
    const auto original = read_file(report_path);
    write_file(report_path, original + "\n# injected content\n");
    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, *audit, [] { return false; }, [] { return true; }, error));
    assert(!error.empty());

    write_file(report_path, original);
    auto malformed = *audit;
    const auto heading = malformed.markdown.find("## Safety boundary");
    assert(heading != std::string::npos);
    malformed.markdown.erase(heading);
    write_file(report_path, malformed.markdown);
    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, malformed, [] { return false; }, [] { return true; }, error));

    write_file(report_path, original);
    auto wrong_snapshot = *audit;
    wrong_snapshot.snapshot_id = "0000000000000000";
    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, wrong_snapshot, [] { return false; }, [] { return true; }, error));

    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, *audit, [] { return true; }, [] { return true; }, error));
    assert(error.find("cancelled") != std::string::npos);
    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, *audit, [] { return false; }, [] { return false; }, error));

    auto oversized = *audit;
    oversized.markdown.assign(4U * 1024U * 1024U + 1U, 'x');
    assert(!automindai::rust_evolution::verify_audit_artifact(
        reports, oversized, [] { return false; }, [] { return true; }, error));

    std::error_code ec;
    const auto outside_report = root / "outside-report.md";
    write_file(outside_report, original);
    fs::remove(report_path, ec);
    fs::create_symlink(outside_report, report_path, ec);
    if (!ec) {
        assert(!automindai::rust_evolution::verify_audit_artifact(
            reports, *audit, [] { return false; }, [] { return true; }, error));
        fs::remove(report_path, ec);
    }
    ec.clear();
    write_file(report_path, original);

    const auto linked_reports = root / "reports-link";
    fs::create_directory_symlink(reports, linked_reports, ec);
    if (!ec) {
        assert(!automindai::rust_evolution::verify_audit_artifact(
            linked_reports, *audit, [] { return false; }, [] { return true; }, error));
        fs::remove(linked_reports, ec);
    }

    assert(read_file(workspace / "src/core.cpp") == "int core() { return 7; }\n");
    write_file(workspace / "src/core.cpp", "int core() { return 8; }\n");
    assert(!automindai::rust_evolution::verify_workspace_snapshot(
        workspace, audit->snapshot_id, [] { return false; }, [] { return true; }, error));
    write_file(workspace / "src/core.cpp", "int core() { return 7; }\n");
    assert(automindai::rust_evolution::verify_workspace_snapshot(
        workspace, audit->snapshot_id, [] { return false; }, [] { return true; }, error));
    assert(!automindai::rust_evolution::verify_workspace_snapshot(
        workspace, audit->snapshot_id, [] { return true; }, [] { return true; }, error));
    fs::remove_all(root, ec);
    assert(!ec);
    return 0;
}
