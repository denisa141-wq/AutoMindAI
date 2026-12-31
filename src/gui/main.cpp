#include "profile_controller.hpp"
#include "chat_controller.hpp"
#include "avatar_presentation_bridge.hpp"
#include "tray_controller.hpp"
#include "backup_controller.hpp"
#include "artifact_registry_controller.hpp"
#include "folder_dialog_adapter.hpp"
#include "learning_controller.hpp"
#include "runtime/hardware_sensor_worker.hpp"
#include "runtime/hardware_telemetry_aggregator.hpp"
#include "runtime/hardware_upgrade_advisor.hpp"
#include "runtime/hardware_profile.hpp"
#include "runtime/avatar_quality_policy.hpp"
#ifdef AUTOMINDAI_HAS_WINDOWS_HARDWARE_INVENTORY
#include "runtime/hardware_inventory_windows.hpp"
#include "runtime/windows_device_inventory.hpp"
#endif
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
#include "companion/companion_process_manager.hpp"
#endif
#ifdef AUTOMINDAI_HAS_QT_MULTIMEDIA
#include "voice_playback_controller.hpp"
#include "speech_recognition_controller.hpp"
#endif

#include <QApplication>
#include <QWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QByteArray>
#include <QDebug>
#include <QSettings>
#include <QJsonArray>

#include <algorithm>
#include <filesystem>

static std::filesystem::path executablePath(const QString& argv0) {
    Q_UNUSED(argv0)
    return std::filesystem::path(QCoreApplication::applicationFilePath().toStdString());
}

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", QByteArrayLiteral("Fusion"));
    }
    QApplication app(argc, argv);

    QCoreApplication::setApplicationName(QStringLiteral("AutoMindAI"));
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI"));

    const auto executable = executablePath(QString::fromLocal8Bit(argv[0]));
    std::filesystem::path configPath = executable.parent_path() / "config" / "default.ini";
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--config") && i + 1 < argc) {
            configPath = std::filesystem::path(QString::fromLocal8Bit(argv[++i]).toStdString());
            break;
        }
    }

    ProfileController profile(configPath);
    ChatController chat(QString::fromStdString(configPath.string()));
    AvatarPresentationBridge avatar(&profile);
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    automind::runtime::HardwareSnapshot hardwareSnapshot;
#endif

#ifdef AUTOMINDAI_HAS_WINDOWS_HARDWARE_INVENTORY
    const auto windowsHardware = automind::runtime::collect_windows_hardware_inventory();
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    hardwareSnapshot = windowsHardware.runtime_snapshot;
#endif
    const auto startupRuntimeProfile =
        automind::runtime::select_runtime_profile(windowsHardware.runtime_snapshot);
    qInfo() << "AutoMindAI Windows hardware inventory:"
            << "CPU" << QString::fromStdString(windowsHardware.cpu_name)
            << "logical cores" << windowsHardware.runtime_snapshot.logical_cpu_cores
            << "RAM MB" << windowsHardware.runtime_snapshot.total_ram_mb
            << "available RAM MB" << windowsHardware.runtime_snapshot.available_ram_mb
            << "GPU adapters" << static_cast<qsizetype>(windowsHardware.gpu_adapters.size())
            << "runtime tier" << static_cast<int>(startupRuntimeProfile.tier);
    for (const auto& gpu : windowsHardware.gpu_adapters) {
        qInfo() << "AutoMindAI GPU:"
                << QString::fromStdString(gpu.name)
                << "vendor" << Qt::hex << gpu.vendor_id
                << "device" << Qt::hex << gpu.device_id
                << "dedicated memory MB" << Qt::dec << gpu.dedicated_memory_mb;
    }

    const auto windowsDevices = automind::runtime::collect_windows_device_inventory();
    const auto driverVersionCount = std::count_if(
        windowsDevices.present_devices.begin(), windowsDevices.present_devices.end(),
        [](const auto& device) { return device.driver_version_available; });
    qInfo() << "AutoMindAI Windows device inventory:"
            << "storage devices" << static_cast<qsizetype>(windowsDevices.storage_devices.size())
            << "present PnP devices" << static_cast<qsizetype>(windowsDevices.present_devices.size())
            << "driver versions available" << static_cast<qsizetype>(driverVersionCount);
    for (const auto& disk : windowsDevices.storage_devices) {
        qInfo() << "AutoMindAI storage:"
                << QString::fromStdString(disk.model)
                << "bus" << QString::fromStdString(disk.bus_type)
                << "capacity GiB" << (static_cast<double>(disk.capacity_bytes) / (1024.0 * 1024.0 * 1024.0));
    }
