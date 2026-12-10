#include "backup/backup_rotation_journal.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <string_view>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <system_error>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace automind::backup {
namespace fs = std::filesystem;
namespace {
constexpr std::string_view kMagic = "AUTOMINDAI_ROTATION_JOURNAL_V1";
constexpr std::size_t kMaxJournalBytes = 64U * 1024U;
std::atomic<unsigned long long> g_temp_sequence{0U};

std::string path_to_utf8(const fs::path& value) {
    const auto encoded = value.generic_u8string();
    return std::string(reinterpret_cast<const char*>(encoded.data()), encoded.size());
}

fs::path path_from_utf8(const std::string& value) {
    std::u8string encoded;
    encoded.reserve(value.size());
    for (const unsigned char byte : value) encoded.push_back(static_cast<char8_t>(byte));
    return fs::path(encoded);
}

bool valid_digest(std::string_view value) {
    return value.size() == 64U && std::all_of(value.begin(), value.end(),
        [](unsigned char ch) { return std::isxdigit(ch) != 0; });
}

bool valid_transaction_id(std::string_view value) {
    return !value.empty() && value.size() <= 80U && std::all_of(value.begin(), value.end(),
        [](unsigned char ch) { return std::isalnum(ch) != 0 || ch == '-' || ch == '_'; });
}

bool constant_time_equal(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) return false;
    unsigned char difference = 0U;
    for (std::size_t i = 0; i < left.size(); ++i) {
        const auto a = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(left[i])));
        const auto b = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(right[i])));
        difference = static_cast<unsigned char>(difference | (a ^ b));
    }
    return difference == 0U;
}

bool valid_journal(const BackupRotationJournal& value) {
    const auto phase = static_cast<unsigned int>(value.phase);
    if (!valid_transaction_id(value.transaction_id) || phase > 3U ||
        !valid_digest(value.old_key_fingerprint) || !valid_digest(value.new_key_fingerprint)) return false;
    const std::array<fs::path, 6> paths{
        value.active_store, value.staged_store, value.rollback_store,
        value.active_key_file, value.staged_key_file, value.rollback_key_file
    };
    std::unordered_set<std::string> unique;
    for (const auto& path : paths) {
        if (path.empty() || !path.is_absolute() || path.filename().empty()) return false;
        if (!unique.insert(path.lexically_normal().generic_string()).second) return false;
    }
    const auto store_parent = value.active_store.lexically_normal().parent_path();
    const auto key_parent = value.active_key_file.lexically_normal().parent_path();
    if (value.staged_store.lexically_normal().parent_path() != store_parent ||
        value.rollback_store.lexically_normal().parent_path() != store_parent ||
        value.staged_key_file.lexically_normal().parent_path() != key_parent ||
        value.rollback_key_file.lexically_normal().parent_path() != key_parent) return false;
    return true;
}

std::string serialize(const BackupRotationJournal& journal) {
    std::ostringstream out;
    out << kMagic << '\n'
        << "transaction " << std::quoted(journal.transaction_id) << '\n'
        << "phase " << static_cast<unsigned int>(journal.phase) << '\n'
        << "active_store " << std::quoted(path_to_utf8(journal.active_store)) << '\n'
        << "staged_store " << std::quoted(path_to_utf8(journal.staged_store)) << '\n'
        << "rollback_store " << std::quoted(path_to_utf8(journal.rollback_store)) << '\n'
        << "active_key " << std::quoted(path_to_utf8(journal.active_key_file)) << '\n'
        << "staged_key " << std::quoted(path_to_utf8(journal.staged_key_file)) << '\n'
        << "rollback_key " << std::quoted(path_to_utf8(journal.rollback_key_file)) << '\n'
        << "old_key_fingerprint " << journal.old_key_fingerprint << '\n'
        << "new_key_fingerprint " << journal.new_key_fingerprint << '\n';
    return out.str();
}

