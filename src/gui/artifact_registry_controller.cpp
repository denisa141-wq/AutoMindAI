#include "artifact_registry_controller.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <utility>

ArtifactRegistryController::ArtifactRegistryController(const QString& configPath, QObject* parent)
    : QObject(parent), configPath_(configPath) {
    QSettings defaults(configPath_, QSettings::IniFormat);
    QString appConfig = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (appConfig.isEmpty()) appConfig = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (appConfig.isEmpty()) appConfig = QDir::home().filePath(QStringLiteral(".config/AutoMindAI"));
    QDir().mkpath(appConfig);
    settingsPath_ = QDir(appConfig).filePath(QStringLiteral("artifact-registry.ini"));
    QSettings settings(settingsPath_, QSettings::IniFormat);
    const QString configured = settings.value(
        QStringLiteral("artifacts.registry_dir"),
        defaults.value(QStringLiteral("artifacts.registry_dir"))).toString().trimmed();
    const QString fromEnvironment = qEnvironmentVariable("AUTOMINDAI_ARTIFACT_REGISTRY_DIR").trimmed();
    registryDirectory_ = !fromEnvironment.isEmpty() ? QDir(fromEnvironment).absolutePath()
        : (!configured.isEmpty() ? QDir(configured).absolutePath() : defaultRegistryDirectory());

    refreshTimer_.setInterval(2000);
    connect(&refreshTimer_, &QTimer::timeout, this, &ArtifactRegistryController::refresh);
    refreshTimer_.start();
    refresh();
}

QVariantList ArtifactRegistryController::artifacts() const { return artifacts_; }
QVariantList ArtifactRegistryController::currentArtifacts() const {
    QVariantList current;
    for (const QVariant& value : artifacts_) {
        if (value.toMap().value(QStringLiteral("isCurrent")).toBool()) current.append(value);
    }
    return current;
}
QString ArtifactRegistryController::status() const { return status_; }
QString ArtifactRegistryController::registryDirectory() const { return registryDirectory_; }
int ArtifactRegistryController::artifactCount() const { return artifacts_.size(); }

