#include "avatar_presentation_bridge.hpp"

#include "profile_controller.hpp"
#include "runtime/platform_hardware.hpp"
#include "avatar/activity_arbiter.hpp"

#include <QStringList>

#include <algorithm>

using automind::avatar::Activity;
using automind::avatar::Emotion;

AvatarPresentationBridge::AvatarPresentationBridge(ProfileController* profile,
                                                   QObject* parent)
    : QObject(parent), profile_(profile) {
    if (profile_) {
        connect(profile_, &ProfileController::profileChanged,
                this, &AvatarPresentationBridge::synchronize);
    }
    synchronize();
    connect(&hardwareRefreshTimer_, &QTimer::timeout,
            this, &AvatarPresentationBridge::refreshHardwareProfile);
    hardwareRefreshTimer_.start(5000);
    eyeUpdateTimer_.setInterval(33);
    eyeUpdateClock_.start();
    connect(&eyeUpdateTimer_, &QTimer::timeout, this, &AvatarPresentationBridge::refreshEyeState);
    eyeUpdateTimer_.start();
}

QString AvatarPresentationBridge::activity() const {
    switch (controller_.state().activity) {
    case Activity::Idle: return QStringLiteral("idle");
    case Activity::Listening: return QStringLiteral("listening");
    case Activity::Thinking: return QStringLiteral("thinking");
    case Activity::Speaking: return QStringLiteral("speaking");
    case Activity::Alert: return QStringLiteral("alert");
    }
    return QStringLiteral("idle");
}

QString AvatarPresentationBridge::activityText() const {
    switch (controller_.state().activity) {
    case Activity::Idle: return QStringLiteral("Ожидает");
    case Activity::Listening: return QStringLiteral("Слушает");
    case Activity::Thinking: return QStringLiteral("Анализирует запрос");
    case Activity::Speaking: return QStringLiteral("Говорит");
    case Activity::Alert: return QStringLiteral("Требует внимания");
    }
    return QStringLiteral("Ожидает");
}

QString AvatarPresentationBridge::emotion() const {
    switch (controller_.state().emotion) {
    case Emotion::Neutral: return QStringLiteral("neutral");
    case Emotion::Smile: return QStringLiteral("smile");
    case Emotion::Frown: return QStringLiteral("frown");
    case Emotion::Sad: return QStringLiteral("sad");
    case Emotion::Happy: return QStringLiteral("happy");
    case Emotion::Crying: return QStringLiteral("crying");
    case Emotion::Surprise: return QStringLiteral("surprise");
    case Emotion::Empathy: return QStringLiteral("empathy");
    case Emotion::Interest: return QStringLiteral("interest");
    case Emotion::Fatigue: return QStringLiteral("fatigue");
    case Emotion::Motivation: return QStringLiteral("motivation");
    case Emotion::Curiosity: return QStringLiteral("curiosity");
    }
    return QStringLiteral("neutral");
}

bool AvatarPresentationBridge::enabled() const {
    return controller_.state().enabled;
}

bool AvatarPresentationBridge::voiceEnabled() const {
    return controller_.state().voice_enabled;
}

float AvatarPresentationBridge::lipSyncLevel() const {
    return controller_.lip_sync_level();
}

