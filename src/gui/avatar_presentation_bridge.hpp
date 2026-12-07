#pragma once

#include <QObject>
#include <QString>

#include "avatar/avatar_controller.hpp"

class ChatController;
class ProfileController;

// Qt/QML adapter for the platform-neutral avatar presentation state.
class AvatarPresentationBridge final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activity READ activity NOTIFY stateChanged)
    Q_PROPERTY(QString activityText READ activityText NOTIFY stateChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY stateChanged)
    Q_PROPERTY(bool voiceEnabled READ voiceEnabled NOTIFY stateChanged)
    Q_PROPERTY(float lipSyncLevel READ lipSyncLevel NOTIFY stateChanged)

public:
    AvatarPresentationBridge(ProfileController* profile,
                             ChatController* chat,
                             QObject* parent = nullptr);

    QString activity() const;
    QString activityText() const;
    bool enabled() const;
    bool voiceEnabled() const;
    float lipSyncLevel() const;

    // Audio output can feed a normalized 0..1 amplitude here when a speech
    // playback pipeline is connected. No synthetic lip-sync is generated.
    Q_INVOKABLE bool setSpeechLevel(float level);

signals:
    void stateChanged();

private:
    void synchronize();

    ProfileController* profile_{nullptr};
    ChatController* chat_{nullptr};
    automind::avatar::AvatarController controller_;
};
