#include "automindai/rust_evolution_qa.hpp"
#include "automindai/rust_evolution_task.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <system_error>
#include <vector>

namespace automindai::rust_evolution {
namespace {

constexpr std::size_t kSourceQaMaxFiles = 20000U;
constexpr std::uintmax_t kSourceQaMaxFileBytes = 2U * 1024U * 1024U;
constexpr std::uintmax_t kSourceQaMaxTotalBytes = 128U * 1024U * 1024U;

bool qa_excluded_directory(const std::string& name) {
    constexpr std::array<std::string_view, 16> names{
        ".git", ".hg", ".svn", "build", "out", "target", "node_modules",
        ".venv", "venv", "dist", ".cache", ".pytest_cache", "__pycache__",
        ".mypy_cache", ".ruff_cache", "CMakeFiles"
    };
    if (std::find(names.begin(), names.end(), name) != names.end()) return true;
    return name.rfind("build-", 0U) == 0U ||
           name.rfind("build_", 0U) == 0U ||
           name.rfind("cmake-build-", 0U) == 0U;
}

bool qa_vendor_path(const std::filesystem::path& path) {
    if (!path.has_parent_path()) return false;
    const auto first = path.begin();
    if (first == path.end()) return false;
    const auto name = first->string();
    return name == "third_party" || name == "vendor" || name == "vendors" ||
           name == "external" || name == "deps" || name == "_deps";
}

std::string qa_extension(const std::filesystem::path& path) {
    auto value = path.extension().string();
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool qa_source_or_build_file(const std::filesystem::path& path) {
    const auto ext = qa_extension(path);
    constexpr std::array<std::string_view, 20> source_extensions{
        ".c", ".h", ".cc", ".cpp", ".cxx", ".hpp", ".hh", ".hxx",
        ".rs", ".py", ".java", ".kt", ".kts", ".go", ".cs", ".js",
        ".jsx", ".ts", ".tsx", ".swift"
    };
    if (std::find(source_extensions.begin(), source_extensions.end(), ext) !=
        source_extensions.end() || ext == ".m" || ext == ".mm") return true;
    const auto name = path.filename().string();
    return name == "CMakeLists.txt" || name == "Cargo.toml" ||
        name == "Cargo.lock" || name == "Makefile" || name == "meson.build" ||
        name == "pyproject.toml" || ext == ".cmake" ||
        name == "build.gradle" || name == "build.gradle.kts";
}

void qa_hash(std::uint64_t& value, std::string_view bytes) {
    for (const unsigned char byte : bytes) {
        value ^= byte;
        value *= 1099511628211ULL;
    }
}

bool qa_checkpoint(const RuntimeService::CancellationProbe& cancelled,
                   const RuntimeService::PauseCheckpoint& pause,
                   std::string& error) {
    try {
        if (cancelled && cancelled()) {
            error = "Independent source QA cancelled";
            return false;
        }
        if (pause && !pause()) {
            error = "Independent source QA paused or cancelled";
            return false;
        }
    } catch (...) {
        error = "Independent source QA control callback failed";
        return false;
    }
    return true;
}

bool qa_path_is_beneath(const std::filesystem::path& root,
                        const std::filesystem::path& candidate) {
    auto root_it = root.begin();
    auto candidate_it = candidate.begin();
    for (; root_it != root.end(); ++root_it, ++candidate_it) {
        if (candidate_it == candidate.end() || *root_it != *candidate_it) return false;
    }
    return candidate_it != candidate.end();
}

} // namespace

bool verify_workspace_snapshot(
    const std::filesystem::path& workspace,
    const std::string& expected_snapshot_id,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause,
    std::string& error) {
    error.clear();
    if (workspace.empty() || !valid_snapshot_id(expected_snapshot_id)) {
        error = "Independent source QA input is invalid";
        return false;
    }
    if (!qa_checkpoint(cancelled, pause, error)) return false;

    std::error_code ec;
    const auto absolute = std::filesystem::absolute(workspace, ec).lexically_normal();
    if (ec) {
        error = "Independent source QA cannot resolve workspace";
        return false;
    }
    const auto root_status = std::filesystem::symlink_status(absolute, ec);
    if (ec || std::filesystem::is_symlink(root_status) ||
        !std::filesystem::is_directory(root_status)) {
        error = "Independent source QA requires a real workspace directory";
        return false;
    }
    const auto root = std::filesystem::canonical(absolute, ec);
    if (ec) {
        error = "Independent source QA cannot canonicalize workspace";
        return false;
    }

    std::vector<std::filesystem::path> entries;
    std::filesystem::recursive_directory_iterator current(
        root, std::filesystem::directory_options::none, ec), end;
    if (ec) {
        error = "Independent source QA cannot enumerate workspace";
        return false;
    }
    while (current != end) {
        if (!qa_checkpoint(cancelled, pause, error)) return false;
        const auto status = current->symlink_status(ec);
        if (ec) {
            error = "Independent source QA cannot inspect workspace entry";
            return false;
        }
        if (std::filesystem::is_symlink(status)) {
            current.disable_recursion_pending();
        } else if (std::filesystem::is_directory(status)) {
            if (qa_excluded_directory(current->path().filename().string()))
                current.disable_recursion_pending();
        } else if (std::filesystem::is_regular_file(status)) {
            entries.push_back(current->path());
            if (entries.size() > kSourceQaMaxFiles) {
                error = "Independent source QA exceeds the 20000-file limit";
                return false;
            }
        }
        current.increment(ec);
        if (ec) {
            error = "Independent source QA enumeration failed";
            return false;
        }
    }
    std::sort(entries.begin(), entries.end());

    std::uint64_t fingerprint = 14695981039346656037ULL;
    std::uintmax_t total_bytes = 0;
    for (const auto& entry : entries) {
        if (!qa_checkpoint(cancelled, pause, error)) return false;
        const auto relative = std::filesystem::relative(entry, root, ec);
        if (ec || relative.empty() || relative.is_absolute()) {
            error = "Independent source QA encountered an invalid relative path";
            return false;
        }
        for (const auto& component : relative) {
            if (component == "." || component == "..") {
                error = "Independent source QA rejected path traversal";
                return false;
            }
        }
        const auto before_status = std::filesystem::symlink_status(entry, ec);
        if (ec || std::filesystem::is_symlink(before_status) ||
            !std::filesystem::is_regular_file(before_status)) {
            error = "Independent source QA rejected a changed or linked file";
            return false;
        }
        const auto canonical_entry = std::filesystem::canonical(entry, ec);
        if (ec || !qa_path_is_beneath(root, canonical_entry)) {
            error = "Independent source QA detected a path outside the workspace";
            return false;
        }
        const auto size = std::filesystem::file_size(entry, ec);
        if (ec) {
            error = "Independent source QA cannot determine file size";
            return false;
        }
        const auto relative_text = relative.generic_string();
        qa_hash(fingerprint, relative_text);
        qa_hash(fingerprint, std::string_view{"\0", 1});
        qa_hash(fingerprint, std::to_string(size));
        qa_hash(fingerprint, std::string_view{"\n", 1});

        // Match the producer's bounded policy: oversized vendored files are
        // inventoried by path/size only and are not parsed or read.
        if (qa_vendor_path(relative) && size > kSourceQaMaxFileBytes) continue;
        if (!qa_source_or_build_file(entry)) continue;
        if (size > kSourceQaMaxFileBytes || size > kSourceQaMaxTotalBytes ||
            total_bytes > kSourceQaMaxTotalBytes - size) {
            error = "Independent source QA exceeds the bounded source read budget";
            return false;
        }
        std::ifstream input(entry, std::ios::binary);
        if (!input) {
            error = "Independent source QA cannot open source/build file";
            return false;
        }
        std::string contents(static_cast<std::size_t>(size), '\0');
        input.read(contents.data(), static_cast<std::streamsize>(contents.size()));
        if (input.gcount() != static_cast<std::streamsize>(contents.size())) {
            error = "Independent source QA could not read complete source/build file";
            return false;
        }
        char extra = 0;
        if (input.get(extra)) {
            error = "Independent source QA detected file growth during read";
            return false;
        }
        input.close();
        const auto after_size = std::filesystem::file_size(entry, ec);
        const auto after_status = std::filesystem::symlink_status(entry, ec);
        if (ec || after_size != size || std::filesystem::is_symlink(after_status) ||
            !std::filesystem::is_regular_file(after_status)) {
            error = "Independent source QA detected file mutation during read";
            return false;
        }
        total_bytes += size;
        qa_hash(fingerprint, contents);
    }

    std::ostringstream rendered;
    rendered << std::hex << std::setw(16) << std::setfill('0') << fingerprint;
    if (rendered.str() != expected_snapshot_id) {
        error = "Independent source QA snapshot mismatch; workspace changed or producer inventory differs";
        return false;
    }
    if (!qa_checkpoint(cancelled, pause, error)) return false;
    return true;
}

} // namespace automindai::rust_evolution
