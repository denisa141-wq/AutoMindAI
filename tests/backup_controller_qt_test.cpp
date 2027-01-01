#include "../src/gui/backup_controller.hpp"
#include "../src/gui/artifact_registry_controller.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantList>

#include <cassert>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static fs::path native_path(const QString& value) {
#ifdef _WIN32
    return fs::path(value.toStdWString());
#else
    return fs::path(value.toStdString());
#endif
}

static QString qt_path(const fs::path& value) {
#ifdef _WIN32
    return QString::fromStdWString(value.wstring());
#else
    return QString::fromStdString(value.string());
#endif
}


static void write_file(const fs::path& path, const char* value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << value;
    assert(output.good());
}

static QByteArray read_file(const fs::path& path) {
    QFile input(qt_path(path));
    assert(input.open(QIODevice::ReadOnly));
    return input.readAll();
}

static bool wait_for_snapshot_count(BackupController& controller, int count) {
    if (controller.snapshots().size() >= count) return true;
    QEventLoop loop;
    const auto connection = QObject::connect(
        &controller, &BackupController::snapshotsChanged, &loop, [&] {
            if (controller.snapshots().size() >= count) loop.quit();
        });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    loop.exec();
    QObject::disconnect(connection);
    return controller.snapshots().size() >= count;
}

static void startup_backup_captures_changes_made_while_app_was_closed() {
    QTemporaryDir temporary;
    assert(temporary.isValid());
    const fs::path root = native_path(temporary.path());
    const fs::path source = root / "source";
    const fs::path backups = root / "backups";
    const fs::path file = source / "data" / "state.bin";
    const fs::path configFile = root / "settings.ini";
    const QByteArray packagedDefaults("application.name = AutoMindAI backup test\n");
    write_file(configFile, packagedDefaults.constData());
    const QString settingsPath = qt_path(configFile);
    write_file(file, "state-v1");

    {
        BackupController first(settingsPath);
        assert(first.setSourceRoot(qt_path(source)));
        assert(first.setBackupRoot(qt_path(backups)));
        QVariantList selected;
        selected.push_back(qt_path(file));
        assert(first.addFiles(selected));
        assert(first.setAutoBackupEnabled(true));
        assert(wait_for_snapshot_count(first, 1));
        assert(read_file(configFile) == packagedDefaults);
    }

    // Simulate an application being closed while one of its managed files changes.
    write_file(file, "state-v2");

    {
        BackupController restarted(settingsPath);
        assert(restarted.autoBackupEnabled());
        assert(restarted.snapshots().size() == 1);
        assert(wait_for_snapshot_count(restarted, 2));
        const auto latest = restarted.snapshots().front().toMap();
        const auto id = latest.value(QStringLiteral("id")).toString();
        assert(latest.value(QStringLiteral("valid")).toBool());
        assert(restarted.verifySnapshot(id));
        assert(read_file(configFile) == packagedDefaults);
    }
}

