#include "automindai/rust_evolution_audit.hpp"

#include "automindai/rust_evolution_task.hpp"
#include "automindai/rust_evolution_qa.hpp"
#include "automindai/rust_evolution_source_qa.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#ifdef _WIN32
#include <cwctype>
#endif
#include <fstream>
#include <iomanip>
#include <map>
#include <regex>
#include <sstream>
#include <string_view>
#include <system_error>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automindai::rust_evolution {
namespace {

constexpr std::size_t kMaxFiles = 20000;
constexpr std::uintmax_t kMaxSourceFileBytes = 2U * 1024U * 1024U;
constexpr std::uintmax_t kMaxSourceBytes = 128U * 1024U * 1024U;

bool excluded_directory(const std::string& name) {
    static const std::array<std::string_view, 16> excluded{
        ".git", ".hg", ".svn", "build", "out", "target", "node_modules",
        ".venv", "venv", "dist", ".cache", ".pytest_cache", "__pycache__",
        ".mypy_cache", ".ruff_cache", "CMakeFiles"
    };
    if (std::find(excluded.begin(), excluded.end(), name) != excluded.end()) {
        return true;
    }
    // Build trees commonly carry a suffix (build-audit, build-debug,
    // cmake-build-release). They must not pollute source/test inventories.
    return name.rfind("build-", 0U) == 0U ||
           name.rfind("build_", 0U) == 0U ||
           name.rfind("cmake-build-", 0U) == 0U;
}

std::string extension_of(const std::filesystem::path& path) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return extension;
}

std::string language_for(const std::filesystem::path& path) {
    const auto extension = extension_of(path);
    if (extension == ".c" || extension == ".h") return "C";
    if (extension == ".cc" || extension == ".cpp" || extension == ".cxx" ||
        extension == ".hpp" || extension == ".hh" || extension == ".hxx") return "C++";
    if (extension == ".rs") return "Rust";
    if (extension == ".py") return "Python";
    if (extension == ".java") return "Java";
    if (extension == ".kt" || extension == ".kts") return "Kotlin";
    if (extension == ".go") return "Go";
    if (extension == ".cs") return "C#";
    if (extension == ".js" || extension == ".jsx" || extension == ".ts" ||
        extension == ".tsx") return "JavaScript/TypeScript";
    if (extension == ".swift") return "Swift";
    if (extension == ".m" || extension == ".mm") return "Objective-C";
    return {};
}

bool is_vendor_path(const std::filesystem::path& path) {
    if (!path.has_parent_path()) return false;
    const auto first = path.begin();
    if (first == path.end()) return false;
    const auto name = first->string();
    return name == "third_party" || name == "vendor" || name == "vendors" ||
           name == "external" || name == "deps" || name == "_deps";
}

bool is_build_metadata(const std::filesystem::path& path) {
    const auto name = path.filename().string();
    return name == "CMakeLists.txt" || name == "Cargo.toml" ||
           name == "Cargo.lock" || name == "Makefile" ||
           name == "meson.build" || name == "pyproject.toml" ||
           path.extension() == ".cmake" ||
           name == "build.gradle" || name == "build.gradle.kts";
}

bool is_test_path(const std::filesystem::path& path) {
    for (const auto& component : path) {
        const auto name = component.string();
        if (name == "test" || name == "tests" || name == "spec" ||
            name == "specs" || name == "__tests__") return true;
    }
    const auto name = path.filename().string();
    return name.rfind("test_", 0U) == 0U ||
           (name.size() > 5U && name.substr(name.size() - 5U) == "_test");
}

void hash_bytes(std::uint64_t& hash, const std::string_view bytes) {
    constexpr std::uint64_t prime = 1099511628211ULL;
    for (const unsigned char byte : bytes) {
        hash ^= byte;
        hash *= prime;
    }
}

bool checkpoint(const RuntimeService::CancellationProbe& cancelled,
                const RuntimeService::PauseCheckpoint& pause,
                std::string& error) {
    try {
        if (cancelled && cancelled()) {
            error = "Rust evolution audit cancelled";
            return false;
        }
        if (pause && !pause()) {
            error = "Rust evolution audit cancelled while paused";
            return false;
        }
    } catch (...) {
        error = "Rust evolution audit control callback failed";
        return false;
    }
    return true;
}

