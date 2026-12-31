#include "backup_controller.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
namespace {
fs::path to_path(const QString& value) {
#ifdef _WIN32
    return fs::path(value.toStdWString());
#else
    return fs::path(value.toStdString());
#endif
}
QString from_path(const fs::path& value) {
#ifdef _WIN32
    return QString::fromStdWString(value.wstring());
#else
    return QString::fromStdString(value.string());
#endif
}
bool is_within(const fs::path& parent, const fs::path& child) {
    auto p = parent.begin();
    auto c = child.begin();
    for (; p != parent.end(); ++p, ++c) {
        if (c == child.end() || *p != *c) return false;
    }
    return c != child.end();
}
}

BackupController::BackupController(QString configPath, QObject* parent)
    : QObject(parent), configPath_(std::move(configPath)) {
    QSettings defaults(configPath_, QSettings::IniFormat);
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (appData.isEmpty())
        appData = QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).filePath(QStringLiteral(".automindai-data"));
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    QString appConfig = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (appConfig.isEmpty()) appConfig = appData;
    if (appConfig.isEmpty()) appConfig = QDir::home().filePath(QStringLiteral(".config/AutoMindAI"));
    if (!QDir().mkpath(appConfig))
        setStatus(QStringLiteral("Не удалось создать каталог пользовательских настроек резервирования."));
    settingsPath_ = QDir(appConfig).filePath(QStringLiteral("backup-settings.ini"));
    QSettings settings(settingsPath_, QSettings::IniFormat);
    const auto value = [&settings, &defaults](const QString& key, const QVariant& fallback = {}) {
        return settings.contains(key) ? settings.value(key) : defaults.value(key, fallback);
    };
    sourceRoot_ = value(QStringLiteral("backup.source_root"), appData).toString();
    backupRoot_ = value(QStringLiteral("backup.root"),
        QDir(documents.isEmpty() ? home : documents).filePath(QStringLiteral("AutoMindAI Backups"))).toString();
    files_ = value(QStringLiteral("backup.files")).toStringList();
    autoBackupEnabled_ = value(QStringLiteral("backup.auto_enabled"), false).toBool();
    retentionCount_ = std::clamp(value(QStringLiteral("backup.keep_last"), 10).toInt(), 1, 1000);

    QDir().mkpath(sourceRoot_);
    const QString keyDirectory = appConfig + QStringLiteral("/backup");
    std::string keyError;
    auto key = keyStore_.load_or_create(to_path(keyDirectory + QStringLiteral("/master.key")), keyError);
    if (!key) {
        setStatus(QStringLiteral("Хранилище ключа недоступно: ") + QString::fromStdString(keyError));
        autoBackupEnabled_ = false;
    } else {
        masterKey_ = std::move(*key);
        rebuildManager();
        rebuildWatcher();
        refreshSnapshots();
        setStatus(QStringLiteral("Защищённое хранилище ключа готово. Новые копии шифруются AES-256-GCM."));
        // Seed managed application data only when the default AppData root is active.
        // A user-selected external source root must not be overwritten or reported as an error.
        std::error_code appDataError;
        const auto defaultDataRoot = fs::weakly_canonical(to_path(appData), appDataError);
        const auto configuredDataRoot = fs::weakly_canonical(to_path(sourceRoot_), appDataError);
        if (!appDataError && defaultDataRoot == configuredDataRoot)
            (void)includeApplicationData();
    }

    watcherTimer_.setInterval(2000);
    connect(&watcherTimer_, &QTimer::timeout, this, &BackupController::pollChanges);
    debounceTimer_.setSingleShot(true);
    debounceTimer_.setInterval(1500);
    connect(&debounceTimer_, &QTimer::timeout, this, [this]() {
        if (autoBackupEnabled_) createSnapshot();
    });
    watcherTimer_.start();
    if (autoBackupEnabled_ && !sourceMatchesLatestSnapshot()) debounceTimer_.start();
}

BackupController::~BackupController() {
    watcherTimer_.stop();
    debounceTimer_.stop();
    watcher_.reset();
    manager_.reset();
    automind::backup::secure_clear_key(masterKey_);
}

