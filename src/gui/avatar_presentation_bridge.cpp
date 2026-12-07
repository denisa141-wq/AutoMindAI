#include "avatar_presentation_bridge.hpp"

#include "chat_controller.hpp"
#include "profile_controller.hpp"

#include <utility>

using automind::avatar::Activity;

AvatarPresentationBridge::AvatarPresentationBridge(ProfileController* profile,
                                                   ChatController* chat,
                                                   QObject* parent)
    : QObject(parent), profile_(profile), chat_(chat) {
    if (profile_) {
        connect(profile_, &ProfileController::profileChanged,
                this, &AvatarPresentationBridge::synchronize);
    }
    if (chat_) {
        connect(chat_, &ChatController::busyChanged,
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

bool AvatarPresentationBridge::setSpeechLevel(float level) {
    const bool accepted = controller_.set_speech_level(level);
    if (accepted) emit stateChanged();
    return accepted;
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

    // A pending chat request is a thinking state, not speaking. Lip movement
    // remains zero until a real audio playback source supplies amplitude data.
    controller_.set_activity(chat_ && chat_->busy()
        ? Activity::Thinking : Activity::Idle);
    controller_.set_speech_level(0.0F);
    emit stateChanged();
}