bool write_temp_file(const fs::path& path, std::string_view bytes, std::string& error) {
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
        FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (file == INVALID_HANDLE_VALUE) { error = "Cannot create exclusive journal staging file"; return false; }
    std::size_t offset = 0U;
    bool ok = true;
    while (offset < bytes.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
            bytes.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0U;
        if (!WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) || written != chunk) {
            ok = false; break;
        }
        offset += written;
    }
    ok = ok && FlushFileBuffers(file) != 0;
    CloseHandle(file);
    if (!ok) { DeleteFileW(path.c_str()); error = "Cannot flush journal staging file"; }
    return ok;
#else
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL
#ifdef O_NOFOLLOW
        | O_NOFOLLOW
#endif
        , 0600);
    if (fd < 0) { error = "Cannot create exclusive journal staging file"; return false; }
    std::size_t offset = 0U;
    while (offset < bytes.size()) {
        const auto count = ::write(fd, bytes.data() + offset, bytes.size() - offset);
        if (count <= 0) break;
        offset += static_cast<std::size_t>(count);
    }
    const bool flushed = offset == bytes.size() && ::fsync(fd) == 0;
    ::close(fd);
    if (!flushed) { ::unlink(path.c_str()); error = "Cannot flush journal staging file"; }
    return flushed;
#endif
}

bool flush_parent(const fs::path& path) {
#ifdef _WIN32
    (void)path;
    return true; // MoveFileExW with WRITE_THROUGH persists the rename metadata.
#else
    const int fd = ::open(path.parent_path().c_str(), O_RDONLY
#ifdef O_DIRECTORY
        | O_DIRECTORY
#endif
    );
    if (fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    ::close(fd);
    return ok;
#endif
}

bool safe_journal_path(const fs::path& path, std::string& error) {
    if (path.empty() || !path.is_absolute() || path.filename().empty() || path.parent_path().empty()) {
        error = "Journal path must be an absolute file path"; return false;
    }
    std::error_code ec;
    const auto parent_status = fs::symlink_status(path.parent_path(), ec);
    if (ec || fs::is_symlink(parent_status) || !fs::is_directory(parent_status)) {
        error = "Journal parent must be an existing real directory"; return false;
    }
#ifndef _WIN32
    struct stat parent_info{};
    if (::stat(path.parent_path().c_str(), &parent_info) != 0 ||
        parent_info.st_uid != ::getuid() || (parent_info.st_mode & 0077) != 0) {
        error = "Journal directory must be owned by this user and have mode 0700"; return false;
    }
#endif
    const auto existing = fs::symlink_status(path, ec);
    const bool missing = ec == std::errc::no_such_file_or_directory ||
        (!ec && existing.type() == fs::file_type::not_found);
    if (missing) {
        ec.clear();
    } else if (ec) {
        error = "Cannot inspect journal path"; return false;
    } else if (fs::is_symlink(existing) || !fs::is_regular_file(existing)) {
        error = "Existing journal path is not a regular file"; return false;
    }
#ifndef _WIN32
    if (!missing) {
        struct stat file_info{};
        if (::lstat(path.c_str(), &file_info) != 0 || !S_ISREG(file_info.st_mode) ||
            file_info.st_uid != ::getuid() || file_info.st_nlink != 1 ||
            (file_info.st_mode & 0077) != 0) {
            error = "Existing journal must be owned by this user and have mode 0600"; return false;
        }
    }
#endif
    error.clear();
    return true;
}
}

std::optional<std::string> BackupRotationJournalStore::key_fingerprint(
    std::span<const std::uint8_t> key, const Sha256Provider& crypto) {
    if (key.size() != 32U) return std::nullopt;
    const auto value = crypto.hmac_sha256("AutoMindAI backup rotation key fingerprint v1", key);
    if (!value || !valid_digest(*value)) return std::nullopt;
    return value;
}

