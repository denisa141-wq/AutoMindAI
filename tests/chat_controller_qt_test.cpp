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
    config.write("ai.local_base_url = http://127.0.0.1:11434/v1\nai.local_model = test-local-model\nai.cloud_base_url = https://api.openai.com/v1\nai.cloud_model = test-cloud-model\n");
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
    if (!controller.status().contains(QStringLiteral("test-local-model"))) {
        std::cerr << "Configured local model name is not reflected in the provider status\n";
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

    const QString uniqueToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString memoryTitle = QStringLiteral("controller-test-") + uniqueToken;
    const QString memoryBody = QStringLiteral("controller-memory-") + uniqueToken;
    const QString updatedBody = QStringLiteral("updated-memory-") + uniqueToken;
    if (controller.saveMemoryRecord(QString(), memoryTitle, memoryBody, false)) {
        std::cerr << "Memory writes must require explicit user approval\n";
        return 1;
    }
    if (!controller.saveMemoryRecord(QString(), memoryTitle, memoryBody, true)) {
        std::cerr << "Approved memory record was not saved\n";
        return 1;
    }
    auto matches = controller.memoryRecords(uniqueToken);
    if (matches.size() != 1 || matches.front().toMap().value(QStringLiteral("title")).toString() != memoryTitle) {
        std::cerr << "Memory search did not return the saved record\n";
        return 1;
    }
    const QString memoryId = matches.front().toMap().value(QStringLiteral("id")).toString();
    if (!controller.saveMemoryRecord(memoryId, memoryTitle,
            updatedBody, true)) {
        std::cerr << "Approved memory edit failed\n";
        return 1;
    }
    matches = controller.memoryRecords(uniqueToken);
    if (matches.size() != 1) {
        std::cerr << "Updated memory was not searchable\n";
        return 1;
    }
    if (controller.deleteMemoryRecord(memoryId, false)) {
        std::cerr << "Memory deletion must require explicit confirmation\n";
        return 1;
    }
    if (!controller.deleteMemoryRecord(memoryId, true) ||
        !controller.memoryRecords(uniqueToken).isEmpty()) {
        std::cerr << "Confirmed memory deletion failed\n";
        return 1;
    }

    std::cout << "Chat controller and explicit-consent memory regression tests passed\n";
    return 0;
}
