#include "chat_controller.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QUuid>
#include <QtGlobal>

#include <iostream>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI-Test"));
    QCoreApplication::setApplicationName(QStringLiteral("MemoryControllerTest"));
    QStandardPaths::setTestModeEnabled(true);
    qunsetenv("AUTOMINDAI_API_KEY");

    QTemporaryDir directory;
    if (!directory.isValid()) {
        std::cerr << "Could not create temporary test directory\n";
        return 1;
    }

    const QString configPath = directory.filePath(QStringLiteral("default.ini"));
    QFile config(configPath);
    if (!config.open(QIODevice::WriteOnly | QIODevice::Text)) {
        std::cerr << "Could not create test configuration\n";
        return 1;
    }
    config.write("ai.base_url = https://api.openai.com/v1\nai.model = gpt-4o-mini\n");
    config.close();

    ChatController controller(configPath);
    if (!controller.configured()) {
        std::cerr << "Local-first controller must be configured without a cloud API key\n";
        return 1;
    }
    if (controller.cloudFallbackEnabled()) {
        std::cerr << "Cloud fallback must be disabled by default\n";
        return 1;
    }
    if (controller.cloudFallbackAvailable()) {
        std::cerr << "Cloud fallback must not be available without an API key\n";
        return 1;
    }
    if (!controller.status().contains(QStringLiteral("Ollama"))) {
        std::cerr << "Local Ollama provider status is not reported\n";
        return 1;
    }
    if (controller.setCloudFallbackEnabled(true)) {
        std::cerr << "Cloud fallback must not enable without a cloud API key\n";
        return 1;
    }
    if (controller.cloudFallbackEnabled()) {
        std::cerr << "Rejected cloud fallback setting must remain disabled\n";
        return 1;
    }

    const QString memoryTitle = QStringLiteral("controller-test-") +
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (controller.saveMemoryRecord(QString(), memoryTitle,
            QStringLiteral("User-approved test memory about injector diagnostics"), false)) {
        std::cerr << "Memory writes must require explicit user approval\\n";
        return 1;
    }
    if (!controller.saveMemoryRecord(QString(), memoryTitle,
            QStringLiteral("User-approved test memory about injector diagnostics"), true)) {
        std::cerr << "Approved memory record was not saved\\n";
        return 1;
    }
    auto matches = controller.memoryRecords(QStringLiteral("injector diagnostics"));
    if (matches.size() != 1 || matches.front().toMap().value(QStringLiteral("title")).toString() != memoryTitle) {
        std::cerr << "Memory search did not return the saved record\\n";
        return 1;
    }
    const QString memoryId = matches.front().toMap().value(QStringLiteral("id")).toString();
    if (!controller.saveMemoryRecord(memoryId, memoryTitle,
            QStringLiteral("Updated approved memory"), true)) {
        std::cerr << "Approved memory edit failed\\n";
        return 1;
    }
    matches = controller.memoryRecords(QStringLiteral("Updated approved memory"));
    if (matches.size() != 1) {
        std::cerr << "Updated memory was not searchable\\n";
        return 1;
    }
    if (controller.deleteMemoryRecord(memoryId, false)) {
        std::cerr << "Memory deletion must require explicit confirmation\\n";
        return 1;
    }
    if (!controller.deleteMemoryRecord(memoryId, true) ||
        !controller.memoryRecords(QStringLiteral("Updated approved memory")).isEmpty()) {
        std::cerr << "Confirmed memory deletion failed\\n";
        return 1;
    }

    std::cout << "Chat controller and explicit-consent memory regression tests passed\\n";
    return 0;
}
