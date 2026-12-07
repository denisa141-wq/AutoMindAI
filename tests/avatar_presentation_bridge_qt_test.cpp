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

void bridge_reflects_profile_and_activity() {
    QTemporaryDir temporary;
    CHECK(temporary.isValid());
    ProfileController profile(
        std::filesystem::path(temporary.filePath(QStringLiteral("assistant.ini")).toStdString()));
    AvatarPresentationBridge bridge(&profile);

    CHECK(bridge.enabled());
    CHECK(bridge.voiceEnabled());
    CHECK(bridge.activity() == QStringLiteral("idle"));
    CHECK(bridge.activityText() == QStringLiteral("Ожидает"));

    bridge.setThinking(true);
    CHECK(bridge.activity() == QStringLiteral("thinking"));
    CHECK(bridge.activityText() == QStringLiteral("Анализирует запрос"));
    CHECK(bridge.lipSyncLevel() == 0.0F);

    bridge.setSpeaking(true);
    CHECK(bridge.activity() == QStringLiteral("speaking"));
    CHECK(bridge.setSpeechLevel(0.4F));
    CHECK(std::abs(bridge.lipSyncLevel() - 0.4F) < 0.0001F);

    profile.setSpeechEnabled(false);
    CHECK(!bridge.voiceEnabled());
    CHECK(bridge.lipSyncLevel() == 0.0F);

    bridge.setSpeaking(false);
    CHECK(bridge.activity() == QStringLiteral("idle"));
    CHECK(bridge.lipSyncLevel() == 0.0F);
    CHECK(!bridge.setSpeechLevel(-0.1F));
    CHECK(!bridge.setSpeechLevel(1.1F));
}
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    bridge_reflects_profile_and_activity();
    if (failures != 0) {
        std::cerr << failures << " avatar bridge tests failed\n";
        return 1;
    }
    std::cout << "All avatar bridge tests passed\n";
    return 0;
}