float AvatarPresentationBridge::windStrength() const {
    return controller_.state().wind_strength;
}
float AvatarPresentationBridge::joy() const { return controller_.state().expression.joy; }
float AvatarPresentationBridge::sadness() const { return controller_.state().expression.sadness; }
float AvatarPresentationBridge::surprise() const { return controller_.state().expression.surprise; }
float AvatarPresentationBridge::empathy() const { return controller_.state().expression.empathy; }
float AvatarPresentationBridge::interest() const { return controller_.state().expression.interest; }
float AvatarPresentationBridge::fatigue() const { return controller_.state().expression.fatigue; }
float AvatarPresentationBridge::motivation() const { return controller_.state().expression.motivation; }
float AvatarPresentationBridge::curiosity() const { return controller_.state().expression.curiosity; }
float AvatarPresentationBridge::eyeBlinkLeft() const {
    // The dedicated eye controller owns natural and externally requested blinks.
    return eyeGazeController_.state().blink_left;
}
float AvatarPresentationBridge::eyeBlinkRight() const {
    return eyeGazeController_.state().blink_right;
}
float AvatarPresentationBridge::pupilDilate() const {
    // Convert the eye controller's normalized pupil diameter into the
    // renderer's [0,1] dilation control.
    constexpr float minimumDiameter = 0.28F;
    constexpr float maximumDiameter = 0.82F;
    const float diameter = eyeGazeController_.state().pupil_diameter;
    return std::clamp((diameter - minimumDiameter) / (maximumDiameter - minimumDiameter),
                      0.0F, 1.0F);
}
float AvatarPresentationBridge::gazeYaw() const {
    const auto& gaze = eyeGazeController_.state();
    constexpr float maximumYawDegrees = 25.0F;
    const float averageYaw = (gaze.left_yaw_degrees + gaze.right_yaw_degrees) * 0.5F;
    return std::clamp(averageYaw / maximumYawDegrees, -1.0F, 1.0F);
}
float AvatarPresentationBridge::gazePitch() const {
    const auto& gaze = eyeGazeController_.state();
    constexpr float maximumPitchDegrees = 15.0F;
    const float averagePitch = (gaze.left_pitch_degrees + gaze.right_pitch_degrees) * 0.5F;
    return std::clamp(averagePitch / maximumPitchDegrees, -1.0F, 1.0F);
}
float AvatarPresentationBridge::browDownLeft() const { return controller_.state().face.brow_down_left; }
float AvatarPresentationBridge::browDownRight() const { return controller_.state().face.brow_down_right; }
float AvatarPresentationBridge::browInnerUpLeft() const { return controller_.state().face.brow_inner_up_left; }
float AvatarPresentationBridge::browInnerUpRight() const { return controller_.state().face.brow_inner_up_right; }
float AvatarPresentationBridge::mouthSmileLeft() const { return controller_.state().face.mouth_smile_left; }
float AvatarPresentationBridge::mouthSmileRight() const { return controller_.state().face.mouth_smile_right; }
float AvatarPresentationBridge::mouthFrownLeft() const { return controller_.state().face.mouth_frown_left; }
float AvatarPresentationBridge::mouthFrownRight() const { return controller_.state().face.mouth_frown_right; }
float AvatarPresentationBridge::jawOpen() const { return controller_.state().face.jaw_open; }
float AvatarPresentationBridge::mouthPucker() const { return controller_.state().face.mouth_pucker; }
float AvatarPresentationBridge::cheekPuffLeft() const { return controller_.state().face.cheek_puff_left; }
float AvatarPresentationBridge::cheekPuffRight() const { return controller_.state().face.cheek_puff_right; }
float AvatarPresentationBridge::tongueOut() const { return controller_.state().face.tongue_out; }
float AvatarPresentationBridge::tongueUp() const { return controller_.state().face.tongue_up; }
float AvatarPresentationBridge::tongueDown() const { return controller_.state().face.tongue_down; }
float AvatarPresentationBridge::tongueCurl() const { return controller_.state().face.tongue_curl; }
QString AvatarPresentationBridge::performanceTier() const { return performanceTier_; }
QString AvatarPresentationBridge::resourcePressure() const { return resourcePressure_; }
QString AvatarPresentationBridge::avatarMode() const { return avatarMode_; }
bool AvatarPresentationBridge::reduceAnimationRate() const { return reduceAnimationRate_; }
quint32 AvatarPresentationBridge::maxParallelTasks() const { return maxParallelTasks_; }
bool AvatarPresentationBridge::allowBackgroundHeavyTasks() const { return allowBackgroundHeavyTasks_; }
quint64 AvatarPresentationBridge::localModelMemoryBudgetMb() const { return localModelMemoryBudgetMb_; }

void AvatarPresentationBridge::setThinking(bool active) {
    if (thinkingRequested_ == active) return;
    thinkingRequested_ = active;
    refreshActivity();
}

void AvatarPresentationBridge::setListening(bool active) {
    if (listeningRequested_ == active) return;
    listeningRequested_ = active;
    refreshActivity();
}

void AvatarPresentationBridge::setSynthesizing(bool active) {
    if (synthesizingRequested_ == active) return;
    synthesizingRequested_ = active;
    refreshActivity();
}

void AvatarPresentationBridge::setSpeaking(bool active) {
    if (speakingRequested_ == active) return;
    speakingRequested_ = active;
    if (!active) {
        // Reset to the neutral speech level when synthesis stops.
        static_cast<void>(controller_.set_speech_level(0.0F));
    }
    refreshActivity();
}

bool AvatarPresentationBridge::setEmotion(const QString& value) {
    const QString key = value.trimmed().toLower();
    if (key == QStringLiteral("neutral")) controller_.set_emotion(Emotion::Neutral);
    else if (key == QStringLiteral("smile")) controller_.set_emotion(Emotion::Smile);
    else if (key == QStringLiteral("frown")) controller_.set_emotion(Emotion::Frown);
    else if (key == QStringLiteral("sad")) controller_.set_emotion(Emotion::Sad);
    else if (key == QStringLiteral("happy")) controller_.set_emotion(Emotion::Happy);
    else if (key == QStringLiteral("crying")) controller_.set_emotion(Emotion::Crying);
    else if (key == QStringLiteral("surprise")) controller_.set_emotion(Emotion::Surprise);
    else if (key == QStringLiteral("empathy")) controller_.set_emotion(Emotion::Empathy);
    else if (key == QStringLiteral("interest")) controller_.set_emotion(Emotion::Interest);
    else if (key == QStringLiteral("fatigue")) controller_.set_emotion(Emotion::Fatigue);
    else if (key == QStringLiteral("motivation")) controller_.set_emotion(Emotion::Motivation);
    else if (key == QStringLiteral("curiosity")) controller_.set_emotion(Emotion::Curiosity);
    else return false;
    emit stateChanged();
    return true;
}

