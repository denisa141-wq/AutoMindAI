#include "chat_controller.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QtGlobal>

#include <iostream>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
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
    if (controller.configured()) {
        std::cerr << "Controller must remain unconfigured without an API key\n";
        return 1;
    }
    if (!controller.status().contains(QStringLiteral("AUTOMINDAI_API_KEY"))) {
        std::cerr << "Missing-key status is not reported\n";
        return 1;
    }

    controller.sendMessage(QStringLiteral("Test message"));
    if (controller.busy()) {
        std::cerr << "Controller must not start a request without credentials\n";
        return 1;
    }
    if (!controller.messages().isEmpty()) {
        std::cerr << "Unconfigured controller must not append a fake chat message\n";
        return 1;
    }
    if (!controller.status().contains(QStringLiteral("Нет подключения"))) {
        std::cerr << "Attempt to send without credentials must report unavailable AI\n";
        return 1;
    }

    std::cout << "Chat controller configuration regression test passed\n";
    return 0;
}
