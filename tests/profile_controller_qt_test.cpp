#include "profile_controller.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <filesystem>
#include <iostream>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI"));
    QCoreApplication::setApplicationName(QStringLiteral("ProfileControllerTest"));
    QStandardPaths::setTestModeEnabled(true);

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
                      << profile.lastError().toStdString() << '\n';
            return 1;
        }
        const QString importedPath = profile.avatarModelUrl().toLocalFile();
        if (importedPath == modelPath || !QFileInfo::exists(importedPath)) {
            std::cerr << "Avatar model was not copied into app-private storage\n";
            return 1;
        }
        if (!profile.saveProfile()) {
            std::cerr << "Imported GLB model could not be saved: "
                      << profile.lastError().toStdString() << '\n';
            return 1;
        }
    }

    {
        ProfileController reloaded(configPath);
        const QString restoredPath = reloaded.avatarModelUrl().toLocalFile();
        if (restoredPath.isEmpty() || !QFileInfo::exists(restoredPath)) {
            std::cerr << "Avatar model URL was not persisted and restored\n";
            return 1;
        }
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(
                directory.filePath(QStringLiteral("missing.glb"))))) {
            std::cerr << "Non-existent avatar model file was accepted\n";
            return 1;
        }
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(
                directory.filePath(QStringLiteral("assistant.txt"))))) {
            std::cerr << "Unsupported avatar model extension was accepted\n";
            return 1;
        }
        const QString emptyModelPath = directory.filePath(QStringLiteral("empty.glb"));
        QFile emptyModel(emptyModelPath);
        if (!emptyModel.open(QIODevice::WriteOnly)) {
            std::cerr << "Could not create empty model fixture\\n";
            return 1;
        }
        emptyModel.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(emptyModelPath))) {
            std::cerr << "Empty GLB model was accepted\\n";
            return 1;
        }
        const QString externalGltfPath = directory.filePath(QStringLiteral("external.gltf"));
        QFile externalGltf(externalGltfPath);
        if (!externalGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create GLTF dependency fixture\\n";
            return 1;
        }
        externalGltf.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":4}]})");
        externalGltf.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(externalGltfPath))) {
            std::cerr << "GLTF with an uncopied external buffer was accepted\\n";
            return 1;
        }
        const QString malformedGltfPath = directory.filePath(QStringLiteral("malformed.gltf"));
        QFile malformedGltf(malformedGltfPath);
        if (!malformedGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create malformed GLTF fixture\\n";
            return 1;
        }
        malformedGltf.write("{not-json");
        malformedGltf.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(malformedGltfPath))) {
            std::cerr << "Malformed GLTF JSON was accepted\\n";
            return 1;
        }

        const QString embeddedGltfPath = directory.filePath(QStringLiteral("embedded.gltf"));
        QFile embeddedGltf(embeddedGltfPath);
        if (!embeddedGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create embedded GLTF fixture\\n";
            return 1;
        }
        embeddedGltf.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AA=="}]})");
        embeddedGltf.close();
        if (!reloaded.importAvatarModel(QUrl::fromLocalFile(embeddedGltfPath))) {
            std::cerr << "GLTF with embedded data URI was rejected: "
                      << reloaded.lastError().toStdString() << '\\n';
            return 1;
        }
        reloaded.setAvatarModelUrl(QUrl{});
        if (!reloaded.saveProfile()) {
            std::cerr << "Clearing the optional avatar model failed\n";
            return 1;
        }
    }

    std::cout << "Avatar model import, persistence and validation tests passed\n";
    return 0;
}