bool BackupRotationJournalStore::save_atomic(const fs::path& journal_file,
    const BackupRotationJournal& journal, std::span<const std::uint8_t> old_key,
    std::span<const std::uint8_t> new_key, const Sha256Provider& crypto,
    std::string& error) const {
    error.clear();
    if (old_key.size() != 32U || new_key.size() != 32U) {
        error = "Rotation journal requires two 32-byte keys"; return false;
    }
    BackupRotationJournal authenticated = journal;
    const auto old_fingerprint = key_fingerprint(old_key, crypto);
    const auto new_fingerprint = key_fingerprint(new_key, crypto);
    if (!old_fingerprint || !new_fingerprint) {
        error = "Cannot calculate rotation key fingerprints"; return false;
    }
    authenticated.old_key_fingerprint = *old_fingerprint;
    authenticated.new_key_fingerprint = *new_fingerprint;
    if (!valid_journal(authenticated)) {
        error = "Rotation journal contains invalid identifiers, phases, or paths"; return false;
    }
    if (!safe_journal_path(journal_file, error)) return false;
    const auto body = serialize(authenticated);
    const auto mac = crypto.hmac_sha256(body, old_key);
    if (!mac || !valid_digest(*mac)) { error = "Cannot authenticate rotation journal"; return false; }
    const std::string bytes = body + "HMAC-SHA256 " + *mac + "\n";
    if (bytes.size() > kMaxJournalBytes) { error = "Rotation journal exceeds size limit"; return false; }

    fs::path temporary;
    bool created = false;
    for (unsigned int attempt = 0U; attempt < 16U && !created; ++attempt) {
        temporary = journal_file;
        temporary += ".tmp-" + std::to_string(++g_temp_sequence);
        created = write_temp_file(temporary, bytes, error);
    }
    if (!created) {
        if (error.empty()) error = "Cannot allocate a unique journal staging file";
        return false;
    }
#ifdef _WIN32
    const bool published = MoveFileExW(temporary.c_str(), journal_file.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    const bool published = ::rename(temporary.c_str(), journal_file.c_str()) == 0;
#endif
    if (!published) {
        std::error_code ignored; fs::remove(temporary, ignored);
        error = "Cannot atomically publish rotation journal"; return false;
    }
    if (!flush_parent(journal_file)) {
        error = "Journal was published but its parent directory could not be flushed";
        return false;
    }
    return true;
}

std::optional<BackupRotationJournal> BackupRotationJournalStore::load(
    const fs::path& journal_file, std::span<const std::uint8_t> old_key,
    const Sha256Provider& crypto, std::string& error) const {
    error.clear();
    if (old_key.size() != 32U || !safe_journal_path(journal_file, error)) {
        if (error.empty()) error = "Old rotation key must contain exactly 32 bytes";
        return std::nullopt;
    }
    std::error_code ec;
    const auto size = fs::file_size(journal_file, ec);
    if (ec || size == 0U || size > kMaxJournalBytes) {
        error = "Rotation journal size is invalid"; return std::nullopt;
    }
    std::ifstream input(journal_file, std::ios::binary);
    if (!input) { error = "Cannot open rotation journal"; return std::nullopt; }
    const std::string raw((std::istreambuf_iterator<char>(input)), {});
    if (input.bad()) { error = "Cannot read complete rotation journal"; return std::nullopt; }
    const auto marker = raw.rfind("HMAC-SHA256 ");
    if (marker == std::string::npos || marker == 0U || raw[marker - 1U] != '\n') {
        error = "Rotation journal authentication record is missing"; return std::nullopt;
    }
    const auto body = raw.substr(0U, marker);
    auto mac = raw.substr(marker + 12U);
    if (!mac.empty() && mac.back() == '\n') mac.pop_back();
    if (mac.find('\n') != std::string::npos || !valid_digest(mac)) {
        error = "Rotation journal authentication record is malformed"; return std::nullopt;
    }
    const auto expected = crypto.hmac_sha256(body, old_key);
    if (!expected || !valid_digest(*expected) || !constant_time_equal(mac, *expected)) {
        error = "Rotation journal authentication failed"; return std::nullopt;
    }

    std::istringstream rows(body);
    std::string line, label, value;
    BackupRotationJournal result;
    if (!std::getline(rows, line) || line != kMagic) {
        error = "Unsupported rotation journal version"; return std::nullopt;
    }
    auto read_quoted = [&](std::string_view expected_label, std::string& output) {
        if (!std::getline(rows, line)) return false;
        std::istringstream row(line);
        if (!(row >> label) || label != expected_label || !(row >> std::quoted(output))) return false;
        row >> std::ws;
        return row.eof();
    };
    if (!read_quoted("transaction", result.transaction_id) ||
        !std::getline(rows, line)) {
        error = "Rotation journal header is malformed"; return std::nullopt;
    }
    {
        std::istringstream row(line);
        unsigned int phase = 0U;
        if (!(row >> label >> phase) || label != "phase" || phase > 3U) {
            error = "Rotation journal phase is invalid"; return std::nullopt;
        }
        row >> std::ws;
        if (!row.eof()) { error = "Rotation journal phase has trailing data"; return std::nullopt; }
        result.phase = static_cast<BackupRotationPhase>(phase);
    }
    std::string path_value;
    if (!read_quoted("active_store", path_value)) { error = "Active store path is malformed"; return std::nullopt; }
    result.active_store = path_from_utf8(path_value);
    if (!read_quoted("staged_store", path_value)) { error = "Staged store path is malformed"; return std::nullopt; }
    result.staged_store = path_from_utf8(path_value);
    if (!read_quoted("rollback_store", path_value)) { error = "Rollback store path is malformed"; return std::nullopt; }
    result.rollback_store = path_from_utf8(path_value);
    if (!read_quoted("active_key", path_value)) { error = "Active key path is malformed"; return std::nullopt; }
    result.active_key_file = path_from_utf8(path_value);
    if (!read_quoted("staged_key", path_value)) { error = "Staged key path is malformed"; return std::nullopt; }
    result.staged_key_file = path_from_utf8(path_value);
    if (!read_quoted("rollback_key", path_value)) { error = "Rollback key path is malformed"; return std::nullopt; }
    result.rollback_key_file = path_from_utf8(path_value);
    if (!std::getline(rows, line)) { error = "Old key fingerprint is missing"; return std::nullopt; }
    {
        std::istringstream row(line);
        if (!(row >> label >> result.old_key_fingerprint) || label != "old_key_fingerprint") {
            error = "Old key fingerprint is malformed"; return std::nullopt;
        }
        row >> std::ws; if (!row.eof()) { error = "Old key fingerprint has trailing data"; return std::nullopt; }
    }
    if (!std::getline(rows, line)) { error = "New key fingerprint is missing"; return std::nullopt; }
    {
        std::istringstream row(line);
        if (!(row >> label >> result.new_key_fingerprint) || label != "new_key_fingerprint") {
            error = "New key fingerprint is malformed"; return std::nullopt;
        }
        row >> std::ws; if (!row.eof()) { error = "New key fingerprint has trailing data"; return std::nullopt; }
    }
    if (std::getline(rows, line) || rows.bad() || !valid_journal(result)) {
        error = "Rotation journal contains trailing data or invalid paths"; return std::nullopt;
    }
    const auto old_fingerprint = key_fingerprint(old_key, crypto);
    if (!old_fingerprint || !constant_time_equal(result.old_key_fingerprint, *old_fingerprint)) {
        error = "Rotation journal does not match the supplied old key"; return std::nullopt;
    }
    return result;
}

bool BackupRotationJournalStore::verify_new_key(const BackupRotationJournal& journal,
    std::span<const std::uint8_t> new_key, const Sha256Provider& crypto) const {
    const auto fingerprint = key_fingerprint(new_key, crypto);
    return fingerprint && valid_digest(journal.new_key_fingerprint) &&
        constant_time_equal(*fingerprint, journal.new_key_fingerprint);
}

bool BackupRotationJournalStore::remove(const fs::path& journal_file, std::string& error) const {
    error.clear();
    if (!safe_journal_path(journal_file, error)) return false;
    std::error_code ec;
    if (!fs::remove(journal_file, ec) || ec) {
        error = "Cannot remove rotation journal"; return false;
    }
    if (!flush_parent(journal_file)) {
        error = "Journal was removed but its parent directory could not be flushed"; return false;
    }
    return true;
}

} // namespace automind::backup