QString ArtifactRegistryController::defaultRegistryDirectory() const {
    const QString overridePath = qEnvironmentVariable("AUTOMINDAI_ARTIFACT_REGISTRY_DIR").trimmed();
    if (!overridePath.isEmpty()) return QDir(overridePath).absolutePath();
#if defined(Q_OS_WIN)
    const QString base = qEnvironmentVariable("APPDATA").trimmed();
    return QDir(base.isEmpty() ? QDir::homePath() + QStringLiteral("/AppData/Roaming") : base)
        .filePath(QStringLiteral("AutoMindAI/build-artifacts"));
#elif defined(Q_OS_MACOS)
    return QDir::home().filePath(QStringLiteral("Library/Application Support/AutoMindAI/build-artifacts"));
#else
    const QString base = qEnvironmentVariable("XDG_DATA_HOME").trimmed();
    return QDir(base.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share") : base)
        .filePath(QStringLiteral("automindai/build-artifacts"));
#endif
}

void ArtifactRegistryController::setStatus(QString status) {
    if (status_ == status) return;
    status_ = std::move(status);
    emit statusChanged();
}

void ArtifactRegistryController::saveRegistryDirectory() const {
    QSettings settings(settingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("artifacts.registry_dir"), registryDirectory_);
    settings.sync();
}

bool ArtifactRegistryController::setRegistryDirectory(const QString& directory) {
    const QString normalized = QDir(directory.trimmed()).absolutePath();
    if (directory.trimmed().isEmpty() || !QDir(normalized).exists()) {
        setStatus(QStringLiteral("Папка реестра не найдена: %1").arg(directory));
        return false;
    }
    if (registryDirectory_ == normalized) {
        refresh();
        return true;
    }
    registryDirectory_ = normalized;
    saveRegistryDirectory();
    emit registryDirectoryChanged();
    refresh();
    return true;
}

bool ArtifactRegistryController::openArtifactLocation(const QString& artifactId) const {
    for (const QVariant& value : artifacts_) {
        const QVariantMap artifact = value.toMap();
        if (artifact.value(QStringLiteral("id")).toString() != artifactId ||
            !artifact.value(QStringLiteral("available")).toBool()) continue;
        const QFileInfo info(artifact.value(QStringLiteral("fullPath")).toString());
        if (!info.exists() || !info.isFile()) return false;
        return QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
    }
    return false;
}

void ArtifactRegistryController::refresh() { loadRegistry(); }

void ArtifactRegistryController::loadRegistry() {
    const QString registryFile = QDir(registryDirectory_).filePath(QStringLiteral("registry.json"));
    QFile file(registryFile);
    if (!file.exists()) {
        if (!artifacts_.isEmpty()) { artifacts_.clear(); emit artifactsChanged(); }
        setStatus(QStringLiteral("Реестр пока пуст. После сборки APK/AAB он появится автоматически. Путь: %1")
                      .arg(registryDirectory_));
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (!artifacts_.isEmpty()) { artifacts_.clear(); emit artifactsChanged(); }
        setStatus(QStringLiteral("Не удалось прочитать реестр: %1").arg(file.errorString()));
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (!artifacts_.isEmpty()) { artifacts_.clear(); emit artifactsChanged(); }
        setStatus(QStringLiteral("Файл реестра повреждён: %1").arg(parseError.errorString()));
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schema_version")).toInt(-1) != 1 ||
        !root.value(QStringLiteral("artifacts")).isArray() ||
        !root.value(QStringLiteral("current")).isObject()) {
        if (!artifacts_.isEmpty()) { artifacts_.clear(); emit artifactsChanged(); }
        setStatus(QStringLiteral("Версия схемы реестра не поддерживается."));
        return;
    }

    const QJsonObject current = root.value(QStringLiteral("current")).toObject();
    QVariantList loaded;
    const QJsonArray rows = root.value(QStringLiteral("artifacts")).toArray();
    for (const QJsonValue& value : rows) {
        if (!value.isObject()) continue;
        const QJsonObject item = value.toObject();
        const QString relativePath = item.value(QStringLiteral("path")).toString();
        const QString id = item.value(QStringLiteral("id")).toString();
        if (relativePath.isEmpty() || id.isEmpty()) continue;
        const QString cleanRelative = QDir::cleanPath(relativePath);
        if (QDir::isAbsolutePath(cleanRelative) || cleanRelative == QStringLiteral("..") ||
            cleanRelative.startsWith(QStringLiteral("../")) || cleanRelative.contains(QStringLiteral("\\")))
            continue;

        const QString fullPath = QDir(registryDirectory_).absoluteFilePath(cleanRelative);
        const QFileInfo info(fullPath);
        const QString canonicalRoot = QFileInfo(registryDirectory_).canonicalFilePath();
        const QString canonicalArtifact = info.canonicalFilePath();
        const QString normalizedRoot = QDir::fromNativeSeparators(QDir::cleanPath(canonicalRoot));
        const QString normalizedArtifact = QDir::fromNativeSeparators(QDir::cleanPath(canonicalArtifact));
        const QString rootPrefix = normalizedRoot.endsWith(QLatin1Char('/'))
            ? normalizedRoot : normalizedRoot + QLatin1Char('/');
#if defined(Q_OS_WIN)
        constexpr Qt::CaseSensitivity pathCaseSensitivity = Qt::CaseInsensitive;
#else
        constexpr Qt::CaseSensitivity pathCaseSensitivity = Qt::CaseSensitive;
#endif
        const bool staysInsideRegistry = !normalizedRoot.isEmpty() &&
            normalizedArtifact.startsWith(rootPrefix, pathCaseSensitivity);
        const bool available = staysInsideRegistry && info.exists() && info.isFile() &&
            static_cast<qint64>(item.value(QStringLiteral("size_bytes")).toDouble(-1)) == info.size();
        const QString platform = item.value(QStringLiteral("platform")).toString();
        const QString channel = item.value(QStringLiteral("channel")).toString(QStringLiteral("default"));
        const QString currentSlot = channel == QStringLiteral("default")
            ? platform : platform + QLatin1Char(':') + channel;
        // Fall back to the legacy Stage40/41 platform-only key when reading
        // existing registries that predate per-package channels.
        const QString currentId = current.contains(currentSlot)
            ? current.value(currentSlot).toString()
            : (channel == QStringLiteral("default") ? current.value(platform).toString() : QString());
        const bool isCurrent = currentId == id && available &&
            item.value(QStringLiteral("validation")).toString() == QStringLiteral("passed");

        QVariantMap row;
        row.insert(QStringLiteral("id"), id);
        row.insert(QStringLiteral("platform"), platform);
        row.insert(QStringLiteral("channel"), channel);
        row.insert(QStringLiteral("publication"), item.value(QStringLiteral("publication")).toString());
        row.insert(QStringLiteral("buildId"), item.value(QStringLiteral("build_id")).toString());
        row.insert(QStringLiteral("version"), item.value(QStringLiteral("version")).toString());
        row.insert(QStringLiteral("filename"), item.value(QStringLiteral("filename")).toString());
        row.insert(QStringLiteral("fullPath"), fullPath);
        row.insert(QStringLiteral("sizeBytes"), info.exists() ? info.size() : 0);
        row.insert(QStringLiteral("sha256"), item.value(QStringLiteral("sha256")).toString());
        row.insert(QStringLiteral("sourceRevision"), item.value(QStringLiteral("source_revision")).toString());
        row.insert(QStringLiteral("validation"), item.value(QStringLiteral("validation")).toString());
        row.insert(QStringLiteral("registeredAt"), item.value(QStringLiteral("registered_at")).toString());
        row.insert(QStringLiteral("available"), available);
        row.insert(QStringLiteral("isCurrent"), isCurrent);
        loaded.append(row);
    }

    std::stable_sort(loaded.begin(), loaded.end(), [](const QVariant& left, const QVariant& right) {
        return left.toMap().value(QStringLiteral("registeredAt")).toString() >
            right.toMap().value(QStringLiteral("registeredAt")).toString();
    });
    if (loaded != artifacts_) {
        artifacts_ = std::move(loaded);
        emit artifactsChanged();
    }
    const int currentCount = static_cast<int>(std::count_if(artifacts_.cbegin(), artifacts_.cend(),
        [](const QVariant& value) { return value.toMap().value(QStringLiteral("isCurrent")).toBool(); }));
    setStatus(QStringLiteral("Записей: %1 · Текущих проверенных выпусков: %2 · Автообновление 2 с")
                  .arg(artifacts_.size()).arg(currentCount));
}
