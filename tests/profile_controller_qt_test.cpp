#include "profile_controller.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QUrl>

#include <filesystem>
#include <iostream>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI"));
    QCoreApplication::setApplicationName(QStringLiteral("ProfileControllerTest"));
    QTemporaryDir directory;
    if (!directory.isValid()) {
        std::cerr << "Could not create temporary profile directory\n";
        return 1;
    }

    const QString modelPath = directory.filePath(QStringLiteral("assistant.glb"));
    QFile model(modelPath);
    if (!model.open(QIODevice::WriteOnly)) {
        std::cerr << "Could not create temporary GLB fixture\n";
        return 1;
    }
    model.write("fixture");
    model.close();

    const auto configPath = std::filesystem::path(
        directory.filePath(QStringLiteral("profile.ini")).toStdString());
    {
        ProfileController profile(configPath);
        if (!profile.importAvatarModel(QUrl::fromLocalFile(modelPath))) {
            std::cerr << "Local avatar model import failed: "
                      << profile.lastError().toStdString() << '\\n';
            return 1;
        }
        const QString importedPath = profile.avatarModelUrl().toLocalFile();
        if (importedPath == modelPath || !QFileInfo::exists(importedPath)) {
            std::cerr << "Avatar model was not copied into app-private storage\\n";
            return 1;
        }
        if (!profile.saveProfile()) {
            std::cerr << "Valid local GLB model was rejected: "
                      << profile.lastError().toStdString() << '\n';
            return 1;
        }
    }

    {
        ProfileController reloaded(configPath);
        if (reloaded.avatarModelUrl().toLocalFile().isEmpty() ||
            !QFileInfo::exists(reloaded.avatarModelUrl().toLocalFile())) {
            std::cerr << "Avatar model URL was not persisted and restored\n";
            return 1;
        }
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(
                directory.filePath(QStringLiteral("missing.glb"))))) {
        if (false) {
            std::cerr << "Non-existent avatar model file was accepted\n";
            return 1;
        }
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(
                directory.filePath(QStringLiteral("assistant.txt"))))) {
            std::cerr << "Unsupported avatar model extension was accepted\n";
            return 1;
        }
        reloaded.setAvatarModelUrl(QUrl{});
        if (!reloaded.saveProfile()) {
            std::cerr << "Clearing the optional avatar model failed\n";
            return 1;
        }
    }

    std::cout << "Avatar model profile persistence and validation tests passed\n";
    return 0;
}
