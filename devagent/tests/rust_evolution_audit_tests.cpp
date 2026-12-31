#include "automindai/rust_evolution_audit.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
#include <chrono>
#include <thread>

namespace {
void write_file(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << content;
    assert(output.good());
}
}

int main() {
    const auto stage = [](const char* name) { std::cerr << "AUDIT_TEST_STAGE " << name << std::endl; };
    stage("start");
    namespace fs = std::filesystem;
    const auto root = automindai::test_support::unique_temp_path(
        "automindai_rust_audit_tests");
    std::error_code ec;
    stage("cleanup");
    const auto workspace = root / "workspace";
    const auto reports = root / "reports";
    write_file(workspace / "CMakeLists.txt",
        "cmake_minimum_required(VERSION 3.20)\n"
        "project(sample LANGUAGES CXX)\n"
        "add_library(core src/main.cpp)\n"
        "find_package(SQLite3 REQUIRED)\n"
        "target_link_libraries(core SQLite::SQLite3)\n"
        "enable_testing()\n"
        "add_test(NAME smoke COMMAND smoke)\n");
    write_file(workspace / "src/main.cpp", "#include <vector>\nextern \"C\" int c_api();\nint main(){return c_api();}\n");
    write_file(workspace / "src/lib.rs", "use std::fmt;\npub fn stable() -> bool { true }\n");
    write_file(workspace / "tools/audit.py", "import json\nprint('read only')\n");
    write_file(workspace / "tests/test_contract.py", "def test_contract(): pass\n");
    write_file(workspace / "Cargo.toml", "[package]\nname = \"sample\"\n\n[dependencies]\nserde = \"1\"\n");

    // Generated build trees and interpreter caches must not be reported as source/tests.
    write_file(workspace / "build-audit/CMakeFiles/fake_tests.dir/test_object.cpp.o", "object");
    write_file(workspace / "cmake-build-release/tests/test_generated.cpp", "generated");
    write_file(workspace / ".pytest_cache/v/cache/nodeids", "[]");
    write_file(workspace / "src/__pycache__/test_generated.pyc", "bytecode");

    std::string error;
    stage("missing-workspace-diagnostic");
    const auto missing_workspace = root / "missing-workspace";
    assert(!automindai::rust_evolution::inspect_workspace(
        missing_workspace, [] { return false; }, [] { return true; }, error));
    assert(error.find(missing_workspace.string()) != std::string::npos);
    assert(error.find("code ") != std::string::npos);

    stage("initial-inspect");
    const auto audit = automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error);
    assert(audit);
    assert(error.empty());
    assert(audit->snapshot_id.size() == 16);
    assert(audit->markdown.find("C++") != std::string::npos);
    assert(audit->markdown.find("Rust") != std::string::npos);
    assert(audit->markdown.find("core") != std::string::npos);
    assert(audit->markdown.find("SQLite3") != std::string::npos);
    assert(audit->markdown.find("src/main.cpp") != std::string::npos);
    assert(audit->markdown.find("Components") != std::string::npos);
    assert(audit->markdown.find("src/main.cpp -> vector") != std::string::npos);
    assert(audit->markdown.find("tools/audit.py -> python:json") != std::string::npos);
    assert(audit->markdown.find("src/lib.rs -> rust:std::fmt") != std::string::npos);
    assert(audit->markdown.find("Cargo -> serde") != std::string::npos);
    assert(audit->markdown.find("build-audit") == std::string::npos);
    assert(audit->markdown.find("cmake-build-release") == std::string::npos);
    assert(audit->markdown.find(".pytest_cache") == std::string::npos);
    assert(audit->markdown.find("__pycache__") == std::string::npos);
    stage("write-report-first");
    assert(automindai::rust_evolution::write_audit_report(reports, *audit, error));
    assert(fs::exists(reports / (audit->snapshot_id + ".md")));
    stage("write-report-idempotent");
    assert(automindai::rust_evolution::write_audit_report(reports, *audit, error));

    automindai::ScheduledTask task;
    task.id = "rust_evolution.audit/snapshot-1";
    task.payload = "v=1\nop=audit\nsnapshot=" + audit->snapshot_id + "\n";
    const auto handler = automindai::rust_evolution::make_audit_handler(workspace, reports);
    stage("handler-valid");
    assert(handler(task, [] { return false; }, [] { return true; }));
    std::ifstream original_source(workspace / "src/main.cpp", std::ios::binary);
    const std::string original_contents((std::istreambuf_iterator<char>(original_source)), {});
    original_source.close();
    assert(original_contents == "#include <vector>\nextern \"C\" int c_api();\nint main(){return c_api();}\n");
    task.payload = "v=1\nop=audit\nsnapshot=stale-snapshot\n";
    assert(!handler(task, [] { return false; }, [] { return true; }));
    task.payload = "v=2\nop=audit\nsnapshot=invalid\n";
    assert(!handler(task, [] { return false; }, [] { return true; }));
    task.payload = "v=1\nop=audit\nsnapshot=" + audit->snapshot_id + "\n";
    assert(!handler(task, [] { return true; }, [] { return true; }));
    assert(!handler(task, [] { return false; }, [] { return false; }));

    stage("source-mutation");
    write_file(workspace / "src/main.cpp", "int main(){ return 1; }\n");
    const auto changed = automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error);
    assert(changed && changed->snapshot_id != audit->snapshot_id);
    assert(!handler(task, [] { return false; }, [] { return true; }));

    const auto outside_source = root / "outside.cpp";
    write_file(outside_source, "extern \"C\" int secret_api();\n");
    const auto linked_source = workspace / "src/outside.cpp";
    stage("source-symlink");
    fs::create_symlink(outside_source, linked_source, ec);
    if (!ec) {
        const auto without_symlink = automindai::rust_evolution::inspect_workspace(
            workspace, [] { return false; }, [] { return true; }, error);
        assert(without_symlink);
        assert(without_symlink->markdown.find("outside.cpp") == std::string::npos);
    }
    // Symlink creation may be unavailable on Windows runners without Developer Mode.
    // Do not carry that expected platform error into later cleanup operations.
    ec.clear();

    const auto symlink_root = root / "workspace-link";
    stage("root-symlink");
    fs::create_directory_symlink(workspace, symlink_root, ec);
    if (!ec) {
        assert(!automindai::rust_evolution::inspect_workspace(
            symlink_root, [] { return false; }, [] { return true; }, error));
        fs::remove(symlink_root, ec);
        if (ec) {
            std::cerr << "Cannot remove workspace symlink: " << ec.message() << std::endl;
            return 1;
        }
    }
    ec.clear();

    stage("source-size-boundary");
    const auto boundary_source = workspace / "src/boundary.cpp";
    write_file(boundary_source, std::string(2U * 1024U * 1024U, 'x'));
    const auto boundary_audit = automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error);
    assert(boundary_audit);
    fs::remove(boundary_source, ec);
    assert(!ec);

    stage("oversized-vendor-source");
    const auto vendor_source = workspace / "third_party/sqlite3.c";
    fs::create_directories(vendor_source.parent_path());
    { std::ofstream output(vendor_source, std::ios::binary); assert(output.good()); }
    fs::resize_file(vendor_source, 2U * 1024U * 1024U + 1U);
    const auto vendor_audit = automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error);
    assert(vendor_audit);
    assert(vendor_audit->markdown.find(
        "- Oversized vendored files inventoried by path/size only: 1") != std::string::npos);
    assert(vendor_audit->markdown.find("third_party/sqlite3.c") == std::string::npos);
    assert(automindai::rust_evolution::write_audit_report(reports, *vendor_audit, error));
    const auto vendor_handler = automindai::rust_evolution::make_audit_handler(workspace, reports);
    task.payload = "v=1\nop=audit\nsnapshot=" + vendor_audit->snapshot_id + "\n";
    assert(vendor_handler(task, [] { return false; }, [] { return true; }));
    fs::remove(vendor_source, ec);
    assert(!ec);

    stage("oversized-source");
    const auto oversized_source = workspace / "src/oversized.cpp";
    write_file(oversized_source,
        std::string(2U * 1024U * 1024U + 1U, 'x'));
    assert(!automindai::rust_evolution::inspect_workspace(
        workspace, [] { return false; }, [] { return true; }, error));
    assert(!error.empty());
    fs::remove(oversized_source, ec);
    assert(!ec);

    ec.clear();
    // Windows runners can briefly retain newly-created test files while endpoint
    // protection scans them. Retry bounded cleanup on transient sharing violations.
    for (int attempt = 0; attempt < 20; ++attempt) {
        fs::remove_all(root, ec);
        if (!ec) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        ec.clear();
    }
    if (ec) {
        std::cerr << "Cannot clean audit test workspace after retries: "
                  << ec.message() << std::endl;
        return 1;
    }
    assert(!fs::exists(root));
    return 0;
}