#endif

    // Optional read-only hardware telemetry. Missing worker binaries never
    // prevent the desktop application from starting.
    automind::runtime::HardwareSensorWorker hardwareSensorWorker;
    automind::runtime::HardwareTelemetryAggregator hardwareTelemetry;
    bool hardwarePressureAnnounced = false;
    QSettings hardwareSettings(QString::fromStdString(configPath.string()), QSettings::IniFormat);
    const QString defaultHardwareWorker = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("hardware_sensor_worker/AutoMindAI.HardwareSensorWorker.exe"));
    const QString configuredHardwareWorker = hardwareSettings.value(
        QStringLiteral("hardware.sensor_worker_executable"), defaultHardwareWorker).toString().trimmed();
    const QFileInfo configuredWorkerInfo(configuredHardwareWorker);
    const QString resolvedHardwareWorker = configuredWorkerInfo.isAbsolute()
        ? configuredWorkerInfo.absoluteFilePath()
        : QDir(QCoreApplication::applicationDirPath())
            .absoluteFilePath(configuredHardwareWorker);
    const QFileInfo hardwareWorkerInfo(resolvedHardwareWorker);
    if (hardwareWorkerInfo.exists() && hardwareWorkerInfo.isFile()) {
        hardwareSensorWorker.configure(hardwareWorkerInfo.absoluteFilePath(),
            {QStringLiteral("--interval-ms"), QStringLiteral("1000")});
        QObject::connect(&hardwareSensorWorker, &automind::runtime::HardwareSensorWorker::diagnostic,
            &app, [](const QString& message) {
                qWarning() << "AutoMindAI hardware sensor worker:" << message;
            });
        QObject::connect(&hardwareSensorWorker,
            &automind::runtime::HardwareSensorWorker::snapshotReceived,
            &app, [&hardwareTelemetry, &hardwarePressureAnnounced](const QJsonObject& snapshot) {
                const auto telemetry = hardwareTelemetry.ingest(snapshot);
                const auto assessment = automind::runtime::assess_hardware_upgrades(telemetry, {});
                if (telemetry.sustained_pressure && assessment.telemetry_sufficient) {
                    if (!hardwarePressureAnnounced) {
                        qWarning() << "AutoMindAI hardware advisor:"
                                   << QString::fromStdString(assessment.explanation);
                    }
                    hardwarePressureAnnounced = true;
                } else {
                    hardwarePressureAnnounced = false;
                }
            });
        hardwareSensorWorker.start();
    } else {
        qInfo() << "AutoMindAI hardware sensor worker is not installed; continuing without sensor telemetry.";
    }
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    const auto startupAvatarQuality = automind::runtime::select_avatar_quality(hardwareSnapshot);
    automind::companion::CompanionProcessManager companion;
    QObject::connect(&companion, &automind::companion::CompanionProcessManager::failed,
        &app, [](const QString& reason) {
            qWarning() << "AutoMindAI Unreal companion:" << reason;
        });
    QObject::connect(&companion, &automind::companion::CompanionProcessManager::ready,
        &app, [&companion, &startupAvatarQuality, &avatar]() {
            qInfo() << "AutoMindAI Unreal companion authenticated.";
            QString qualityError;
            if (!companion.sendAvatarQualityRecommendation(startupAvatarQuality, &qualityError))
                qWarning() << "AutoMindAI avatar quality recommendation was not sent:" << qualityError;
            QString avatarError;
            if (!companion.sendAvatarState(avatar.companionState(), &avatarError) && !avatarError.isEmpty())
                qWarning() << "AutoMindAI initial avatar state:" << avatarError;
        });
    QObject::connect(&avatar, &AvatarPresentationBridge::stateChanged,
        &app, [&companion, &avatar]() {
            if (!companion.isConnected()) return;
            QString error;
            if (!companion.sendAvatarState(avatar.companionState(), &error) && !error.isEmpty())
                qWarning() << "AutoMindAI avatar state update:" << error;
        });
    QSettings companionSettings(QString::fromStdString(configPath.string()), QSettings::IniFormat);
    const QString companionExecutable = companionSettings.value(
        QStringLiteral("companion.executable")).toString().trimmed();
    if (!companionExecutable.isEmpty()) {
        const QFileInfo companionInfo(companionExecutable);
        const QString resolvedCompanion = companionInfo.isAbsolute()
            ? companionInfo.absoluteFilePath()
            : QDir(QFileInfo(QString::fromStdString(configPath.string())).absolutePath())
                .absoluteFilePath(QStringLiteral("../") + companionExecutable);
        QString companionError;
        if (!companion.start(resolvedCompanion, {}, &companionError))
            qWarning() << "AutoMindAI Unreal companion could not start:" << companionError;
    }
#endif
#ifdef AUTOMINDAI_HAS_QT_MULTIMEDIA
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    VoicePlaybackController voice(QString::fromStdString(configPath.string()), &profile, &avatar, &companion);
#else
    VoicePlaybackController voice(QString::fromStdString(configPath.string()), &profile, &avatar);
#endif
    QObject::connect(&chat, &ChatController::assistantResponseReceived,
        &voice, &VoicePlaybackController::speak);
    QObject::connect(&chat, &ChatController::assistantResponseCancelled,
        &voice, &VoicePlaybackController::stop);
    SpeechRecognitionController speech(QString::fromStdString(configPath.string()));
    QObject::connect(&speech, &SpeechRecognitionController::transcriptReady,
        &chat, &ChatController::sendMessage);
    const auto refreshAvatarActivity = [&avatar, &chat, &speech]() {
        avatar.setListening(speech.listening());
        avatar.setThinking(chat.busy() || (speech.busy() && !speech.listening()));
    };
    QObject::connect(&speech, &SpeechRecognitionController::listeningChanged,
        &avatar, refreshAvatarActivity);
    QObject::connect(&speech, &SpeechRecognitionController::busyChanged,
        &avatar, refreshAvatarActivity);
    QObject::connect(&chat, &ChatController::busyChanged,
        &avatar, refreshAvatarActivity);
    refreshAvatarActivity();
