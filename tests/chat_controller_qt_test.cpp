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

    std::cout << "Chat controller configuration regression test passed\n";
    return 0;
}
