#include "learning/sandbox_manager.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

#include "test_temp_directory.hpp"
int main() {
    namespace fs = std::filesystem;
    using automind::learning::SandboxManager;

    const auto base = automindai::test_support::unique_temp_path("automindai-sandbox-manager-tests");
    std::error_code ec;
    fs::remove_all(base, ec);

    SandboxManager manager(base / "sandbox");
    std::string error;
    assert(manager.initialize(&error));
    const auto workspace = manager.create_workspace("task_001", &error);
    assert(workspace.has_value());
    assert(fs::is_directory(*workspace));
    assert(!manager.create_workspace("task_001", &error));
    assert(!manager.create_workspace("../escape", &error));
    assert(!manager.resolve("../outside", &error));
    assert(!manager.resolve(fs::absolute(base / "outside"), &error));

    const auto file = manager.resolve(fs::path("task_001") / "notes.txt", &error);
    assert(file.has_value());
    {
        std::ofstream output(*file);
        output << "sandbox";
    }
    const auto usage = manager.usage();
    assert(usage.complete);
    assert(usage.file_count == 1U);
    assert(usage.used_bytes == 7U);

    const auto decision = manager.may_allocate(1U);
    assert(decision.allowed);
    const auto huge = manager.may_allocate(20ULL * 1024ULL * 1024ULL * 1024ULL);
    assert(!huge.allowed);

    // A symlink pointing outside the root must never be accepted as a path.
    const auto outside = base / "outside";
    fs::create_directories(outside, ec);
    fs::create_directory_symlink(outside, base / "sandbox" / "escape_link", ec);
    if (!ec) {
        assert(!manager.resolve(fs::path("escape_link") / "payload.bin", &error));
    }

    fs::remove_all(base, ec);
    return 0;
}