QString BackupController::status() const { return status_; }
QString BackupController::sourceRoot() const { return sourceRoot_; }
QString BackupController::backupRoot() const { return backupRoot_; }
QStringList BackupController::files() const { return files_; }
QVariantList BackupController::snapshots() const { return snapshots_; }
bool BackupController::autoBackupEnabled() const { return autoBackupEnabled_; }
int BackupController::retentionCount() const { return retentionCount_; }

void BackupController::setStatus(QString value) {
    if (status_ == value) return;
    status_ = std::move(value);
    emit statusChanged();
}

void BackupController::saveSettings() const {
    QSettings settings(settingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("backup.source_root"), sourceRoot_);
    settings.setValue(QStringLiteral("backup.root"), backupRoot_);
    settings.setValue(QStringLiteral("backup.files"), files_);
    settings.setValue(QStringLiteral("backup.auto_enabled"), autoBackupEnabled_);
    settings.setValue(QStringLiteral("backup.keep_last"), retentionCount_);
    settings.sync();
}

void BackupController::rebuildManager() {
    manager_.reset();
    if (masterKey_.size() == 32U) {
        manager_ = std::make_unique<automind::backup::BackupManager>(
            to_path(sourceRoot_), to_path(backupRoot_), crypto_, masterKey_);
    }
}

void BackupController::rebuildWatcher() {
    watcher_.reset();
    if (!manager_ || files_.isEmpty()) return;
    std::vector<fs::path> allowlist;
    allowlist.reserve(static_cast<std::size_t>(files_.size()));
    for (const auto& file : files_) allowlist.emplace_back(to_path(file));
    watcher_ = std::make_unique<automind::backup::BackupChangeWatcher>(
        to_path(sourceRoot_), std::move(allowlist), crypto_);
    (void)watcher_->poll();
}

bool BackupController::sourceMatchesLatestSnapshot() const {
    if (!manager_ || files_.isEmpty()) return true;

    const auto snapshots = manager_->list_snapshots();
    if (snapshots.empty() || !snapshots.front().valid) return false;
    const auto verified = manager_->verify_snapshot(snapshots.front().id);
    if (!verified.valid) return false;

    std::error_code ec;
    const auto source = fs::weakly_canonical(to_path(sourceRoot_), ec);
    if (ec || !fs::is_directory(source)) return false;

    std::size_t current_file_count = 0;
    for (const auto& file : files_) {
        const auto relative = to_path(file);
        if (relative.empty() || relative.is_absolute() ||
            relative.has_root_name() || relative.has_root_directory()) return false;

        const auto candidate = source / relative;
        const auto status = fs::symlink_status(candidate, ec);
        if (ec == std::errc::no_such_file_or_directory ||
            (!ec && status.type() == fs::file_type::not_found)) {
            ec.clear();
            continue;
        }
        if (ec || fs::is_symlink(status) || !fs::is_regular_file(status)) return false;

        const auto canonical = fs::canonical(candidate, ec);
        if (ec || !is_within(source, canonical)) return false;
        const auto size = fs::file_size(candidate, ec);
        if (ec) return false;
        const auto digest = crypto_.sha256_file(candidate);
        if (!digest) return false;

        const auto previous = std::find_if(
            verified.files.begin(), verified.files.end(),
            [&relative](const automind::backup::BackupFile& item) {
                return item.relative_path == relative;
            });
        if (previous == verified.files.end() ||
            previous->size_bytes != size || previous->sha256 != *digest) return false;
        ++current_file_count;
    }

    // An entirely missing allowlist cannot produce a valid empty snapshot.
    if (current_file_count == 0U) return true;
    return current_file_count == verified.files.size();
}

