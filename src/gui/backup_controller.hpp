#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QTimer>

#include "backup/backup_change_watcher.hpp"
#include "backup/backup_key_store.hpp"
#include "backup/backup_manager.hpp"
#include "backup/platform_crypto.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

class BackupController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString sourceRoot READ sourceRoot NOTIFY settingsChanged)
    Q_PROPERTY(QString backupRoot READ backupRoot NOTIFY settingsChanged)
    Q_PROPERTY(QStringList files READ files NOTIFY filesChanged)
    Q_PROPERTY(QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
    Q_PROPERTY(bool autoBackupEnabled READ autoBackupEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int retentionCount READ retentionCount NOTIFY settingsChanged)

public:
    explicit BackupController(QString configPath, QObject* parent = nullptr);
    ~BackupController() override;

    QString status() const;
    QString sourceRoot() const;
    QString backupRoot() const;
    QStringList files() const;
    QVariantList snapshots() const;
    bool autoBackupEnabled() const;
    int retentionCount() const;

    Q_INVOKABLE bool setSourceRoot(const QString& path);
    Q_INVOKABLE bool setBackupRoot(const QString& path);
    Q_INVOKABLE bool addFiles(const QVariantList& paths);
    Q_INVOKABLE bool removeFile(int index);
    Q_INVOKABLE bool createSnapshot();
    Q_INVOKABLE void refreshSnapshots();
    Q_INVOKABLE bool verifySnapshot(const QString& id);
    Q_INVOKABLE bool restoreSnapshot(const QString& id, bool userConfirmed);
    Q_INVOKABLE bool setAutoBackupEnabled(bool enabled);
    Q_INVOKABLE bool setRetentionCount(int count);
    Q_INVOKABLE bool includeApplicationData();

signals:
    void statusChanged();
    void settingsChanged();
    void filesChanged();
    void snapshotsChanged();

private:
    void setStatus(QString value);
    void saveSettings() const;
    void rebuildManager();
    void rebuildWatcher();
    [[nodiscard]] bool sourceMatchesLatestSnapshot() const;
    void pollChanges();

    QString configPath_;
    QString settingsPath_;
    QString sourceRoot_;
    QString backupRoot_;
    QStringList files_;
    QVariantList snapshots_;
    QString status_;
    bool autoBackupEnabled_{false};
    int retentionCount_{10};
    std::uint32_t watcherPollCount_{0};

    automind::backup::PlatformBackupKeyStore keyStore_;
    automind::backup::PlatformCryptoProvider crypto_;
    std::vector<std::uint8_t> masterKey_;
    std::unique_ptr<automind::backup::BackupManager> manager_;
    std::unique_ptr<automind::backup::BackupChangeWatcher> watcher_;
    QTimer watcherTimer_;
    QTimer debounceTimer_;
};
