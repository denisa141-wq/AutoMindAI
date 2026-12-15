#include "backup/backup_change_watcher.hpp"
#include <algorithm>
#include <cctype>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace automind::backup {
namespace fs = std::filesystem;
namespace {
std::string path_to_utf8(const fs::path& path) {
    const auto encoded = path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(encoded.data()), encoded.size());
}
bool safe_watch_path(const fs::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory())
        return false;
    for (const auto& part : path)
        if (part == "." || part == ".." || part.empty()) return false;
    const auto text = path_to_utf8(path);
    return text.find('\\') == std::string::npos &&
           text.find(':') == std::string::npos &&
           text.find('\n') == std::string::npos &&
           text.find('\r') == std::string::npos &&
           text.find('\0') == std::string::npos;
}
bool contains_symlink(const fs::path& root, const fs::path& relative) {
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
}

BackupChangeWatcher::BackupChangeWatcher(fs::path source_root,
    std::vector<fs::path> allowlist, const Sha256Provider& crypto_provider,
    std::shared_ptr<BackupOperationGate> operation_gate)
    : source_root_(std::move(source_root)), crypto_provider_(crypto_provider),
      operation_gate_(operation_gate ? std::move(operation_gate) : std::make_shared<BackupOperationGate>()) {
    std::unordered_set<std::string> seen;
    for (auto& path : allowlist) {
        if (!safe_watch_path(path)) continue;
        const auto key = path_to_utf8(path);
        if (seen.insert(key).second) allowlist_.push_back(std::move(path));
    }
}

std::vector<BackupChange> BackupChangeWatcher::poll(bool force_hash_scan) {
    auto operation_guard = operation_gate_->acquire();
    std::vector<BackupChange> changes;
    std::error_code ec;
    const auto root = fs::weakly_canonical(source_root_, ec);
    if (ec || !fs::is_directory(root)) return changes;

    std::map<std::string, Fingerprint> current;
    for (const auto& relative : allowlist_) {
        const auto key = relative.generic_string();
        Fingerprint fingerprint;
        const auto path = root / relative;
        if (!contains_symlink(root, relative)) {
            const auto status = fs::symlink_status(path, ec);
            if (!ec && fs::is_regular_file(status)) {
                fingerprint.exists = true;
                fingerprint.size = fs::file_size(path, ec);
                if (!ec) fingerprint.modified = fs::last_write_time(path, ec);
                if (!ec) {
                    const auto old = previous_.find(key);
                    const bool metadata_changed = old == previous_.end() ||
                        !old->second.exists || old->second.size != fingerprint.size ||
                        old->second.modified != fingerprint.modified;
                    if (!initialized_ || force_hash_scan || metadata_changed) {
                        const auto digest = crypto_provider_.sha256_file(path);
                        if (digest) {
                            fingerprint.digest = *digest;
                        } else {
                            const auto previous_fingerprint = previous_.find(key);
                            if (previous_fingerprint != previous_.end())
                                fingerprint = previous_fingerprint->second;
                            else
                                fingerprint.exists = false;
                        }
                    } else {
                        fingerprint.digest = old->second.digest;
                    }
                } else fingerprint.exists = false;
            }
        }
        ec.clear();
        current.emplace(key, fingerprint);

        if (!initialized_) continue;
        const auto old = previous_.find(key);
        const bool had = old != previous_.end() && old->second.exists;
        if (!had && fingerprint.exists) {
            changes.push_back({relative, BackupChangeKind::created});
        } else if (had && !fingerprint.exists) {
            changes.push_back({relative, BackupChangeKind::removed});
        } else if (had && fingerprint.exists &&
                   (old->second.size != fingerprint.size ||
                    old->second.modified != fingerprint.modified ||
                    (force_hash_scan && old->second.digest != fingerprint.digest))) {
            changes.push_back({relative, BackupChangeKind::modified});
        }
    }
    previous_ = std::move(current);
    initialized_ = true;
    return changes;
}

void BackupChangeWatcher::reset() {
    auto operation_guard = operation_gate_->acquire();
    previous_.clear();
    initialized_ = false;
}

} // namespace automind::backup