#else
    QObject::connect(&chat, &ChatController::busyChanged, &avatar,
        [&avatar, &chat]() { avatar.setThinking(chat.busy()); });
    avatar.setThinking(chat.busy());
#endif
    QObject::connect(&chat, &ChatController::assistantResponseReceived, &avatar,
        [&avatar](const QString& response) { avatar.setEmotionFromText(response); });
    QQmlApplicationEngine engine;
    TrayController trayController(&app);
    BackupController backupController(QString::fromStdString(configPath.string()));
    ArtifactRegistryController artifactRegistryController(QString::fromStdString(configPath.string()));
    LearningController learningController(QString::fromStdString(configPath.string()));

    FolderDialogAdapter backupSourceFolderDialog;
    backupSourceFolderDialog.setTitle(QStringLiteral("Выберите исходную папку данных"));
    FolderDialogAdapter backupDestinationFolderDialog;
    backupDestinationFolderDialog.setTitle(QStringLiteral("Выберите папку для резервных копий"));
    FolderDialogAdapter artifactRegistryFolderDialog;
    artifactRegistryFolderDialog.setTitle(QStringLiteral("Выберите общую папку реестра установочных пакетов"));

    QObject::connect(&backupSourceFolderDialog, &FolderDialogAdapter::accepted,
        &backupController, [&backupSourceFolderDialog, &backupController]() {
            backupController.setSourceRoot(backupSourceFolderDialog.selectedFolder().toLocalFile());
        });
    QObject::connect(&backupDestinationFolderDialog, &FolderDialogAdapter::accepted,
        &backupController, [&backupDestinationFolderDialog, &backupController]() {
            backupController.setBackupRoot(backupDestinationFolderDialog.selectedFolder().toLocalFile());
        });
    QObject::connect(&artifactRegistryFolderDialog, &FolderDialogAdapter::accepted,
        &artifactRegistryController, [&artifactRegistryFolderDialog, &artifactRegistryController]() {
            artifactRegistryController.setRegistryDirectory(
                artifactRegistryFolderDialog.selectedFolder().toLocalFile());
        });
    engine.rootContext()->setContextProperty(QStringLiteral("trayController"), &trayController);
    engine.rootContext()->setContextProperty(QStringLiteral("backupController"), &backupController);
    engine.rootContext()->setContextProperty(QStringLiteral("artifactRegistryController"), &artifactRegistryController);
    engine.rootContext()->setContextProperty(QStringLiteral("learningController"), &learningController);
    engine.rootContext()->setContextProperty(QStringLiteral("backupSourceFolderDialog"), &backupSourceFolderDialog);
    engine.rootContext()->setContextProperty(QStringLiteral("backupDestinationFolderDialog"), &backupDestinationFolderDialog);
    engine.rootContext()->setContextProperty(QStringLiteral("artifactRegistryFolderDialog"), &artifactRegistryFolderDialog);
    engine.rootContext()->setContextProperty(QStringLiteral("profileController"), &profile);
    engine.rootContext()->setContextProperty(QStringLiteral("chatController"), &chat);
    engine.rootContext()->setContextProperty(QStringLiteral("avatarController"), &avatar);
#ifdef AUTOMINDAI_HAS_QT_MULTIMEDIA
    engine.rootContext()->setContextProperty(QStringLiteral("voiceController"), &voice);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("voiceController"), nullptr);
    engine.rootContext()->setContextProperty(QStringLiteral("speechRecognitionController"), nullptr);
#endif
#ifdef AUTOMINDAI_HAS_QT_MULTIMEDIA
    engine.rootContext()->setContextProperty(QStringLiteral("speechRecognitionController"), &speech);
#endif
#ifdef AUTOMINDAI_HAS_RIGGED_AVATAR
    const QString riggedAvatarPath = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("avatar/Automindai_assistant_female.qml"));
    const QUrl riggedAvatarUrl = QFileInfo::exists(riggedAvatarPath)
        ? QUrl::fromLocalFile(riggedAvatarPath) : QUrl();
    engine.rootContext()->setContextProperty(QStringLiteral("avatarRiggedQmlUrl"), riggedAvatarUrl);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("avatarRiggedQmlUrl"), QUrl());
#endif
#ifdef AUTOMINDAI_HAS_AVATAR_20_FRAME
    engine.rootContext()->setContextProperty(QStringLiteral("avatarTwentyFrameAvailable"), true);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("avatarTwentyFrameAvailable"), false);
#endif
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/AutoMindAI/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    auto* mainWindow = qobject_cast<QWindow*>(engine.rootObjects().constFirst());
    trayController.attachWindow(mainWindow);
    return app.exec();
}