bool BackupController::setSourceRoot(const QString& path) {
    const fs::path candidate = to_path(path);
    std::error_code ec;
    const auto canonical = fs::weakly_canonical(candidate, ec);
    if (ec || !fs::is_directory(canonical)) {
        setStatus(QStringLiteral("Папка исходных данных не существует или недоступна."));
        return false;
    }
    const auto backup = fs::weakly_canonical(to_path(backupRoot_), ec);
    if (!ec && (canonical == backup || is_within(canonical, backup))) {
        setStatus(QStringLiteral("Папка резервных копий должна находиться вне исходной папки."));
        return false;
    }
    sourceRoot_ = from_path(canonical);
    files_.clear();
    autoBackupEnabled_ = false;
    debounceTimer_.stop();
    rebuildManager();
    rebuildWatcher();
    saveSettings();
    emit settingsChanged();
    emit filesChanged();
    setStatus(QStringLiteral("Папка исходных данных изменена. Список файлов очищен — выберите файлы заново."));
    return true;
}

bool BackupController::setBackupRoot(const QString& path) {
    const fs::path candidate = to_path(path);
    std::error_code ec;
    const auto source = fs::weakly_canonical(to_path(sourceRoot_), ec);
    if (ec) return false;
    const auto backup = fs::weakly_canonical(candidate, ec);
    if (ec || source == backup || is_within(source, backup)) {
        setStatus(QStringLiteral("Папка резервных копий должна находиться вне исходной папки."));
        return false;
    }
    fs::create_directories(backup, ec);
    if (ec) {
        setStatus(QStringLiteral("Не удалось создать папку резервных копий."));
        return false;
    }
    backupRoot_ = from_path(backup);
    rebuildManager();
    saveSettings();
    emit settingsChanged();
    refreshSnapshots();
    setStatus(QStringLiteral("Папка резервных копий изменена."));
    return true;
}

bool BackupController::addFiles(const QVariantList& paths) {
    const auto root = fs::weakly_canonical(to_path(sourceRoot_));
    bool added = false;
    for (const auto& value : paths) {
        const QUrl url = value.toUrl();
        const QString raw = url.isLocalFile() ? url.toLocalFile() : value.toString();
        if (raw.isEmpty()) continue;
        std::error_code ec;
        const auto absolute = fs::weakly_canonical(to_path(raw), ec);
        if (ec || !fs::is_regular_file(absolute) || !is_within(root, absolute)) continue;
        const auto relative = absolute.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) continue;
        const QString stored = from_path(relative);
        if (!files_.contains(stored)) {
            files_.append(stored);
            added = true;
        }
    }
    if (!added) {
        setStatus(QStringLiteral("Файлы не добавлены: выберите обычные файлы внутри исходной папки."));
        return false;
    }
    saveSettings();
    rebuildWatcher();
    emit filesChanged();
    if (autoBackupEnabled_) debounceTimer_.start();
    setStatus(QStringLiteral("Список файлов для резервирования обновлён."));
    return true;
}

bool BackupController::removeFile(int index) {
    if (index < 0 || index >= files_.size()) return false;
    files_.removeAt(index);
    if (files_.isEmpty()) {
        autoBackupEnabled_ = false;
        debounceTimer_.stop();
    }
    saveSettings();
    emit settingsChanged();
    rebuildWatcher();
    if (autoBackupEnabled_) debounceTimer_.start();
    emit filesChanged();
    return true;
}

