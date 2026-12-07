#pragma once

#include <QObject>
#include <QString>

#include "avatar/avatar_controller.hpp"

class ProfileController;

class AvatarPresentationBridge final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activity READ activity NOTIFY stateChanged)
    Q_PROPERTY(QString activityText READ activityText NOTIFY stateChanged)
    Q_PROPERTY(QString emotion READ emotion NOTIFY stateChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY stateChanged)
    Q_PROPERTY(bool voiceEnabled READ voiceEnabled NOTIFY stateChanged)
    Q_PROPERTY(float lipSyncLevel READ lipSyncLevel NOTIFY stateChanged)
    Q_PROPERTY(float windStrength READ windStrength NOTIFY stateChanged)

public:
    explicit AvatarPresentationBridge(ProfileController* profile,
                                      QObject* parent = nullptr);

    QString activity() const;
    QString activityText() const;
    QString emotion() const;
    bool enabled() const;
    bool voiceEnabled() const;
    float lipSyncLevel() const;
    float windStrength() const;

    void setThinking(bool active);
    void setSpeaking(bool active);

    Q_INVOKABLE bool setEmotion(const QString& emotion);
    void setEmotionFromText(const QString& response);
    Q_INVOKABLE bool setWindStrength(float strength);
    Q_INVOKABLE bool setSpeechLevel(float level);

signals:
    void stateChanged();

private:
    void synchronize();
    void setActivity(automind::avatar::Activity activity);

    ProfileController* profile_{nullptr};
    automind::avatar::AvatarController controller_;
};
