#include "chat_controller.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTimer>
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
    QFile originalConfigFile(configPath);
    if (!originalConfigFile.open(QIODevice::ReadOnly)) return 1;
    const QByteArray originalConfig = originalConfigFile.readAll();
    originalConfigFile.close();

    const QString appDataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir(appDataPath).removeRecursively();

    const QString evolutionStatePath = directory.filePath(QStringLiteral("evolution-state"));
    qputenv("AUTOMINDAI_EVOLUTION_STATE_DIR", evolutionStatePath.toUtf8());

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
    if (!controller.setCloudFallbackEnabled(false)) {
        std::cerr << "Writing a user override for cloud fallback failed\n";
        return 1;
    }
    QFile configAfterWrite(configPath);
    if (!configAfterWrite.open(QIODevice::ReadOnly) ||
        configAfterWrite.readAll() != originalConfig) {
        std::cerr << "Changing cloud fallback must not rewrite the core config file\n";
        return 1;
    }
    if (!QFile::exists(QDir(appDataPath).filePath(QStringLiteral("user-settings.ini")))) {
        std::cerr << "Cloud fallback override was not written to its sidecar file\n";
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

    // An oversized submitted turn must be bounded, not prevent the whole
    // conversation history from being persisted.
    controller.sendMessage(QString(1024 * 1024 + 128, QLatin1Char('x')));
    QFile heartbeat(QDir(evolutionStatePath).filePath(QStringLiteral("runtime-status.json")));
    if (!heartbeat.open(QIODevice::ReadOnly)) {
        std::cerr << "Runtime heartbeat was not written after an ordinary chat request\n";
        return 1;
    }
    const auto heartbeatStatus = QJsonDocument::fromJson(heartbeat.readAll()).object();
    if (heartbeatStatus.value(QStringLiteral("diagnostics_active")).toBool() ||
        !heartbeatStatus.value(QStringLiteral("user_interacting")).toBool()) {
        std::cerr << "Ordinary chat activity was incorrectly reported as vehicle diagnostics or not marked as user interaction\n";
        return 1;
    }
    QEventLoop waitForRequest;
    QObject::connect(&controller, &ChatController::busyChanged, &waitForRequest, [&]() {
        if (!controller.busy()) waitForRequest.quit();
    });
    QTimer::singleShot(10000, &waitForRequest, &QEventLoop::quit);
    if (controller.busy()) waitForRequest.exec();
    if (!heartbeatObservedWhileBusy || ordinaryChatMarkedAsDiagnostics) {
        std::cerr << "Ordinary chat activity was incorrectly reported as active vehicle diagnostics\n";
        return 1;
    }
    if (controller.busy()) {
        std::cerr << "Timed out waiting for oversized history regression request\n";
        return 1;
    }
    const QString historyFilePath = QDir(appDataPath).filePath(QStringLiteral("data/chat_history.json"));
    QFile historyFile(historyFilePath);
    if (!historyFile.open(QIODevice::ReadOnly)) {
        std::cerr << "Oversized chat turn prevented history file creation\n";
        return 1;
    }
    const auto historyDocument = QJsonDocument::fromJson(historyFile.readAll());
    const auto storedMessages = historyDocument.object().value(QStringLiteral("messages")).toArray();
    if (storedMessages.isEmpty() ||
        storedMessages.at(0).toObject().value(QStringLiteral("content")).toString().size() != 1024 * 1024) {
        std::cerr << "Oversized chat turn was not safely truncated in persisted history\n";
        return 1;
    }

    std::cout << "Chat controller and explicit-consent memory regression tests passed\n";
    return 0;
}
