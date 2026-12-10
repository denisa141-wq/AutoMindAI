#include "backup/backup_manager.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <utility>
#include <unordered_set>

namespace automind::backup {
namespace fs = std::filesystem;
namespace {
std::atomic<unsigned long long> sequence{0};

bool valid_digest(const std::string& value) {
    return value.size() == 64U && std::all_of(value.begin(), value.end(),
        [](unsigned char c) { return std::isxdigit(c) != 0; });
}
bool valid_id(const std::string& id) {
    return !id.empty() && id.size() <= 80U && std::all_of(id.begin(), id.end(),
        [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}
bool safe_relative(const fs::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory())
        return false;
    for (const auto& part : path) if (part == ".." || part == "." || part.empty()) return false;
    const auto text = path.generic_string();
    return text.find('\n') == std::string::npos &&
           text.find('\r') == std::string::npos &&
           text.find('\\\\') == std::string::npos &&
           text.find(':') == std::string::npos &&
           text.find('\\0') == std::string::npos;
}
bool has_symlink(const fs::path& root, const fs::path& relative) {
    fs::path current = root;
    for (const auto& part : relative) {
        current /= part;
        std::error_code ec;
        const auto status = fs::symlink_status(current, ec);
        if (ec == std::errc::no_such_file_or_directory) return false;
        if (ec || fs::is_symlink(status)) return true;
    }
    return false;
}
std::string new_id() {
    const auto ticks = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return std::to_string(ticks) + "-" + std::to_string(++sequence);
}
bool write_manifest(const fs::path& path, const std::vector<BackupFile>& entries) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "AUTOMINDAI_BACKUP_V1\n";
    for (const auto& item : entries)
        out << item.sha256 << ' ' << item.size_bytes << ' '
            << std::quoted(item.relative_path.generic_string()) << '\n';
    out.flush();
    return out.good();
}
std::optional<std::vector<BackupFile>> read_manifest(const fs::path& path) {
    std::error_code ec;
    const auto bytes = fs::file_size(path, ec);
    if (ec || bytes > 16U * 1024U * 1024U) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    if (!in || !std::getline(in, magic) || magic != "AUTOMINDAI_BACKUP_V1") return std::nullopt;
    std::vector<BackupFile> result;
    std::unordered_set<std::string> seen;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) return std::nullopt;
        std::istringstream row(line);
        std::string digest, name;
        std::uintmax_t size = 0;
        if (!(row >> digest >> size >> std::quoted(name))) return std::nullopt;
        row >> std::ws;
        if (!row.eof()) return std::nullopt;
        fs::path relative(name);
        if (!valid_digest(digest) || !safe_relative(relative) ||
            !seen.insert(relative.generic_string()).second || result.size() >= 100000U)
            return std::nullopt;
        result.push_back({relative, size, digest});
    }
    if (in.bad() || result.empty()) return std::nullopt;
    return result;
}
}

BackupManager::BackupManager(fs::path source_root, fs::path backup_root,
                             const Sha256Provider& digest_provider)
    : source_root_(std::move(source_root)), backup_root_(std::move(backup_root)),
      digest_provider_(digest_provider) {}

BackupResult BackupManager::create_snapshot(const std::vector<fs::path>& files) const {
    std::error_code ec;
    const auto source = fs::weakly_canonical(source_root_, ec);
    if (ec || !fs::is_directory(source)) return {false, {}, "Source root unavailable"};
    fs::create_directories(backup_root_, ec);
    if (ec) return {false, {}, "Cannot create backup root"};
    const auto backup = fs::weakly_canonical(backup_root_, ec);
    if (ec) return {false, {}, "Cannot resolve backup root"};
    auto s = source.begin(); auto b = backup.begin();
    bool nested = true;
    for (; s != source.end(); ++s) {
        if (b == backup.end() || *s != *b) { nested = false; break; }
        ++b;
    }
    if (nested) return {false, {}, "Backup root must be outside source root"};
    if (files.empty()) return {false, {}, "No files selected"};

    const auto id = new_id();
    const auto stage = backup / (".staging-" + id);
    const auto published = backup / id;
    fs::create_directory(stage, ec);
    if (ec) return {false, {}, "Cannot create staging directory"};
    const auto cleanup = [&] { std::error_code ignored; fs::remove_all(stage, ignored); };
    std::vector<BackupFile> entries;
    for (const auto& relative : files) {
        if (!safe_relative(relative) || has_symlink(source, relative)) {
            cleanup(); return {false, {}, "Unsafe path or symbolic link"};
        }
        const auto input = source / relative;
        const auto status = fs::symlink_status(input, ec);
        if (ec || !fs::is_regular_file(status)) {
            cleanup(); return {false, {}, "Input is not a regular file"};
        }
        if (std::any_of(entries.begin(), entries.end(), [&](const BackupFile& item) {
            return item.relative_path == relative;
        })) { cleanup(); return {false, {}, "Duplicate input path"}; }

        const auto digest = digest_provider_.sha256_file(input);
        if (!digest || !valid_digest(*digest)) {
            cleanup(); return {false, {}, "SHA-256 provider failed"};
        }
        const auto size = fs::file_size(input, ec);
        if (ec) { cleanup(); return {false, {}, "Cannot read input size"}; }
        const auto output = stage / "files" / relative;
        fs::create_directories(output.parent_path(), ec);
        if (ec) { cleanup(); return {false, {}, "Cannot create snapshot tree"}; }
        fs::copy_file(input, output, fs::copy_options::none, ec);
        if (ec) { cleanup(); return {false, {}, "File copy failed"}; }
        const auto copied_size = fs::file_size(output, ec);
        const auto copied_digest = digest_provider_.sha256_file(output);
        if (ec || copied_size != size || !copied_digest || *copied_digest != *digest) {
            cleanup(); return {false, {}, "Copied file integrity check failed"};
        }
        entries.push_back({relative, size, *digest});
    }
    if (!write_manifest(stage / "manifest.txt", entries)) {
        cleanup(); return {false, {}, "Cannot write manifest"};
    }
    fs::rename(stage, published, ec);
    if (ec) { cleanup(); return {false, {}, "Cannot publish snapshot atomically"}; }
    return {true, id, {}};
}