bool read_source_file(const std::filesystem::path& root,
                      const std::filesystem::path& relative,
                      const std::uintmax_t expected_size,
                      std::string& content, std::string& error) {
#ifdef _WIN32
    // Keep every directory handle open without FILE_SHARE_DELETE. This pins each
    // traversed directory against rename/replacement while its child is opened.
    std::vector<HANDLE> pinned_directories;
    const auto close_pinned = [&pinned_directories]() {
        for (const auto handle : pinned_directories) {
            if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        }
        pinned_directories.clear();
    };
    const auto fail = [&close_pinned, &error](const char* message) {
        close_pinned();
        error = message;
        return false;
    };
    const auto open_directory = [](const std::filesystem::path& path) {
        return CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    };
    const auto final_path_of = [](HANDLE handle, std::wstring& result) {
        result.assign(32768, L'\0');
        const DWORD length = GetFinalPathNameByHandleW(
            handle, result.data(), static_cast<DWORD>(result.size()),
            FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (length == 0U || length >= result.size()) return false;
        result.resize(length);
        return true;
    };
    const auto is_beneath = [](const std::wstring& parent,
                              const std::wstring& child) {
        if (child.size() <= parent.size()) return false;
        const auto equal_prefix = [](wchar_t left, wchar_t right) {
            return std::towlower(left) == std::towlower(right);
        };
        return std::equal(parent.begin(), parent.end(), child.begin(), equal_prefix) &&
            (child[parent.size()] == L'\\' || child[parent.size()] == L'/');
    };

    const auto root_handle = open_directory(root);
    if (root_handle == INVALID_HANDLE_VALUE) {
        error = "Cannot safely open audit workspace root";
        return false;
    }
    pinned_directories.push_back(root_handle);
    BY_HANDLE_FILE_INFORMATION root_info{};
    std::wstring root_final;
    if (!GetFileInformationByHandle(root_handle, &root_info) ||
        (root_info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0U ||
        (root_info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U ||
        !final_path_of(root_handle, root_final)) {
        return fail("Audit workspace root is not a verifiable plain directory");
    }

    std::wstring parent_final = root_final;
    std::vector<std::wstring> components;
    for (const auto& component : relative) {
        const auto part = component.native();
        if (part.empty() || part == L"." || part == L".." ||
            part.find(L'\\') != std::wstring::npos ||
            part.find(L'/') != std::wstring::npos) {
            return fail("Workspace path contains an invalid component");
        }
        components.push_back(part);
    }
    if (components.empty()) return fail("Workspace source path is empty");

    for (std::size_t index = 0; index + 1U < components.size(); ++index) {
        std::filesystem::path current_path(root);
        for (std::size_t part = 0; part <= index; ++part)
            current_path /= components[part];
        const auto directory = open_directory(current_path);
        if (directory == INVALID_HANDLE_VALUE)
            return fail("Cannot safely open workspace directory component");
        pinned_directories.push_back(directory);
        BY_HANDLE_FILE_INFORMATION info{};
        std::wstring opened_final;
        if (!GetFileInformationByHandle(directory, &info) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0U ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U ||
            !final_path_of(directory, opened_final) ||
            !is_beneath(parent_final, opened_final)) {
            return fail("Workspace directory component escaped or changed during traversal");
        }
        parent_final = std::move(opened_final);
    }

    std::filesystem::path target(root);
    for (const auto& component : components) target /= component;
    const auto file = CreateFileW(target.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return fail("Cannot safely open source file beneath workspace");

    BY_HANDLE_FILE_INFORMATION file_info{};
    std::wstring file_final;
    const bool plain_file = GetFileInformationByHandle(file, &file_info) != 0 &&
        GetFileType(file) == FILE_TYPE_DISK &&
        (file_info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT |
            FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) == 0U &&
        final_path_of(file, file_final) && is_beneath(parent_final, file_final);
    LARGE_INTEGER size{};
    const bool exact_size = plain_file && GetFileSizeEx(file, &size) != 0 &&
        size.QuadPart >= 0 &&
        static_cast<std::uintmax_t>(size.QuadPart) == expected_size;
    if (!exact_size) {
        CloseHandle(file);
        return fail("Source file is not a plain file beneath the pinned workspace or changed size");
    }
    content.assign(static_cast<std::size_t>(expected_size), '\0');
    std::size_t offset = 0;
    while (offset < content.size()) {
        DWORD received = 0;
        const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
            content.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        if (!ReadFile(file, content.data() + offset, request, &received, nullptr) ||
            received == 0U) {
            CloseHandle(file);
            return fail("Cannot read complete source file");
        }
        offset += received;
    }
    char extra = 0;
    DWORD trailing = 0;
    LARGE_INTEGER final_size{};
    const bool unchanged = ReadFile(file, &extra, 1U, &trailing, nullptr) != 0 &&
        trailing == 0U && GetFileSizeEx(file, &final_size) != 0 &&
        final_size.QuadPart == size.QuadPart;
    CloseHandle(file);
    close_pinned();
    if (!unchanged) {
        error = "Source file changed size during the audit";
        return false;
    }
    return true;
#else
    const int root_fd = ::open(root.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (root_fd < 0) {
        error = "Cannot safely open audit workspace root";
        return false;
    }
    int current_fd = root_fd;
    std::vector<std::string> components;
    for (const auto& component : relative) {
        const auto part = component.string();
        if (part.empty() || part == "." || part == ".." ||
            part.find('/') != std::string::npos) {
            if (current_fd != root_fd) (void)::close(current_fd);
            (void)::close(root_fd);
            error = "Workspace path contains an invalid component";
            return false;
        }
        components.push_back(part);
    }
    if (components.empty()) {
        (void)::close(root_fd);
        error = "Workspace source path is empty";
        return false;
    }
    for (std::size_t index = 0; index + 1U < components.size(); ++index) {
        const int next_fd = ::openat(current_fd, components[index].c_str(),
            O_RDONLY | O_DIRECTORY | O_NOFOLLOW
#ifdef O_CLOEXEC
            | O_CLOEXEC
#endif
        );
        if (current_fd != root_fd) (void)::close(current_fd);
        if (next_fd < 0) {
            (void)::close(root_fd);
            error = "Cannot safely open workspace directory component";
            return false;
        }
        current_fd = next_fd;
    }
    const int file_fd = ::openat(current_fd, components.back().c_str(),
        O_RDONLY | O_NOFOLLOW | O_NONBLOCK
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (current_fd != root_fd) (void)::close(current_fd);
    if (file_fd < 0) {
        (void)::close(root_fd);
        error = "Cannot safely open source file beneath workspace";
        return false;
    }
    struct stat info {};
    if (::fstat(file_fd, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 ||
        static_cast<std::uintmax_t>(info.st_size) != expected_size) {
        (void)::close(file_fd);
        (void)::close(root_fd);
        error = "Source file changed or is not a regular file";
        return false;
    }
    content.assign(static_cast<std::size_t>(expected_size), '\0');
    std::size_t offset = 0;
    while (offset < content.size()) {
        const auto received = ::read(file_fd, content.data() + offset,
                                     content.size() - offset);
        if (received < 0 && errno == EINTR) continue;
        if (received <= 0) {
            (void)::close(file_fd);
            (void)::close(root_fd);
            error = "Cannot read complete source file";
            return false;
        }
        offset += static_cast<std::size_t>(received);
    }
    char extra = 0;
    const auto trailing = ::read(file_fd, &extra, 1U);
    struct stat final_info {};
    const bool unchanged = trailing == 0 && ::fstat(file_fd, &final_info) == 0 &&
        final_info.st_size == info.st_size;
    (void)::close(file_fd);
    (void)::close(root_fd);
    if (!unchanged) {
        error = "Source file changed size during the audit";
        return false;
    }
    return true;
#endif
}

std::string safe_markdown(const std::string& value);

void append_list(std::ostringstream& output, const std::vector<std::string>& values) {
    constexpr std::size_t kMaxEntries = 200;
    const auto count = std::min(values.size(), kMaxEntries);
    if (count == 0U) {
        output << "- None detected\n";
        return;
    }
    for (std::size_t index = 0; index < count; ++index)
        output << "- " << safe_markdown(values[index]) << "\n";
    if (values.size() > count)
        output << "- ... " << (values.size() - count) << " additional entries omitted\n";
}

std::string safe_markdown(const std::string& value) {
    std::string output;
    output.reserve(value.size());
    for (const char ch : value) {
        output.push_back(ch == '|' || ch == '\n' || ch == '\r' ? ' ' : ch);
    }
    return output;
}

} // namespace

std::optional<AuditResult> inspect_workspace(
    const std::filesystem::path& workspace,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause,
    std::string& error) {
    error.clear();
    if (workspace.empty()) {
        error = "Rust evolution audit workspace is not configured";
        return std::nullopt;
    }
    std::error_code ec;
    const auto absolute = std::filesystem::absolute(workspace, ec).lexically_normal();
    if (ec) {
        error = "Cannot resolve audit workspace path";
        return std::nullopt;
    }
    const auto root_status = std::filesystem::symlink_status(absolute, ec);
    if (ec) {
        error = "Cannot inspect audit workspace root '" + absolute.string() +
                "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
        return std::nullopt;
    }
    if (std::filesystem::is_symlink(root_status) ||
        !std::filesystem::is_directory(root_status)) {
        error = "Audit workspace must be an existing real directory, not a symlink: " +
                absolute.string();
        return std::nullopt;
    }
    const auto root = std::filesystem::canonical(absolute, ec);
    if (ec) {
        error = "Cannot canonicalize audit workspace '" + absolute.string() +
                "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
        return std::nullopt;
    }

    std::vector<std::filesystem::path> files;
    std::filesystem::recursive_directory_iterator it(
        root, std::filesystem::directory_options::none, ec), end;
    if (ec) {
        error = "Cannot enumerate audit workspace '" + root.string() +
                "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
        return std::nullopt;
    }
    std::filesystem::path last_entry_path;
    for (; it != end; it.increment(ec)) {
        if (ec) {
            error = "Workspace enumeration failed after '" + last_entry_path.string() +
                    "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
            return std::nullopt;
        }
        const auto entry_path = it->path();
        last_entry_path = entry_path;
        if (!checkpoint(cancelled, pause, error)) return std::nullopt;
        const auto status = it->symlink_status(ec);
        if (ec) {
            error = "Cannot inspect workspace entry '" + entry_path.string() +
                    "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
            return std::nullopt;
        }
        if (std::filesystem::is_symlink(status)) {
            it.disable_recursion_pending();
            continue;
        }
        if (std::filesystem::is_directory(status)) {
            if (excluded_directory(it->path().filename().string()))
                it.disable_recursion_pending();
            continue;
        }
        if (std::filesystem::is_regular_file(status)) {
            files.push_back(entry_path);
            if (files.size() > kMaxFiles) {
                error = "Workspace exceeds the 20000-file audit limit";
                return std::nullopt;
            }
        }
    }
    if (ec) {
        error = "Workspace enumeration did not complete after '" + last_entry_path.string() +
                "': " + ec.message() + " (code " + std::to_string(ec.value()) + ")";
        return std::nullopt;
    }
    std::sort(files.begin(), files.end());

    std::map<std::string, std::size_t> languages;
    std::vector<std::string> targets;
    std::vector<std::string> dependencies;
    std::vector<std::string> ffi_files;
    std::vector<std::string> components;
    std::vector<std::string> dependency_edges;
    std::vector<std::string> test_paths;
    std::vector<std::string> rust_usage;
    std::size_t test_files = 0;
    std::size_t cargo_manifests = 0;
    std::size_t cmake_manifests = 0;
    std::uint64_t fingerprint = 14695981039346656037ULL;
    std::uintmax_t total_source_bytes = 0;
    std::size_t source_files = 0;
    std::size_t oversized_vendor_files = 0;
    const std::regex target_pattern(R"(add_(executable|library)\s*\(\s*([A-Za-z0-9_.+-]+))",
                                    std::regex::icase);
    const std::regex package_pattern(R"(find_package\s*\(\s*([A-Za-z0-9_.+-]+))",
                                     std::regex::icase);
    const std::regex link_pattern(R"(target_link_libraries\s*\(\s*([A-Za-z0-9_.+-]+))",
                                  std::regex::icase);

    for (const auto& file : files) {
        if (!checkpoint(cancelled, pause, error)) return std::nullopt;
        const auto relative_path = std::filesystem::relative(file, root, ec);
        if (ec || relative_path.empty()) {
            error = "Workspace produced an unsafe relative path";
            return std::nullopt;
        }
        const auto relative = relative_path.generic_string();
        if (relative_path.has_parent_path()) {
            const auto first_component = *relative_path.begin();
            if (!first_component.empty()) components.push_back(first_component.string());
        }
        if (is_test_path(relative_path)) test_paths.push_back(relative);
        const auto size = std::filesystem::file_size(file, ec);
        if (ec) {
            error = "Cannot determine a workspace file size";
            return std::nullopt;
        }
        if (is_test_path(relative_path)) ++test_files;
        hash_bytes(fingerprint, relative);
        hash_bytes(fingerprint, std::string_view{"\0", 1});
        hash_bytes(fingerprint, std::to_string(size));
        hash_bytes(fingerprint, std::string_view{"\n", 1});

        // Large vendored amalgamations (for example sqlite3.c) are inventoried
        // by relative path and size, but are not parsed or copied into the audit.
        // First-party oversized sources remain a hard failure.
        if (is_vendor_path(relative_path) && size > kMaxSourceFileBytes) {
            ++oversized_vendor_files;
            continue;
        }
        const auto language = language_for(file);
        if (!language.empty()) ++languages[language];
        if (file.filename() == "Cargo.toml") ++cargo_manifests;
        if (file.filename() == "CMakeLists.txt") ++cmake_manifests;

        if (language.empty() && !is_build_metadata(file)) continue;
        if (size > kMaxSourceFileBytes || size > kMaxSourceBytes ||
            total_source_bytes > kMaxSourceBytes - size) {
            error = "Source/build metadata exceeds the bounded audit read budget";
            return std::nullopt;
        }
        std::string content;
        if (!read_source_file(root, relative_path, size, content, error)) return std::nullopt;
        total_source_bytes += size;
        ++source_files;
        hash_bytes(fingerprint, content);

        if (content.find("extern \"C\"") != std::string::npos ||
            content.find("extern \"Rust\"") != std::string::npos ||
            content.find("#[no_mangle]") != std::string::npos ||
            content.find("cxx::bridge") != std::string::npos ||
            content.find("bindgen") != std::string::npos ||
            content.find("JNIEXPORT") != std::string::npos) {
            ffi_files.push_back(relative);
        }
        if (file.filename() == "Cargo.toml") {
            std::istringstream lines(content);
            std::string line;
            bool dependencies_section = false;
            while (std::getline(lines, line)) {
                const auto first = line.find_first_not_of(" \t\r");
                if (first == std::string::npos) continue;
                const auto trimmed = line.substr(first);
                if (trimmed.front() == '[') {
                    dependencies_section = trimmed == "[dependencies]" ||
                        trimmed == "[dev-dependencies]" ||
                        trimmed == "[build-dependencies]";
                } else if (dependencies_section) {
                    const auto separator = trimmed.find('=');
                    if (separator != std::string::npos) {
                        auto name = trimmed.substr(0, separator);
                        const auto last = name.find_last_not_of(" \t\r");
                        if (last != std::string::npos) {
                            name.resize(last + 1U);
                            rust_usage.push_back("Cargo dependency: " + name);
                            dependency_edges.push_back("Cargo -> " + name);
                        }
                    }
                }
            }
        }
        if (language == "C" || language == "C++" ||
            language == "Python" || language == "Rust") {
            std::istringstream lines(content);
            std::string line;
            while (std::getline(lines, line)) {
                const auto first = line.find_first_not_of(" \t");
                if (first == std::string::npos) continue;
                const auto trimmed = line.substr(first);
                if (language == "C" || language == "C++") {
                    const auto marker = trimmed.find("#include");
                    if (marker != std::string::npos) {
                        const auto begin = trimmed.find_first_of("<\"", marker + 8U);
                        if (begin != std::string::npos) {
                            const char closing = trimmed[begin] == '<' ? '>' : '"';
                            const auto include_end = trimmed.find(closing, begin + 1U);
                            if (include_end != std::string::npos)
                                dependency_edges.push_back(relative + " -> " +
                                    trimmed.substr(begin + 1U, include_end - begin - 1U));
                        }
                    }
                } else if (language == "Python") {
                    const bool import_line = trimmed.rfind("import ", 0U) == 0U;
                    const bool from_line = trimmed.rfind("from ", 0U) == 0U;
                    if (import_line || from_line) {
                        const auto start = import_line ? 7U : 5U;
                        const auto import_end = trimmed.find_first_of(" .\t", start);
                        const auto module = trimmed.substr(start,
                            import_end == std::string::npos ? std::string::npos : import_end - start);
                        if (!module.empty())
                            dependency_edges.push_back(relative + " -> python:" + module);
                    }
                } else {
                    const bool use_line = trimmed.rfind("use ", 0U) == 0U;
                    const bool extern_line = trimmed.rfind("extern crate ", 0U) == 0U;
                    if (use_line || extern_line) {
                        const auto start = use_line ? 4U : 13U;
                        const auto use_end = trimmed.find_first_of("; {\t", start);
                        const auto module = trimmed.substr(start,
                            use_end == std::string::npos ? std::string::npos : use_end - start);
                        if (!module.empty()) {
                            dependency_edges.push_back(relative + " -> rust:" + module);
                            rust_usage.push_back(relative + " -> " + module);
                        }
                    }
                }
            }
        }
        if (file.filename() == "CMakeLists.txt") {
            std::istringstream lines(content);
            std::string line;
            while (std::getline(lines, line)) {
                std::smatch match;
                if (std::regex_search(line, match, target_pattern))
                    targets.push_back(match[2].str());
                if (std::regex_search(line, match, package_pattern))
                    dependencies.push_back("find_package: " + match[1].str());
                if (std::regex_search(line, match, link_pattern))
                    dependencies.push_back("target_link_libraries: " + match[1].str());
            }
        }
    }

    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    std::sort(dependencies.begin(), dependencies.end());
    dependencies.erase(std::unique(dependencies.begin(), dependencies.end()), dependencies.end());
    std::sort(ffi_files.begin(), ffi_files.end());
    std::sort(components.begin(), components.end());
    components.erase(std::unique(components.begin(), components.end()), components.end());
    std::sort(dependency_edges.begin(), dependency_edges.end());
    dependency_edges.erase(std::unique(dependency_edges.begin(), dependency_edges.end()), dependency_edges.end());
    std::sort(test_paths.begin(), test_paths.end());
    std::sort(rust_usage.begin(), rust_usage.end());
    rust_usage.erase(std::unique(rust_usage.begin(), rust_usage.end()), rust_usage.end());

    std::ostringstream snapshot;
    snapshot << std::hex << std::setw(16) << std::setfill('0') << fingerprint;
    AuditResult result;
    result.snapshot_id = snapshot.str();

    std::ostringstream report;
    report << "# AutoMindAI read-only Rust evolution audit\n\n"
           << "- Snapshot fingerprint: " << result.snapshot_id
           << " (FNV-1a 64-bit; freshness only, not a security signature)\n"
           << "- Workspace files: " << files.size() << "\n"
           << "- Source/build files read: " << source_files << "\n"
           << "- Source bytes read: " << total_source_bytes << "\n"
           << "- Oversized vendored files inventoried by path/size only: "
           << oversized_vendor_files << "\n"
           << "- Test-path files: " << test_files << "\n"
           << "- Cargo manifests: " << cargo_manifests << "\n"
           << "- CMake manifests: " << cmake_manifests << "\n\n"
           << "## Language inventory\n\n| Language | Files |\n|---|---:|\n";
    for (const auto& [name, count] : languages)
        report << "| " << name << " | " << count << " |\n";
    report << "\n## Migration matrix\n\n| Area | Evidence | Recommended handling |\n|---|---|---|\n";
    for (const auto& [name, count] : languages) {
        const std::string handling = name == "C++"
            ? "Keep as baseline; select isolated leaf modules for equivalence trials"
            : name == "Python"
                ? "Retain tooling; evaluate only measured performance/security hotspots"
                : name == "Rust"
                    ? "Audit existing crates and FFI before any expansion"
                    : "Inventory dependencies and runtime role before proposing migration";
        report << "| " << name << " | " << count << " files | "
               << handling << " |\n";
    }
    report << "\n## Components\n\n";
    append_list(report, components);
    report << "\n## Test files\n\n";
    append_list(report, test_paths);
    report << "\n## Build targets\n\n";
    append_list(report, targets);
    report << "\n## Dependency/build edges (heuristic)\n\n";
    dependencies.insert(dependencies.end(), dependency_edges.begin(), dependency_edges.end());
    append_list(report, dependencies);
    report << "\n## Rust and Cargo usage\n\n";
    append_list(report, rust_usage);
    report << "\n## FFI boundary candidates\n\n";
    append_list(report, ffi_files);
    report << "\n## Safety boundary\n\n"
           << "This audit is read-only. It does not execute build tools, shell commands, tests, "
              "downloaded code, or repository scripts. It does not modify source files, "
              "Unreal/MetaHuman assets, MHR skeletons, anatomy, muscles/tendons, skin weights, "
              "DNA/RigLogic, or facial animation. Migration tasks remain disabled pending "
              "independent QA, exact-diff owner approval, and least-privilege repository access.\n";
    result.markdown = report.str();
    error.clear();
    return result;
}

bool write_audit_report(const std::filesystem::path& report_directory,
                        const AuditResult& report, std::string& error) {
    if (report_directory.empty() || !valid_snapshot_id(report.snapshot_id) ||
        report.markdown.empty() || report.markdown.size() > 4U * 1024U * 1024U) {
        error = "Audit report path, snapshot ID, or report size is invalid";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(report_directory, ec);
    if (ec) {
        error = "Cannot create Rust evolution report directory";
        return false;
    }
    const auto status = std::filesystem::symlink_status(report_directory, ec);
    if (ec || std::filesystem::is_symlink(status) ||
        !std::filesystem::is_directory(status)) {
        error = "Rust evolution report directory must be a real directory";
        return false;
    }
    std::filesystem::permissions(report_directory,
        std::filesystem::perms::owner_all,
        std::filesystem::perm_options::replace, ec);
    if (ec) {
        error = "Cannot restrict Rust evolution report directory permissions";
        return false;
    }
    const auto destination = report_directory / (report.snapshot_id + ".md");
    const auto existing = std::filesystem::symlink_status(destination, ec);
    if (!ec && std::filesystem::exists(existing)) {
        if (std::filesystem::is_symlink(existing) ||
            !std::filesystem::is_regular_file(existing)) {
            error = "Existing audit report is not a regular file";
            return false;
        }
        std::ifstream current(destination, std::ios::binary);
        std::ostringstream contents;
        contents << current.rdbuf();
        if (!current.bad()) {
            if (contents.str() == report.markdown) {
                error.clear();
                return true;
            }
        }
        error = "An audit report with this snapshot ID already exists with different content";
        return false;
    }
    if (ec != std::errc::no_such_file_or_directory && ec) {
        error = "Cannot inspect audit report destination";
        return false;
    }
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temporary = report_directory /
        (report.snapshot_id + ".tmp-" + std::to_string(nonce));
    const auto temporary_status = std::filesystem::symlink_status(temporary, ec);
    if (!ec && std::filesystem::exists(temporary_status)) {
        error = "Audit report temporary path already exists";
        return false;
    }
    ec.clear();
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::out);
        if (!output) {
            error = "Cannot create temporary audit report";
            return false;
        }
        output.write(report.markdown.data(),
                     static_cast<std::streamsize>(report.markdown.size()));
        output.flush();
        if (!output) {
            output.close();
            std::filesystem::remove(temporary, ec);
            error = "Cannot write complete audit report";
            return false;
        }
    }
    std::filesystem::rename(temporary, destination, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        error = "Cannot atomically publish audit report";
        return false;
    }
    error.clear();
    return true;
}

TaskHandlerRegistry::Handler make_audit_handler(
    std::filesystem::path workspace, std::filesystem::path report_directory) {
    return [workspace = std::move(workspace),
            report_directory = std::move(report_directory)](
        const ScheduledTask& task,
        const RuntimeService::CancellationProbe& cancelled,
        const RuntimeService::PauseCheckpoint& pause) {
        std::string error;
        const auto payload = parse_audit_task_payload(task.payload, error);
        if (!payload) return false;
        const auto report = inspect_workspace(workspace, cancelled, pause, error);
        if (!report || report->snapshot_id != payload->snapshot_id) return false;
        if (!verify_workspace_snapshot(workspace, report->snapshot_id,
                                       cancelled, pause, error)) return false;
        if (!checkpoint(cancelled, pause, error)) return false;
        if (!write_audit_report(report_directory, *report, error)) return false;
        const auto verified = verify_audit_artifact(
            report_directory, *report, cancelled, pause, error);
        return verified.has_value();
    };
}

} // namespace automindai::rust_evolution