void AvatarPresentationBridge::setEmotionFromText(const QString& response) {
    const QString text = response.toLower();

    const auto containsAny = [&text](const QStringList& terms) {
        for (const QString& term : terms) {
            if (text.contains(term)) return true;
        }
        return false;
    };

    Emotion detected = Emotion::Neutral;
    if (containsAny({QStringLiteral("к сожалению"), QStringLiteral("сожалею"),
                     QStringLiteral("мне жаль"), QStringLiteral("сочувств"),
                     QStringLiteral("i'm sorry"), QStringLiteral("unfortunately"),
                     QStringLiteral("my condolences")})) {
        detected = Emotion::Sad;
    } else if (containsAny({QStringLiteral("удивительно"), QStringLiteral("неожиданно"), QStringLiteral("surprising"), QStringLiteral("unexpected")})) {
        detected = Emotion::Surprise;
    } else if (containsAny({QStringLiteral("интересно"), QStringLiteral("любопытно"), QStringLiteral("interesting")})) {
        detected = Emotion::Curiosity;
    } else if (containsAny({QStringLiteral("устал"), QStringLiteral("перерыв"), QStringLiteral("tired"), QStringLiteral("fatigue")})) {
        detected = Emotion::Fatigue;
    } else if (containsAny({QStringLiteral("внимание"), QStringLiteral("опасно"),
                            QStringLiteral("предупреждение"), QStringLiteral("ошибка"),
                            QStringLiteral("не удалось"), QStringLiteral("критическ"),
                            QStringLiteral("warning"), QStringLiteral("danger"),
                            QStringLiteral("error"), QStringLiteral("failed")})) {
        detected = Emotion::Frown;
    } else if (containsAny({QStringLiteral("отлично"), QStringLiteral("прекрасно"),
                            QStringLiteral("успешно"), QStringLiteral("поздравляю"),
                            QStringLiteral("рад сообщить"), QStringLiteral("great"),
                            QStringLiteral("excellent"), QStringLiteral("successfully")})) {
        detected = Emotion::Happy;
    } else if (containsAny({QStringLiteral("спасибо"), QStringLiteral("пожалуйста"),
                            QStringLiteral("рад помочь"), QStringLiteral("thank you"),
                            QStringLiteral("you're welcome")})) {
        detected = Emotion::Smile;
    }

    controller_.set_emotion(detected);
    emit stateChanged();
}

bool AvatarPresentationBridge::setWindStrength(float strength) {
    const bool accepted = controller_.set_wind_strength(strength);
    if (accepted) emit stateChanged();
    return accepted;
}

bool AvatarPresentationBridge::setSpeechLevel(float level) {
    const bool accepted = controller_.set_speech_level(level);
    if (accepted) emit stateChanged();
    return accepted;
}

bool AvatarPresentationBridge::setCheekPuff(float left, float right) {
    if (!controller_.set_cheek_puff(left, right)) return false;
    emit stateChanged();
    return true;
}

bool AvatarPresentationBridge::setTonguePose(float out, float up, float down, float curl) {
    const bool accepted = controller_.set_tongue_pose(out, up, down, curl);
    if (accepted) emit stateChanged();
    return accepted;
}

QJsonObject AvatarPresentationBridge::companionState() const {
    const auto& expression = controller_.state().expression;
    const auto& gaze = eyeGazeController_.state();
    const QJsonObject emotion{
        {QStringLiteral("joy"), expression.joy},
        {QStringLiteral("sadness"), expression.sadness},
        {QStringLiteral("surprise"), expression.surprise},
        {QStringLiteral("empathy"), expression.empathy},
        {QStringLiteral("interest"), expression.interest},
        {QStringLiteral("fatigue"), expression.fatigue},
        {QStringLiteral("motivation"), expression.motivation},
        {QStringLiteral("curiosity"), expression.curiosity}
    };
    const QJsonObject gazeObject{
        {QStringLiteral("left_yaw_deg"), gaze.left_yaw_degrees},
        {QStringLiteral("left_pitch_deg"), gaze.left_pitch_degrees},
        {QStringLiteral("right_yaw_deg"), gaze.right_yaw_degrees},
        {QStringLiteral("right_pitch_deg"), gaze.right_pitch_degrees},
        {QStringLiteral("blink_left"), gaze.blink_left},
        {QStringLiteral("blink_right"), gaze.blink_right}
    };
    return QJsonObject{{QStringLiteral("emotion"), emotion}, {QStringLiteral("gaze"), gazeObject}};
}