bool BackupController::createSnapshot() {
    if (!manager_ || masterKey_.size() != 32U) {
        setStatus(QStringLiteral("Хранилище ключа не готово."));
        return false;
    }
    if (files_.isEmpty()) {
        setStatus(QStringLiteral("Сначала добавьте файлы в список резервирования."));
        return false;
    }
    std::vector<fs::path> allowlist;
    allowlist.reserve(static_cast<std::size_t>(files_.size()));
    QStringList missingFiles;
    std::error_code ec;
    const auto source = fs::weakly_canonical(to_path(sourceRoot_), ec);
    if (ec || !fs::is_directory(source)) {
        setStatus(QStringLiteral("Папка исходных данных недоступна."));
        return false;
    }

    // A deleted allowlisted file must not block a snapshot of the remaining files.
    // Keep it in the configured allowlist so the watcher can detect its recreation.
    for (const auto& file : files_) {
        const fs::path relative = to_path(file);
        const auto candidate = source / relative;
        const auto status = fs::symlink_status(candidate, ec);
        if (ec == std::errc::no_such_file_or_directory ||
            (!ec && status.type() == fs::file_type::not_found)) {
            missingFiles.append(file);
            ec.clear();
            continue;
        }
        if (ec) {
            setStatus(QStringLiteral("Не удалось проверить файл: ") + file);
            return false;
        }
        if (fs::is_symlink(status) || !fs::is_regular_file(status)) {
            setStatus(QStringLiteral("Резервирование остановлено: обнаружена ссылка или не обычный файл: ") + file);
            return false;
        }
        allowlist.push_back(relative);
    }

    if (allowlist.empty()) {
        setStatus(missingFiles.isEmpty()
            ? QStringLiteral("Нет файлов для резервирования.")
            : QStringLiteral("Все выбранные файлы отсутствуют. Старые резервные копии сохранены."));
        return false;
    }

    const auto result = manager_->create_snapshot(allowlist);
    if (!result.success) {
        setStatus(QStringLiteral("Ошибка создания копии: ") + QString::fromStdString(result.error));
        return false;
    }
    const auto pruned = manager_->prune_snapshots(static_cast<std::size_t>(retentionCount_), false);
    refreshSnapshots();
    QString message = QStringLiteral("Создана зашифрованная копия: ") + QString::fromStdString(result.snapshot_id);
    if (!missingFiles.isEmpty()) {
        message += QStringLiteral(". Пропущено отсутствующих файлов: ") +
                   QString::number(missingFiles.size()) +
                   QStringLiteral(". Предыдущие копии сохранены.");
    }
    if (!pruned.errors.empty()) message += QStringLiteral(". Очистка пропущена: ") + QString::fromStdString(pruned.errors.front());
    setStatus(message);
    return true;
}

void BackupController::refreshSnapshots() {
    snapshots_.clear();
    if (manager_) {
        for (const auto& item : manager_->list_snapshots()) {
            QVariantMap row;
            row.insert(QStringLiteral("id"), QString::fromStdString(item.id));
            row.insert(QStringLiteral("valid"), item.valid);
            row.insert(QStringLiteral("version"), item.format_version);
            row.insert(QStringLiteral("errors"), QString::fromStdString(
                item.errors.empty() ? std::string{} : item.errors.front()));
            snapshots_.push_back(row);
        }
    }
    emit snapshotsChanged();
}

bool BackupController::verifySnapshot(const QString& id) {
    if (!manager_) return false;
    const auto result = manager_->verify_snapshot(id.toStdString());
    setStatus(result.valid ? QStringLiteral("Резервная копия проверена: целостность подтверждена.")
                           : QStringLiteral("Проверка не пройдена: ") +
                             QString::fromStdString(result.errors.empty() ? "неизвестная ошибка" : result.errors.front()));
    return result.valid;
}

bool BackupController::restoreSnapshot(const QString& id, bool userConfirmed) {
    if (!userConfirmed) {
        setStatus(QStringLiteral("Восстановление отменено."));
        return false;
    }
    if (!manager_) return false;
    const auto result = manager_->restore_snapshot(id.toStdString());
    refreshSnapshots();
    if (result.success) rebuildWatcher();
    setStatus(result.success ? QStringLiteral("Восстановление завершено. Файлы восстановлены из проверенной копии.")
                             : QStringLiteral("Ошибка восстановления: ") + QString::fromStdString(result.error));
    return result.success;
}

bool BackupController::setAutoBackupEnabled(bool enabled) {
    if (enabled && (!manager_ || files_.isEmpty())) {
        setStatus(QStringLiteral("Для автоматического резервирования сначала настройте ключ и список файлов."));
        return false;
    }
    autoBackupEnabled_ = enabled;
    if (enabled) debounceTimer_.start();
    else debounceTimer_.stop();
    saveSettings();
    emit settingsChanged();
    setStatus(enabled ? QStringLiteral("Автоматическое резервирование включено. Проверка изменений каждые 2 секунды.")
                      : QStringLiteral("Автоматическое резервирование выключено."));
    return true;
}

bool BackupController::setRetentionCount(int count) {
    if (count < 1 || count > 1000) return false;
    retentionCount_ = count;
    saveSettings();
    emit settingsChanged();
    return true;
}