static void artifact_registry_preferences_are_written_outside_packaged_defaults(const fs::path& root) {
    const fs::path configFile = root / "artifact-defaults.ini";
    const fs::path registry = root / "artifact-registry";
    fs::create_directories(registry);
    const fs::path baseRegistry = root / "base-artifact-registry";
    fs::create_directories(baseRegistry);
    // QSettings::IniFormat expects forward slashes in path values. A native
    // Windows path contains backslashes, which are escape characters in INI data.
    const QString baseRegistryPath = QDir::fromNativeSeparators(qt_path(baseRegistry));
    const QByteArray baseRegistryIniPath = baseRegistryPath.toUtf8();
    const QByteArray packagedDefaults =
        QByteArray("application.name = AutoMindAI artifact test\nartifacts.registry_dir = ") +
        baseRegistryIniPath + QByteArray("\n");
    write_file(configFile, packagedDefaults.constData());
    const auto previousOverride = qgetenv("AUTOMINDAI_ARTIFACT_REGISTRY_DIR");
    qunsetenv("AUTOMINDAI_ARTIFACT_REGISTRY_DIR");
    {
        ArtifactRegistryController controller(qt_path(configFile));
        assert(QDir(controller.registryDirectory()).canonicalPath() ==
               QDir(baseRegistryPath).canonicalPath());
        assert(controller.setRegistryDirectory(qt_path(registry)));
        assert(read_file(configFile) == packagedDefaults);
    }
    {
        ArtifactRegistryController restored(qt_path(configFile));
        assert(QDir(restored.registryDirectory()).canonicalPath() ==
               QDir(qt_path(registry)).canonicalPath());
        assert(read_file(configFile) == packagedDefaults);
    }
    if (!previousOverride.isNull()) qputenv("AUTOMINDAI_ARTIFACT_REGISTRY_DIR", previousOverride);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI-Test"));
    QCoreApplication::setApplicationName(QStringLiteral("BackupControllerTests"));
    QStandardPaths::setTestModeEnabled(true);
    const QString testConfigDirectory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    assert(!testConfigDirectory.isEmpty());
    assert(QDir(testConfigDirectory).removeRecursively() || !QFileInfo::exists(testConfigDirectory));
    assert(QDir().mkpath(testConfigDirectory));
    QTemporaryDir temporary;
    assert(temporary.isValid());

    const fs::path root = native_path(temporary.path());
    const fs::path source = root / "source";
    const fs::path backups = root / "backups";
    const fs::path first = source / "engine" / "calibration.bin";
    const fs::path second = source / "engine" / "metadata.txt";
    write_file(first, "calibration-v1");
    write_file(second, "metadata-v1");

    const fs::path configFile = root / "settings.ini";
    const QByteArray packagedDefaults("application.name = AutoMindAI backup test\nbackup.keep_last = 23\n");
    write_file(configFile, packagedDefaults.constData());
    BackupController controller(qt_path(configFile));
    assert(controller.retentionCount() == 23); // Existing packaged defaults remain readable.
    assert(controller.includeApplicationData());
    assert(controller.files().contains(QStringLiteral("data/chat_history.json")));
    assert(controller.files().contains(QStringLiteral("data/memory.bin")));
    assert(controller.files().contains(QStringLiteral("avatar_models/assistant_avatar.glb")));
    assert(!controller.autoBackupEnabled()); // Seeding the list must not silently enable writes.
    assert(controller.setSourceRoot(qt_path(source)));
    assert(controller.setBackupRoot(qt_path(backups)));

    QVariantList selected;
    selected.push_back(qt_path(first));
    selected.push_back(qt_path(second));
    assert(controller.addFiles(selected));
    assert(controller.createSnapshot());
    const auto baseline = controller.snapshots();
    assert(baseline.size() == 1);

    // One selected file disappears while another changes. The changed file
    // must still be backed up; the missing file must not invalidate the run.
    std::error_code ec;
    fs::remove(second, ec);
    assert(!ec);
    write_file(first, "calibration-v2");
    assert(controller.createSnapshot());
    // Capture the operation status before verification calls replace it.
    assert(controller.status().contains(QStringLiteral("Пропущено отсутствующих файлов: 1")));

    const auto after_change = controller.snapshots();
    assert(after_change.size() == 2);
    assert(controller.verifySnapshot(baseline.front().toMap().value(QStringLiteral("id")).toString()));
    assert(controller.verifySnapshot(after_change.front().toMap().value(QStringLiteral("id")).toString()));

    // If every selected file is missing, do not publish an empty snapshot or
    // prune the last known-good backups.
    fs::remove(first, ec);
    assert(!ec);
    assert(!controller.createSnapshot());
    assert(controller.snapshots().size() == 2);
    assert(controller.status().contains(QStringLiteral("Все выбранные файлы отсутствуют")));
    assert(read_file(configFile) == packagedDefaults);
    artifact_registry_preferences_are_written_outside_packaged_defaults(root / "artifact-settings");
    startup_backup_captures_changes_made_while_app_was_closed();
    return 0;
}
