#include "profile_controller.hpp"
#include "chat_controller.hpp"
#include "avatar_presentation_bridge.hpp"
#include "tray_controller.hpp"
#include "backup_controller.hpp"
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
#include "companion/companion_process_manager.hpp"
#include <QSettings>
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
    automind::companion::CompanionProcessManager companion;
    QObject::connect(&companion, &automind::companion::CompanionProcessManager::failed,
        &app, [](const QString& reason) {
            qWarning() << "AutoMindAI Unreal companion:" << reason;
        });
    QObject::connect(&companion, &automind::companion::CompanionProcessManager::ready,
        &app, [&companion, &avatar]() {
            qInfo() << "AutoMindAI Unreal companion authenticated.";
            QString error;
            if (!companion.sendAvatarState(avatar.companionState(), &error) && !error.isEmpty())
                qWarning() << "AutoMindAI initial avatar state:" << error;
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
    SpeechRecognitionController speech(QString::fromStdString(configPath.string()));
    QObject::connect(&speech, &SpeechRecognitionController::transcriptReady,
        &chat, &ChatController::sendMessage);
#endif
    QObject::connect(&chat, &ChatController::busyChanged, &avatar,
        [&avatar, &chat]() { avatar.setThinking(chat.busy()); });
    QObject::connect(&chat, &ChatController::assistantResponseReceived, &avatar,
        [&avatar](const QString& response) { avatar.setEmotionFromText(response); });
    avatar.setThinking(chat.busy());
    QQmlApplicationEngine engine;
    TrayController trayController(&app);
    BackupController backupController(QString::fromStdString(configPath.string()));
    engine.rootContext()->setContextProperty(QStringLiteral("trayController"), &trayController);
    engine.rootContext()->setContextProperty(QStringLiteral("backupController"), &backupController);
    engine.rootContext()->setContextProperty(QStringLiteral("profileController"), &profile);
    engine.rootContext()->setContextProperty(QStringLiteral("chatController"), &chat);
    engine.rootContext()->setContextProperty(QStringLiteral("avatarController"), &avatar);
#ifdef AUTOMINDAI_HAS_QT_MULTIMEDIA
    engine.rootContext()->setContextProperty(QStringLiteral("voiceController"), &voice);
    engine.rootContext()->setContextProperty(QStringLiteral("speechRecognitionController"), &speech);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("voiceController"), nullptr);
    engine.rootContext()->setContextProperty(QStringLiteral("speechRecognitionController"), nullptr);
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
