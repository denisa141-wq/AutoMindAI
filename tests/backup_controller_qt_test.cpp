#include "../src/gui/backup_controller.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantList>

#include <cassert>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static void write_file(const fs::path& path, const char* value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << value;
    assert(output.good());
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
    const fs::path root = temporary.path().toStdString();
    const fs::path source = root / "source";
    const fs::path backups = root / "backups";
    const fs::path file = source / "data" / "state.bin";
    const QString settingsPath = QString::fromStdString((root / "settings.ini").string());
    write_file(file, "state-v1");

    {
        BackupController first(settingsPath);
        assert(first.setSourceRoot(QString::fromStdString(source.string())));
        assert(first.setBackupRoot(QString::fromStdString(backups.string())));
        QVariantList selected;
        selected.push_back(QString::fromStdString(file.string()));
        assert(first.addFiles(selected));
        assert(first.setAutoBackupEnabled(true));
        assert(wait_for_snapshot_count(first, 1));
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
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI-Test"));
    QCoreApplication::setApplicationName(QStringLiteral("BackupControllerTests"));
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir temporary;
    assert(temporary.isValid());

    const fs::path root = temporary.path().toStdString();
    const fs::path source = root / "source";
    const fs::path backups = root / "backups";
    const fs::path first = source / "engine" / "calibration.bin";
    const fs::path second = source / "engine" / "metadata.txt";
    write_file(first, "calibration-v1");
    write_file(second, "metadata-v1");

    BackupController controller(
        QString::fromStdString((root / "settings.ini").string()));
    assert(controller.includeApplicationData());
    assert(controller.files().contains(QStringLiteral("data/chat_history.json")));
    assert(controller.files().contains(QStringLiteral("data/memory.bin")));
    assert(controller.files().contains(QStringLiteral("avatar_models/assistant_avatar.glb")));
    assert(!controller.autoBackupEnabled()); // Seeding the list must not silently enable writes.
    assert(controller.setSourceRoot(QString::fromStdString(source.string())));
    assert(controller.setBackupRoot(QString::fromStdString(backups.string())));

    QVariantList selected;
    selected.push_back(QString::fromStdString(first.string()));
    selected.push_back(QString::fromStdString(second.string()));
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
    startup_backup_captures_changes_made_while_app_was_closed();
    return 0;
}
