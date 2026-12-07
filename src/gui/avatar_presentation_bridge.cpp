#include "avatar_presentation_bridge.hpp"

#include "profile_controller.hpp"

using automind::avatar::Activity;

AvatarPresentationBridge::AvatarPresentationBridge(ProfileController* profile,
                                                   QObject* parent)
    : QObject(parent), profile_(profile) {
    if (profile_) {
        connect(profile_, &ProfileController::profileChanged,
                this, &AvatarPresentationBridge::synchronize);
    }
    synchronize();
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

bool AvatarPresentationBridge::enabled() const {
    return controller_.state().enabled;
}

bool AvatarPresentationBridge::voiceEnabled() const {
    return controller_.state().voice_enabled;
}

float AvatarPresentationBridge::lipSyncLevel() const {
    return controller_.lip_sync_level();
}

void AvatarPresentationBridge::setThinking(bool active) {
    setActivity(active ? Activity::Thinking : Activity::Idle);
}

void AvatarPresentationBridge::setSpeaking(bool active) {
    setActivity(active ? Activity::Speaking : Activity::Idle);
}

bool AvatarPresentationBridge::setSpeechLevel(float level) {
    const bool accepted = controller_.set_speech_level(level);
    if (accepted) emit stateChanged();
    return accepted;
}

void AvatarPresentationBridge::setActivity(Activity activity) {
    controller_.set_activity(activity);
    emit stateChanged();
}

void AvatarPresentationBridge::synchronize() {
    controller_.set_enabled(true);
    controller_.set_voice_enabled(profile_ ? profile_->speechEnabled() : false);
    controller_.set_render_mode(automind::avatar::RenderMode::ThreeD);
    if (profile_) {
        const auto modelUrl = profile_->avatarModelUrl();
        const bool accepted = controller_.set_asset_uri(
            modelUrl.toString(QUrl::FullyEncoded).toStdString());
        if (!accepted) controller_.set_asset_uri({});
    } else {
        controller_.set_asset_uri({});
    }
    emit stateChanged();
}
