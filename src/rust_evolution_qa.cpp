#include "automindai/rust_evolution_qa.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <charconv>
#include <fstream>
#include <string_view>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cwctype>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automindai::rust_evolution {
namespace {

constexpr std::size_t kMaxReportBytes = 4U * 1024U * 1024U;
constexpr std::uintmax_t kMaxWorkspaceFiles = 20000U;
constexpr std::uintmax_t kMaxSourceBytes = 128U * 1024U * 1024U;


bool read_report_secure(const std::filesystem::path& directory,
                        const std::string& filename,
                        const std::size_t expected_size,
                        std::string& contents,
                        std::string& error) {
#ifdef _WIN32
    const auto root = CreateFileW(directory.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (root == INVALID_HANDLE_VALUE) {
        error = "Cannot safely open audit report directory";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION root_info{};
    std::wstring root_final(32768, L'\0');
    const DWORD root_len = GetFinalPathNameByHandleW(root, root_final.data(),
        static_cast<DWORD>(root_final.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!GetFileInformationByHandle(root, &root_info) ||
        (root_info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0U ||
        (root_info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U ||
        root_len == 0U || root_len >= root_final.size()) {
        CloseHandle(root);
        error = "Audit report directory is not a plain directory";
        return false;
    }
    root_final.resize(root_len);
    const auto path = directory / filename;
    const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        CloseHandle(root);
        error = "Cannot safely open audit report";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    std::wstring final_path(32768, L'\0');
    const DWORD final_len = GetFinalPathNameByHandleW(file, final_path.data(),
        static_cast<DWORD>(final_path.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (final_len > 0U && final_len < final_path.size()) final_path.resize(final_len);
    const auto equal_ci = [](wchar_t a, wchar_t b) {
        return std::towlower(a) == std::towlower(b);
    };
    const bool beneath = final_len > 0U && final_len < 32768U &&
        final_path.size() > root_final.size() &&
        std::equal(root_final.begin(), root_final.end(), final_path.begin(), equal_ci) &&
        (final_path[root_final.size()] == L'\\' ||
         final_path[root_final.size()] == L'/');
    LARGE_INTEGER size{};
    const bool safe = GetFileInformationByHandle(file, &info) != 0 &&
        GetFileType(file) == FILE_TYPE_DISK && beneath &&
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT |
          FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) == 0U &&
        GetFileSizeEx(file, &size) != 0 && size.QuadPart >= 0 &&
        static_cast<std::uintmax_t>(size.QuadPart) == expected_size;
    if (!safe) {
        CloseHandle(file); CloseHandle(root);
        error = "Audit report is not a plain file beneath its report directory";
        return false;
    }
    contents.assign(expected_size, '\0');
    std::size_t offset = 0;
    while (offset < contents.size()) {
        DWORD received = 0;
        const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
            contents.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        if (!ReadFile(file, contents.data() + offset, request, &received, nullptr) ||
            received == 0U) {
            CloseHandle(file); CloseHandle(root);
            error = "Cannot read complete audit report";
            return false;
        }
        offset += received;
    }
    char extra = 0; DWORD trailing = 0; LARGE_INTEGER final_size{};
    BY_HANDLE_FILE_INFORMATION final_info{};
    const bool unchanged = ReadFile(file, &extra, 1U, &trailing, nullptr) != 0 &&
        trailing == 0U && GetFileSizeEx(file, &final_size) != 0 &&
        final_size.QuadPart == size.QuadPart &&
        GetFileInformationByHandle(file, &final_info) != 0 &&
        final_info.dwVolumeSerialNumber == info.dwVolumeSerialNumber &&
        final_info.nFileIndexHigh == info.nFileIndexHigh &&
        final_info.nFileIndexLow == info.nFileIndexLow &&
        final_info.ftLastWriteTime.dwHighDateTime == info.ftLastWriteTime.dwHighDateTime &&
        final_info.ftLastWriteTime.dwLowDateTime == info.ftLastWriteTime.dwLowDateTime;
    CloseHandle(file); CloseHandle(root);
    if (!unchanged) {
        error = "Audit report changed during secure read";
        return false;
    }
    return true;
#else
    const int root_fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (root_fd < 0) {
        error = "Cannot safely open audit report directory";
        return false;
    }
    const int fd = ::openat(root_fd, filename.c_str(),
        O_RDONLY | O_NOFOLLOW | O_NONBLOCK
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (fd < 0) {
        (void)::close(root_fd);
        error = "Cannot safely open audit report";
        return false;
    }
    struct stat info{};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || static_cast<std::uintmax_t>(info.st_size) != expected_size) {
        (void)::close(fd); (void)::close(root_fd);
        error = "Audit report is not a regular file or has invalid size";
        return false;
    }
    contents.assign(expected_size, '\0');
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto n = ::read(fd, contents.data() + offset, contents.size() - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            (void)::close(fd); (void)::close(root_fd);
            error = "Cannot read complete audit report";
            return false;
        }
        offset += static_cast<std::size_t>(n);
    }
    char extra = 0;
    ssize_t trailing = -1;
    do {
        trailing = ::read(fd, &extra, 1U);
    } while (trailing < 0 && errno == EINTR);
    struct stat final_info{};
    const bool unchanged = trailing == 0 && ::fstat(fd, &final_info) == 0 &&
        final_info.st_dev == info.st_dev && final_info.st_ino == info.st_ino &&
        final_info.st_size == info.st_size;
    (void)::close(fd); (void)::close(root_fd);
    if (!unchanged) {
        error = "Audit report changed during secure read";
        return false;
    }
    return true;
#endif
}

bool valid_snapshot(const std::string& value) {
    if (value.size() != 16U) return false;
    for (const unsigned char ch : value) {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    }
    return true;
}

bool checkpoint(const RuntimeService::CancellationProbe& cancelled,
                const RuntimeService::PauseCheckpoint& pause,
                std::string& error) {
    try {
        if (cancelled && cancelled()) {
            error = "Audit artifact QA cancelled";
            return false;
        }
        if (pause && !pause()) {
            error = "Audit artifact QA paused or cancelled";
            return false;
        }
    } catch (...) {
        error = "Audit artifact QA control callback failed";
        return false;
    }
    return true;
}

bool contains_exact_line(const std::string& content, const std::string& line) {
    std::size_t position = 0;
    while (position <= content.size()) {
        const auto end = content.find('\n', position);
        const auto length = end == std::string::npos
            ? content.size() - position : end - position;
        if (content.compare(position, length, line) == 0) return true;
        if (end == std::string::npos) break;
        position = end + 1U;
    }
    return false;
}

std::size_t count_exact_line(const std::string& content, const std::string& line) {
    std::size_t count = 0;
    std::size_t position = 0;
    while (position <= content.size()) {
        const auto end = content.find('\n', position);
        const auto length = end == std::string::npos
            ? content.size() - position : end - position;
        if (content.compare(position, length, line) == 0) ++count;
        if (end == std::string::npos) break;
        position = end + 1U;
    }
    return count;
}

bool parse_bounded_count(const std::string& content, const std::string& prefix,
                         const std::uintmax_t maximum, std::uintmax_t& value) {
    std::size_t position = 0;
    while (position < content.size()) {
        const auto end = content.find('\n', position);
        const auto length = (end == std::string::npos ? content.size() : end) - position;
        const std::string_view line(content.data() + position, length);
        if (line.substr(0, prefix.size()) == prefix) {
            const auto number = line.substr(prefix.size());
            if (number.empty()) return false;
            std::uintmax_t parsed = 0;
            const auto result = std::from_chars(number.data(),
                number.data() + number.size(), parsed);
            if (result.ec != std::errc{} || result.ptr != number.data() + number.size() ||
                parsed > maximum) return false;
            value = parsed;
            return true;
        }
        if (end == std::string::npos) break;
        position = end + 1U;
    }
    return false;
}

bool valid_report_structure(const std::string& content,
                            const std::string& snapshot,
                            std::size_t& section_count) {
    constexpr std::array<std::string_view, 10> required_sections{
        "## Language inventory",
        "## Migration matrix",
        "## Components",
        "## Test files",
        "## Build targets",
        "## Dependency/build edges (heuristic)",
        "## Rust and Cargo usage",
        "## FFI boundary candidates",
        "## Safety boundary",
        "- Snapshot fingerprint: "
    };
    section_count = 0;
    for (const auto section : required_sections) {
        if (section == "- Snapshot fingerprint: ") {
            const std::string metadata = "- Snapshot fingerprint: " + snapshot +
                " (FNV-1a 64-bit; freshness only, not a security signature)";
            if (!contains_exact_line(content, metadata) ||
                count_exact_line(content, metadata) != 1U) return false;
        } else {
            const std::string heading(section);
            if (!contains_exact_line(content, heading) ||
                count_exact_line(content, heading) != 1U) return false;
            ++section_count;
        }
    }
    if (!contains_exact_line(content, "# AutoMindAI read-only Rust evolution audit") ||
        !contains_exact_line(content,
            "This audit is read-only. It does not execute build tools, shell commands, tests, downloaded code, or repository scripts. It does not modify source files, Unreal/MetaHuman assets, MHR skeletons, anatomy, muscles/tendons, skin weights, DNA/RigLogic, or facial animation. Migration tasks remain disabled pending independent QA, exact-diff owner approval, and least-privilege repository access.")) {
        return false;
    }

    std::uintmax_t workspace_files = 0, source_files = 0, source_bytes = 0;
    std::uintmax_t test_files = 0, cargo_manifests = 0, cmake_manifests = 0;
    std::uintmax_t oversized_vendor_files = 0;
    if (!parse_bounded_count(content, "- Workspace files: ", kMaxWorkspaceFiles,
                             workspace_files) ||
        !parse_bounded_count(content, "- Source/build files read: ", kMaxWorkspaceFiles,
                             source_files) ||
        !parse_bounded_count(content, "- Source bytes read: ", kMaxSourceBytes,
                             source_bytes) ||
        !parse_bounded_count(content,
            "- Oversized vendored files inventoried by path/size only: ",
            kMaxWorkspaceFiles, oversized_vendor_files) ||
        !parse_bounded_count(content, "- Test-path files: ", kMaxWorkspaceFiles,
                             test_files) ||
        !parse_bounded_count(content, "- Cargo manifests: ", kMaxWorkspaceFiles,
                             cargo_manifests) ||
        !parse_bounded_count(content, "- CMake manifests: ", kMaxWorkspaceFiles,
                             cmake_manifests)) return false;
    return source_files <= workspace_files && test_files <= workspace_files &&
           cargo_manifests <= workspace_files && cmake_manifests <= workspace_files &&
           oversized_vendor_files <= workspace_files;
}

} // namespace

std::optional<QaVerificationResult> verify_audit_artifact(
    const std::filesystem::path& report_directory,
    const AuditResult& expected,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause,
    std::string& error) {
    error.clear();
    if (report_directory.empty() || !valid_snapshot(expected.snapshot_id) ||
        expected.markdown.empty() || expected.markdown.size() > kMaxReportBytes) {
        error = "Audit artifact QA input is invalid or exceeds its size limit";
        return std::nullopt;
    }
    if (!checkpoint(cancelled, pause, error)) return std::nullopt;

    const auto report_name = expected.snapshot_id + ".md";
    std::string contents;
    if (!read_report_secure(report_directory, report_name,
                            expected.markdown.size(), contents, error))
        return std::nullopt;
    if (contents != expected.markdown) {
        error = "Audit artifact QA detected content mismatch";
        return std::nullopt;
    }

    for (const unsigned char ch : contents) {
        if (ch == 0U || (ch < 0x20U && ch != '\n' && ch != '\r' && ch != '\t')) {
            error = "Audit artifact QA report contains forbidden control bytes";
            return std::nullopt;
        }
    }

    std::size_t sections = 0;
    if (!valid_report_structure(contents, expected.snapshot_id, sections)) {
        error = "Audit artifact QA report structure or safety boundary is invalid";
        return std::nullopt;
    }
    if (!checkpoint(cancelled, pause, error)) return std::nullopt;

    return QaVerificationResult{expected.snapshot_id, contents.size(), sections};
}

} // namespace automindai::rust_evolution