VerificationResult BackupManager::verify_snapshot(const std::string& id) const {
    VerificationResult result;
    if (!valid_id(id)) { result.errors.push_back("Invalid snapshot ID"); return result; }
    const auto snapshot = backup_root_ / id;
    if (has_symlink(backup_root_, id)) {
        result.errors.push_back("Snapshot path contains a symbolic link"); return result;
    }
    const auto entries = read_manifest(snapshot / "manifest.txt");
    if (!entries) { result.errors.push_back("Manifest missing or malformed"); return result; }
    for (const auto& item : *entries) {
        const auto file = snapshot / "files" / item.relative_path;
        std::error_code ec;
        if (has_symlink(snapshot, fs::path("files") / item.relative_path) ||
            !fs::is_regular_file(fs::symlink_status(file, ec)) || ec) {
            result.errors.push_back("Missing or unsafe snapshot file: " + item.relative_path.generic_string());
            continue;
        }
        const auto size = fs::file_size(file, ec);
        const auto digest = digest_provider_.sha256_file(file);
        if (ec || size != item.size_bytes || !digest || *digest != item.sha256) {
            result.errors.push_back("Integrity mismatch: " + item.relative_path.generic_string());
            continue;
        }
        result.files.push_back(item);
    }
    result.valid = result.errors.empty() && result.files.size() == entries->size();
    return result;
}

BackupResult BackupManager::restore_snapshot(const std::string& id) const {
    const auto verified = verify_snapshot(id);
    if (!verified.valid) return {false, id, "Snapshot verification failed"};
    std::error_code ec;
    const auto source = fs::weakly_canonical(source_root_, ec);
    if (ec || !fs::is_directory(source)) return {false, id, "Source root unavailable"};
    const auto stage = source / (".automindai-restore-" + id);
    const auto rollback = source / (".automindai-rollback-" + id);
    if (fs::exists(stage) || fs::exists(rollback)) return {false, id, "Restore staging path exists"};
    fs::create_directory(stage, ec);
    if (ec) return {false, id, "Cannot create restore stage"};
    fs::create_directory(rollback, ec);
    if (ec) { fs::remove_all(stage); return {false, id, "Cannot create rollback directory"}; }
    const auto cleanup = [&] {
        std::error_code ignored; fs::remove_all(stage, ignored); fs::remove_all(rollback, ignored);
    };
    const auto snapshot_files = backup_root_ / id / "files";
    for (const auto& item : verified.files) {
        const auto staged = stage / item.relative_path;
        fs::create_directories(staged.parent_path(), ec);
        if (ec) { cleanup(); return {false, id, "Cannot prepare restore tree"}; }
        fs::copy_file(snapshot_files / item.relative_path, staged, fs::copy_options::none, ec);
        if (ec) { cleanup(); return {false, id, "Cannot stage restore file"}; }
        const auto digest = digest_provider_.sha256_file(staged);
        if (!digest || *digest != item.sha256) {
            cleanup(); return {false, id, "Staged restore integrity failure"};
        }
    }

    std::vector<fs::path> committed;
    bool immediate_rollback_failed = false;
    for (const auto& item : verified.files) {
        const auto target = source / item.relative_path;
        const auto staged = stage / item.relative_path;
        const auto old = rollback / item.relative_path;
        if (has_symlink(source, item.relative_path)) ec = std::make_error_code(std::errc::permission_denied);
        else fs::create_directories(target.parent_path(), ec);
        if (ec) break;
        const bool existed = fs::exists(target, ec);
        if (ec) break;
        if (existed) {
            if (!fs::is_regular_file(target, ec) || ec) {
                if (!ec) ec = std::make_error_code(std::errc::invalid_argument);
                break;
            }
            fs::create_directories(old.parent_path(), ec);
            if (ec) break;
            fs::rename(target, old, ec);
            if (ec) break;
        }
        fs::rename(staged, target, ec);
        if (ec) {
            if (existed) {
                std::error_code restore_error; fs::rename(old, target, restore_error);
                if (restore_error) immediate_rollback_failed = true;
            }
            break;
        }
        committed.push_back(item.relative_path);
    }
    if (ec) {
        bool rollback_ok = !immediate_rollback_failed;
        for (auto it = committed.rbegin(); it != committed.rend(); ++it) {
            std::error_code re;
            fs::remove(source / *it, re);
            if (re) rollback_ok = false;
            const auto old = rollback / *it;
            re.clear();
            if (fs::exists(old, re) && !re) {
                fs::rename(old, source / *it, re);
                if (re) rollback_ok = false;
            } else if (re) rollback_ok = false;
        }
        std::error_code ignored; fs::remove_all(stage, ignored);
        if (rollback_ok) {
            fs::remove_all(rollback, ignored);
            return {false, id, "Restore failed; original files rolled back"};
        }
        return {false, id, "Rollback incomplete; recovery data preserved at " + rollback.string()};
    }
    cleanup();
    return {true, id, {}};
}
} // namespace automind::backup
