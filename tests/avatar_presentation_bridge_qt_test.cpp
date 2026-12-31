#include "avatar_presentation_bridge.hpp"
#include "profile_controller.hpp"

#include <QCoreApplication>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>

namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void bridge_reflects_profile_activity_emotions_and_wind() {
    QTemporaryDir temporary;
    CHECK(temporary.isValid());
    ProfileController profile(
        std::filesystem::path(temporary.filePath(QStringLiteral("assistant.ini")).toStdString()));
    AvatarPresentationBridge bridge(&profile);

    CHECK(bridge.enabled());
    const QJsonObject companionState = bridge.companionState();
    CHECK(companionState.value(QStringLiteral("emotion")).toObject().size() == 8);
    const QJsonObject initialGaze = companionState.value(QStringLiteral("gaze")).toObject();
    CHECK(initialGaze.size() == 6);
    CHECK(initialGaze.contains(QStringLiteral("blink_left")));
    CHECK(initialGaze.value(QStringLiteral("blink_left")).toDouble() >= 0.0);
    CHECK(initialGaze.value(QStringLiteral("blink_left")).toDouble() <= 1.0);
    CHECK(bridge.voiceEnabled());
    CHECK(bridge.activity() == QStringLiteral("idle"));
    CHECK(bridge.activityText() == QStringLiteral("Ожидает"));
    CHECK(bridge.emotion() == QStringLiteral("neutral"));
    CHECK(bridge.windStrength() == 0.0F);
    CHECK(bridge.avatarMode() == QStringLiteral("TwoDimensional") ||
          bridge.avatarMode() == QStringLiteral("ThreeDimensional"));
    CHECK(bridge.resourcePressure() == QStringLiteral("Normal") ||
          bridge.resourcePressure() == QStringLiteral("Moderate") ||
          bridge.resourcePressure() == QStringLiteral("Severe") ||
          bridge.resourcePressure() == QStringLiteral("Critical"));
    CHECK(bridge.performanceTier() == QStringLiteral("Minimal") ||
          bridge.performanceTier() == QStringLiteral("Balanced") ||
          bridge.performanceTier() == QStringLiteral("High"));
    CHECK(bridge.maxParallelTasks() >= 1U);
    CHECK(bridge.localModelMemoryBudgetMb() <= 8192U);

    bridge.setThinking(true);
    CHECK(bridge.activity() == QStringLiteral("thinking"));
    CHECK(bridge.activityText() == QStringLiteral("Анализирует запрос"));
    CHECK(bridge.lipSyncLevel() == 0.0F);

    bridge.setThinking(false);
    bridge.setListening(true);
    CHECK(bridge.activity() == QStringLiteral("listening"));
    bridge.setThinking(true);
    CHECK(bridge.activity() == QStringLiteral("thinking"));
    bridge.setSpeaking(true);
    CHECK(bridge.activity() == QStringLiteral("speaking"));
    bridge.setThinking(false);
    CHECK(bridge.activity() == QStringLiteral("speaking"));
    bridge.setSpeaking(false);
    CHECK(bridge.activity() == QStringLiteral("listening"));
    bridge.setSynthesizing(true);
    CHECK(bridge.activity() == QStringLiteral("thinking"));
    bridge.setSynthesizing(false);
    CHECK(bridge.activity() == QStringLiteral("listening"));
    bridge.setListening(false);
    CHECK(bridge.activity() == QStringLiteral("idle"));

    bridge.setSpeaking(true);
    CHECK(bridge.activity() == QStringLiteral("speaking"));
    CHECK(bridge.setSpeechLevel(0.4F));
    CHECK(std::abs(bridge.lipSyncLevel() - 0.4F) < 0.0001F);
    CHECK(std::abs(bridge.jawOpen() - 0.4F) < 0.0001F);

    CHECK(bridge.setEmotion(QStringLiteral("smile")));
    CHECK(bridge.emotion() == QStringLiteral("smile"));
    CHECK(bridge.setEmotion(QStringLiteral("crying")));
    CHECK(bridge.mouthFrownLeft() > 0.6F);
    CHECK(bridge.emotion() == QStringLiteral("crying"));
    CHECK(bridge.setEmotion(QStringLiteral("surprise")));
    CHECK(std::abs(bridge.surprise() - 1.0F) < 0.0001F);
    CHECK(std::abs(bridge.interest() - 0.25F) < 0.0001F);
    CHECK(bridge.setEmotion(QStringLiteral("empathy")));
    CHECK(std::abs(bridge.empathy() - 1.0F) < 0.0001F);
    CHECK(bridge.setEmotion(QStringLiteral("interest")));
    CHECK(std::abs(bridge.interest() - 1.0F) < 0.0001F);
    CHECK(bridge.setEmotion(QStringLiteral("fatigue")));
    CHECK(std::abs(bridge.fatigue() - 1.0F) < 0.0001F);
    CHECK(bridge.setEmotion(QStringLiteral("motivation")));
    CHECK(std::abs(bridge.motivation() - 1.0F) < 0.0001F);
    CHECK(bridge.setEmotion(QStringLiteral("curiosity")));
    CHECK(std::abs(bridge.curiosity() - 1.0F) < 0.0001F);
    CHECK(!bridge.setEmotion(QStringLiteral("surprised-unknown")));

    bridge.setEmotionFromText(QStringLiteral("Отлично, проверка успешно завершена!"));
    CHECK(bridge.emotion() == QStringLiteral("happy"));
    bridge.setEmotionFromText(QStringLiteral("Спасибо за подробное описание."));
    CHECK(bridge.emotion() == QStringLiteral("smile"));
    bridge.setEmotionFromText(QStringLiteral("К сожалению, обнаружена серьёзная проблема."));
    CHECK(bridge.emotion() == QStringLiteral("sad"));
    bridge.setEmotionFromText(QStringLiteral("Внимание: обнаружена ошибка датчика."));
    CHECK(bridge.emotion() == QStringLiteral("frown"));
    bridge.setEmotionFromText(QStringLiteral("Давление наддува составляет 1,6 бар."));
    CHECK(bridge.emotion() == QStringLiteral("neutral"));

    CHECK(bridge.setWindStrength(0.35F));
    CHECK(std::abs(bridge.windStrength() - 0.35F) < 0.0001F);
    CHECK(!bridge.setWindStrength(-0.1F));
    CHECK(!bridge.setWindStrength(1.1F));

    profile.setSpeechEnabled(false);
    CHECK(!bridge.voiceEnabled());
    CHECK(bridge.lipSyncLevel() == 0.0F);

    bridge.setSpeaking(false);
    CHECK(bridge.activity() == QStringLiteral("idle"));
    CHECK(bridge.lipSyncLevel() == 0.0F);
    CHECK(!bridge.setSpeechLevel(-0.1F));
    CHECK(!bridge.setSpeechLevel(1.1F));
    CHECK(bridge.setTonguePose(0.2F, 0.3F, 0.1F, 0.4F));
    CHECK(std::abs(bridge.tongueOut() - 0.2F) < 0.0001F);
    CHECK(std::abs(bridge.tongueUp() - 0.3F) < 0.0001F);
    CHECK(std::abs(bridge.tongueDown() - 0.1F) < 0.0001F);
    CHECK(std::abs(bridge.tongueCurl() - 0.4F) < 0.0001F);
    CHECK(!bridge.setTonguePose(1.2F, 0.0F, 0.0F, 0.0F));
}
}


void bridge_notifies_qml_only_when_speech_level_is_accepted() {
    QTemporaryDir temporary;
    CHECK(temporary.isValid());
    ProfileController profile(
        std::filesystem::path(temporary.filePath(QStringLiteral("notifications.ini")).toStdString()));
    AvatarPresentationBridge bridge(&profile);
    int notifications = 0;
    QObject::connect(&bridge, &AvatarPresentationBridge::stateChanged,
                     [&notifications]() { ++notifications; });

    bridge.setThinking(true);
    CHECK(notifications == 1);
    bridge.setSpeaking(true);
    CHECK(notifications == 2);
    CHECK(bridge.setSpeechLevel(0.55F));
    CHECK(notifications == 3);
    CHECK(!bridge.setSpeechLevel(1.5F));
    CHECK(notifications == 3);
    bridge.setSpeaking(false);
    CHECK(notifications == 4);
    CHECK(bridge.lipSyncLevel() == 0.0F);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    bridge_reflects_profile_activity_emotions_and_wind();
    bridge_notifies_qml_only_when_speech_level_is_accepted();
    if (failures != 0) {
        std::cerr << failures << " avatar bridge tests failed\n";
        return 1;
    }
    std::cout << "All avatar bridge tests passed\n";
    return 0;
}
