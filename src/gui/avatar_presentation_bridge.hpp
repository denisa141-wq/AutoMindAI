#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonObject>
#include <cstdint>

#include "avatar/eye_gaze_controller.hpp"

#include "avatar/avatar_controller.hpp"
#include "runtime/resource_governor.hpp"
#include "runtime/platform_hardware.hpp"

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
    Q_PROPERTY(float joy READ joy NOTIFY stateChanged)
    Q_PROPERTY(float sadness READ sadness NOTIFY stateChanged)
    Q_PROPERTY(float surprise READ surprise NOTIFY stateChanged)
    Q_PROPERTY(float empathy READ empathy NOTIFY stateChanged)
    Q_PROPERTY(float interest READ interest NOTIFY stateChanged)
    Q_PROPERTY(float fatigue READ fatigue NOTIFY stateChanged)
    Q_PROPERTY(float motivation READ motivation NOTIFY stateChanged)
    Q_PROPERTY(float curiosity READ curiosity NOTIFY stateChanged)
    Q_PROPERTY(float eyeBlinkLeft READ eyeBlinkLeft NOTIFY stateChanged)
    Q_PROPERTY(float eyeBlinkRight READ eyeBlinkRight NOTIFY stateChanged)
    Q_PROPERTY(float pupilDilate READ pupilDilate NOTIFY stateChanged)
    Q_PROPERTY(float gazeYaw READ gazeYaw NOTIFY stateChanged)
    Q_PROPERTY(float gazePitch READ gazePitch NOTIFY stateChanged)
    Q_PROPERTY(float browDownLeft READ browDownLeft NOTIFY stateChanged)
    Q_PROPERTY(float browDownRight READ browDownRight NOTIFY stateChanged)
    Q_PROPERTY(float browInnerUpLeft READ browInnerUpLeft NOTIFY stateChanged)
    Q_PROPERTY(float browInnerUpRight READ browInnerUpRight NOTIFY stateChanged)
    Q_PROPERTY(float mouthSmileLeft READ mouthSmileLeft NOTIFY stateChanged)
    Q_PROPERTY(float mouthSmileRight READ mouthSmileRight NOTIFY stateChanged)
    Q_PROPERTY(float mouthFrownLeft READ mouthFrownLeft NOTIFY stateChanged)
    Q_PROPERTY(float mouthFrownRight READ mouthFrownRight NOTIFY stateChanged)
    Q_PROPERTY(float jawOpen READ jawOpen NOTIFY stateChanged)
    Q_PROPERTY(float mouthPucker READ mouthPucker NOTIFY stateChanged)
    Q_PROPERTY(float cheekPuffLeft READ cheekPuffLeft NOTIFY stateChanged)
    Q_PROPERTY(float cheekPuffRight READ cheekPuffRight NOTIFY stateChanged)
    Q_PROPERTY(float tongueOut READ tongueOut NOTIFY stateChanged)
    Q_PROPERTY(float tongueUp READ tongueUp NOTIFY stateChanged)
    Q_PROPERTY(float tongueDown READ tongueDown NOTIFY stateChanged)
    Q_PROPERTY(float tongueCurl READ tongueCurl NOTIFY stateChanged)
    Q_PROPERTY(QString performanceTier READ performanceTier NOTIFY stateChanged)
    Q_PROPERTY(QString resourcePressure READ resourcePressure NOTIFY stateChanged)
    Q_PROPERTY(QString avatarMode READ avatarMode NOTIFY stateChanged)
    Q_PROPERTY(bool reduceAnimationRate READ reduceAnimationRate NOTIFY stateChanged)
    Q_PROPERTY(quint32 maxParallelTasks READ maxParallelTasks NOTIFY stateChanged)
    Q_PROPERTY(bool allowBackgroundHeavyTasks READ allowBackgroundHeavyTasks NOTIFY stateChanged)
    Q_PROPERTY(quint64 localModelMemoryBudgetMb READ localModelMemoryBudgetMb NOTIFY stateChanged)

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
    float joy() const;
    float sadness() const;
    float surprise() const;
    float empathy() const;
    float interest() const;
    float fatigue() const;
    float motivation() const;
    float curiosity() const;
    float eyeBlinkLeft() const;
    float eyeBlinkRight() const;
    float pupilDilate() const;
    float gazeYaw() const;
    float gazePitch() const;
    float browDownLeft() const;
    float browDownRight() const;
    float browInnerUpLeft() const;
    float browInnerUpRight() const;
    float mouthSmileLeft() const;
    float mouthSmileRight() const;
    float mouthFrownLeft() const;
    float mouthFrownRight() const;
    float jawOpen() const;
    float mouthPucker() const;
    float cheekPuffLeft() const;
    float cheekPuffRight() const;
    float tongueOut() const;
    float tongueUp() const;
    float tongueDown() const;
    float tongueCurl() const;
    QString performanceTier() const;
    QString resourcePressure() const;
    QString avatarMode() const;
    bool reduceAnimationRate() const;
    quint32 maxParallelTasks() const;
    bool allowBackgroundHeavyTasks() const;
    quint64 localModelMemoryBudgetMb() const;

    void setThinking(bool active);
    void setListening(bool active);
    void setSynthesizing(bool active);
    void setSpeaking(bool active);

    Q_INVOKABLE bool setEmotion(const QString& emotion);
    void setEmotionFromText(const QString& response);
    Q_INVOKABLE bool setWindStrength(float strength);
    Q_INVOKABLE bool setSpeechLevel(float level);
    Q_INVOKABLE bool setTonguePose(float out, float up, float down, float curl);
    Q_INVOKABLE bool setCheekPuff(float left, float right);
    Q_INVOKABLE QJsonObject companionState() const;

signals:
    void stateChanged();

private:
    void synchronize();
    void refreshHardwareProfile();
    void refreshEyeState();
    void refreshActivity();
    void setActivity(automind::avatar::Activity activity);

    ProfileController* profile_{nullptr};
    automind::avatar::AvatarController controller_;
    automind::runtime::PlatformHardwareMonitor hardwareMonitor_;
    automind::avatar::EyeGazeController eyeGazeController_;
    automind::avatar::EyeTarget eyeTarget_{};
    automind::runtime::ResourceGovernor resourceGovernor_;
    QTimer hardwareRefreshTimer_;
    QTimer eyeUpdateTimer_;
    QElapsedTimer eyeUpdateClock_;
    QString performanceTier_{QStringLiteral("Minimal")};
    QString resourcePressure_{QStringLiteral("Normal")};
    QString avatarMode_{QStringLiteral("TwoDimensional")};
    bool reduceAnimationRate_{true};
    quint32 maxParallelTasks_{1};
    bool allowBackgroundHeavyTasks_{false};
    quint64 localModelMemoryBudgetMb_{0};
    // Activity is composed from independent producers. This avoids a late
    // chat/STT notification overwriting an active TTS speaking state.
    bool thinkingRequested_{false};
    bool listeningRequested_{false};
    bool synthesizingRequested_{false};
    bool speakingRequested_{false};
};