bool BackupController::includeApplicationData() {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (appData.isEmpty()) {
        const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
        if (!home.isEmpty()) appData = QDir(home).filePath(QStringLiteral(".automindai-data"));
    }
    if (appData.isEmpty()) {
        setStatus(QStringLiteral("Не удалось определить каталог данных AutoMindAI."));
        return false;
    }

    std::error_code ec;
    const auto expectedRoot = fs::weakly_canonical(to_path(appData), ec);
    if (ec) {
        setStatus(QStringLiteral("Не удалось проверить каталог данных AutoMindAI: ") +
                  QString::fromStdString(ec.message()));
        return false;
    }
    const auto configuredRoot = fs::weakly_canonical(to_path(sourceRoot_), ec);
    if (ec || configuredRoot != expectedRoot) {
        setStatus(QStringLiteral("Для включения данных приложения выберите исходную папку AutoMindAI: ") + appData);
        return false;
    }

    // Only durable application state is included. Credentials, DPAPI key files,
    // model caches and temporary/runtime files are deliberately excluded.
    const QStringList managedFiles{
        QStringLiteral("data/chat_history.json"),
        QStringLiteral("data/memory.bin"),
        QStringLiteral("data/knowledge.bin"),
        QStringLiteral("data/memory_revisions.log"),
        QStringLiteral("user-settings.ini"),
        QStringLiteral("avatar_models/assistant_avatar.glb"),
        QStringLiteral("avatar_models/assistant_avatar.gltf")
    };

    bool changed = false;
    for (const QString& relative : managedFiles) {
        const fs::path relativePath = to_path(relative);
        if (relativePath.empty() || relativePath.is_absolute() ||
            relativePath.has_root_name() || relativePath.has_root_directory()) continue;
        bool safe = true;
        for (const auto& part : relativePath) {
            if (part == "." || part == ".." || part.empty()) { safe = false; break; }
        }
        if (!safe) continue;

        const fs::path candidate = configuredRoot / relativePath;
        const auto status = fs::symlink_status(candidate, ec);
        if (!ec && status.type() != fs::file_type::not_found) {
            if (fs::is_symlink(status) || !fs::is_regular_file(status)) {
                setStatus(QStringLiteral("Автоматический список остановлен: небезопасный путь: ") + relative);
                return false;
            }
            const auto canonicalFile = fs::canonical(candidate, ec);
            if (ec || !is_within(configuredRoot, canonicalFile)) {
                setStatus(QStringLiteral("Файл данных находится вне каталога приложения: ") + relative);
                return false;
            }
        } else if (ec == std::errc::no_such_file_or_directory ||
                   (!ec && status.type() == fs::file_type::not_found)) {
            ec.clear(); // Keep absent paths registered so their later creation is monitored.
        } else if (ec) {
            setStatus(QStringLiteral("Не удалось проверить путь данных: ") + relative);
            return false;
        }

        if (!files_.contains(relative)) {
            files_.append(relative);
            changed = true;
        }
    }

    if (changed) {
        saveSettings();
        rebuildWatcher();
        emit filesChanged();
    }
    setStatus(changed
        ? QStringLiteral("Данные AutoMindAI добавлены в список защиты. Автоматическое резервирование пока выключено.")
        : QStringLiteral("Список данных AutoMindAI уже актуален."));
    return true;
}

void BackupController::pollChanges() {
    if (!autoBackupEnabled_ || !watcher_) return;
    ++watcherPollCount_;
    const bool force_hash_scan = (watcherPollCount_ % 30U) == 0U;
    const auto changes = watcher_->poll(force_hash_scan);
    bool should_backup = false;
    bool removed = false;
    for (const auto& change : changes) {
        if (change.kind == automind::backup::BackupChangeKind::removed) removed = true;
        else should_backup = true;
    }
    if (should_backup) {
        setStatus(QStringLiteral("Обнаружены изменения. Резервная копия будет создана после паузы записи."));
        debounceTimer_.start();
    } else if (removed) {
        setStatus(QStringLiteral("Обнаружено удаление файла. Существующие резервные копии сохранены; удаление автоматически не применяется к копиям."));
    }
}