void AvatarPresentationBridge::refreshEyeState() {
    const qint64 elapsedNanoseconds = eyeUpdateClock_.nsecsElapsed();
    eyeUpdateClock_.restart();
    const float deltaSeconds = static_cast<float>(
        static_cast<double>(elapsedNanoseconds) / 1'000'000'000.0);
    eyeTarget_.speech_active = controller_.state().activity == Activity::Speaking &&
        controller_.state().voice_enabled;
    eyeTarget_.speech_emphasis = controller_.state().speech_level;
    eyeGazeController_.update(eyeTarget_, deltaSeconds);
    emit stateChanged();
}

void AvatarPresentationBridge::setActivity(Activity activity) {
    if (controller_.state().activity == activity) return;
    controller_.set_activity(activity);
    emit stateChanged();
}

void AvatarPresentationBridge::refreshActivity() {
    setActivity(automind::avatar::resolve_activity(
        speakingRequested_, synthesizingRequested_, thinkingRequested_, listeningRequested_));
}

void AvatarPresentationBridge::refreshHardwareProfile() {
    const auto hardware = hardwareMonitor_.sample();
    const auto decision = resourceGovernor_.update(hardware);
    const auto& runtime = decision.profile;

    QString pressure;
    switch (decision.pressure) {
    case automind::runtime::ResourcePressure::Normal: pressure = QStringLiteral("Normal"); break;
    case automind::runtime::ResourcePressure::Moderate: pressure = QStringLiteral("Moderate"); break;
    case automind::runtime::ResourcePressure::Severe: pressure = QStringLiteral("Severe"); break;
    case automind::runtime::ResourcePressure::Critical: pressure = QStringLiteral("Critical"); break;
    }

    QString tier;
    switch (runtime.tier) {
    case automind::runtime::PerformanceTier::Minimal: tier = QStringLiteral("Minimal"); break;
    case automind::runtime::PerformanceTier::Balanced: tier = QStringLiteral("Balanced"); break;
    case automind::runtime::PerformanceTier::High: tier = QStringLiteral("High"); break;
    }

    QString avatarMode;
    switch (runtime.avatar_mode) {
    case automind::runtime::AvatarMode::Disabled:
    case automind::runtime::AvatarMode::TwoDimensional:
        avatarMode = QStringLiteral("TwoDimensional");
        break;
    case automind::runtime::AvatarMode::ThreeDimensional:
        avatarMode = QStringLiteral("ThreeDimensional");
        break;
    }

    const bool changed = pressure != resourcePressure_ ||
        tier != performanceTier_ ||
        avatarMode_ != avatarMode ||
        reduceAnimationRate_ != runtime.reduce_animation_rate ||
        maxParallelTasks_ != runtime.max_parallel_tasks ||
        allowBackgroundHeavyTasks_ != runtime.allow_background_heavy_tasks ||
        localModelMemoryBudgetMb_ != runtime.max_local_model_memory_mb;
    resourcePressure_ = pressure;
    performanceTier_ = tier;
    avatarMode_ = avatarMode;
    reduceAnimationRate_ = runtime.reduce_animation_rate;
    maxParallelTasks_ = runtime.max_parallel_tasks;
    allowBackgroundHeavyTasks_ = runtime.allow_background_heavy_tasks;
    localModelMemoryBudgetMb_ = runtime.max_local_model_memory_mb;
    controller_.set_render_mode(avatarMode_ == QStringLiteral("ThreeDimensional")
        ? automind::avatar::RenderMode::ThreeD
        : automind::avatar::RenderMode::StaticImage);
    if (changed) emit stateChanged();
}

void AvatarPresentationBridge::synchronize() {
    refreshHardwareProfile();
    controller_.set_enabled(true);
    controller_.set_voice_enabled(profile_ ? profile_->speechEnabled() : false);
    controller_.set_render_mode(avatarMode_ == QStringLiteral("ThreeDimensional")
        ? automind::avatar::RenderMode::ThreeD
        : automind::avatar::RenderMode::StaticImage);
    if (profile_) {
        const auto modelUrl = profile_->avatarModelUrl();
        const bool accepted = controller_.set_asset_uri(
            modelUrl.toString(QUrl::FullyEncoded).toStdString());
        if (!accepted) (void)controller_.set_asset_uri({});
    } else {
        (void)controller_.set_asset_uri({});
    }
    emit stateChanged();
}
