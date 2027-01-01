#include "profile_controller.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QtEndian>

#include <filesystem>

namespace {
std::filesystem::path native_path(const QString& value) {
#ifdef _WIN32
    return std::filesystem::path(value.toStdWString());
#else
    return std::filesystem::path(value.toStdString());
#endif
}
QString qt_path(const std::filesystem::path& value) {
#ifdef _WIN32
    return QString::fromStdWString(value.wstring());
#else
    return QString::fromStdString(value.string());
#endif
}
}
#include <iostream>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AutoMindAI"));
    QCoreApplication::setApplicationName(QStringLiteral("ProfileControllerTest"));
    QStandardPaths::setTestModeEnabled(true);
    const QString testConfigDirectory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (testConfigDirectory.isEmpty()) return 1;
    if (!QDir(testConfigDirectory).removeRecursively() && QFileInfo::exists(testConfigDirectory)) return 1;
    if (!QDir().mkpath(testConfigDirectory)) return 1;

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
    QByteArray glbJson = R"({"asset":{"version":"2.0"}})";
    while (glbJson.size() % 4 != 0) glbJson.append(' ');
    QByteArray glbFixture("glTF", 4);
    const auto appendU32 = [&glbFixture](quint32 value) {
        char bytes[4];
        qToLittleEndian<quint32>(value, reinterpret_cast<uchar*>(bytes));
        glbFixture.append(bytes, 4);
    };
    appendU32(2);
    appendU32(static_cast<quint32>(12 + 8 + glbJson.size()));
    appendU32(static_cast<quint32>(glbJson.size()));
    appendU32(0x4E4F534A);
    glbFixture.append(glbJson);
    model.write(glbFixture);
    model.close();

    const auto configPath = std::filesystem::path(
        native_path(directory.filePath(QStringLiteral("profile.ini"))));
    const QByteArray packagedDefaults("application.name = AutoMindAI\nassistant.name = Base Assistant\n");
    QFile defaultsFile(qt_path(configPath));
    if (!defaultsFile.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
    defaultsFile.write(packagedDefaults);
    defaultsFile.close();
    {
        ProfileController profile(configPath);
        if (profile.assistantName() != QStringLiteral("Base Assistant")) {
            std::cerr << "Packaged profile defaults were not loaded\n";
            return 1;
        }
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
        profile.setAssistantName(QStringLiteral("Saved User Profile"));
        profile.setVoiceStyle(QStringLiteral("technical"));
        profile.setAvatarPortrait(QStringLiteral("cyber"));
        if (!profile.saveProfile()) {
            std::cerr << "Imported GLB model and technical voice style could not be saved: "
                      << profile.lastError().toStdString() << '\n';
            return 1;
        }
        QFile unchangedDefaults(QString::fromStdString(configPath.string()));
        if (!unchangedDefaults.open(QIODevice::ReadOnly) || unchangedDefaults.readAll() != packagedDefaults) {
            std::cerr << "Saving the assistant profile modified packaged defaults\n";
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
        QFile unchangedDefaults(QString::fromStdString(configPath.string()));
        if (!unchangedDefaults.open(QIODevice::ReadOnly) || unchangedDefaults.readAll() != packagedDefaults) {
            std::cerr << "Reloading the assistant profile modified packaged defaults\n";
            return 1;
        }
        if (reloaded.assistantName() != QStringLiteral("Saved User Profile")) {
            std::cerr << "Saved user profile did not override packaged profile defaults\n";
            return 1;
        }
        if (reloaded.voiceStyle() != QStringLiteral("technical")) {
            std::cerr << "Technical voice style was not persisted and restored\n";
            return 1;
        }
        if (reloaded.avatarPortrait() != QStringLiteral("cyber")) {
            std::cerr << "Cyber portrait selection was not persisted and restored\n";
            return 1;
        }
        reloaded.setAvatarPortrait(QStringLiteral("unknown"));
        if (reloaded.saveProfile()) {
            std::cerr << "Unsupported portrait selection was accepted\n";
            return 1;
        }
        reloaded.setAvatarPortrait(QStringLiteral("cyber"));
        reloaded.setVoiceStyle(QStringLiteral("friendly"));
        if (!reloaded.saveProfile()) {
            std::cerr << "Friendly voice style could not be saved\n";
            return 1;
        }
        reloaded.setVoiceStyle(QStringLiteral("energetic"));
        if (reloaded.saveProfile()) {
            std::cerr << "Unsupported voice style was accepted\n";
            return 1;
        }
        // Restore a supported value after the negative validation test.
        reloaded.setVoiceStyle(QStringLiteral("friendly"));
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
            std::cerr << "Could not create empty model fixture\n";
            return 1;
        }
        emptyModel.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(emptyModelPath))) {
            std::cerr << "Empty GLB model was accepted\n";
            return 1;
        }
        const QString invalidGlbPath = directory.filePath(QStringLiteral("invalid.glb"));
        QFile invalidGlb(invalidGlbPath);
        if (!invalidGlb.open(QIODevice::WriteOnly)) {
            std::cerr << "Could not create invalid GLB fixture\n";
            return 1;
        }
        invalidGlb.write("not-a-glb-file");
        invalidGlb.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(invalidGlbPath))) {
            std::cerr << "Invalid GLB header was accepted\n";
            return 1;
        }
        const QString wrongLengthGlbPath = directory.filePath(QStringLiteral("wrong-length.glb"));
        QFile wrongLengthGlb(wrongLengthGlbPath);
        if (!wrongLengthGlb.open(QIODevice::WriteOnly)) {
            std::cerr << "Could not create wrong-length GLB fixture\n";
            return 1;
        }
        QByteArray wrongLength = glbFixture;
        wrongLength[8] = char(wrongLength.size() + 1);
        wrongLengthGlb.write(wrongLength);
        wrongLengthGlb.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(wrongLengthGlbPath))) {
            std::cerr << "GLB with mismatched declared length was accepted\n";
            return 1;
        }
        const QString externalGltfPath = directory.filePath(QStringLiteral("external.gltf"));
        QFile externalGltf(externalGltfPath);
        if (!externalGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create GLTF dependency fixture\n";
            return 1;
        }
        externalGltf.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":4}]})");
        externalGltf.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(externalGltfPath))) {
            std::cerr << "GLTF with an uncopied external buffer was accepted\n";
            return 1;
        }
        const QString unsupportedVersionPath = directory.filePath(QStringLiteral("version.gltf"));
        QFile unsupportedVersion(unsupportedVersionPath);
        if (!unsupportedVersion.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create unsupported GLTF version fixture\n";
            return 1;
        }
        unsupportedVersion.write(R"({"asset":{"version":"1.0"}})");
        unsupportedVersion.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(unsupportedVersionPath))) {
            std::cerr << "Unsupported GLTF version was accepted\n";
            return 1;
        }
        const QString invalidUriPath = directory.filePath(QStringLiteral("invalid-uri.gltf"));
        QFile invalidUri(invalidUriPath);
        if (!invalidUri.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create invalid GLTF URI fixture\n";
            return 1;
        }
        invalidUri.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":42}]})");
        invalidUri.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(invalidUriPath))) {
            std::cerr << "GLTF with non-string resource URI was accepted\n";
            return 1;
        }

        const auto rejectsGltf = [&reloaded, &directory](const QString& name, const QByteArray& json) {
            const QString path = directory.filePath(name);
            QFile fixture(path);
            if (!fixture.open(QIODevice::WriteOnly | QIODevice::Text))
                return false;
            fixture.write(json);
            fixture.close();
            return !reloaded.importAvatarModel(QUrl::fromLocalFile(path));
        };
        if (!rejectsGltf(QStringLiteral("wrong-buffers.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":{}})") ||
            !rejectsGltf(QStringLiteral("wrong-image-entry.gltf"),
                         R"({"asset":{"version":"2.0"},"images":[42]})") ||
            !rejectsGltf(QStringLiteral("wrong-asset.gltf"),
                         R"({"asset":"2.0"})") ||
            !rejectsGltf(QStringLiteral("empty-uri.gltf"),
                         R"({"asset":{"version":"2.0"},"images":[{"uri":""}]})")) {
            std::cerr << "Malformed GLTF object/array schema was accepted\n";
            return 1;
        }

        if (!rejectsGltf(QStringLiteral("buffer-without-uri.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4}]})") ||
            !rejectsGltf(QStringLiteral("buffer-without-length.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AA=="}]})") ||
            !rejectsGltf(QStringLiteral("image-without-resource.gltf"),
                         R"({"asset":{"version":"2.0"},"images":[{}]})") ||
            !rejectsGltf(QStringLiteral("image-invalid-buffer-view.gltf"),
                         R"({"asset":{"version":"2.0"},"images":[{"bufferView":"0","mimeType":"image/png"}]})")) {
            std::cerr << "GLTF resources with missing or invalid required fields were accepted\n";
            return 1;
        }

        if (!rejectsGltf(QStringLiteral("image-missing-buffer-views.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"images":[{"bufferView":0,"mimeType":"image/png"}]})") ||
            !rejectsGltf(QStringLiteral("image-out-of-range-buffer-view.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"bufferViews":[],"images":[{"bufferView":0,"mimeType":"image/png"}]})") ||
            !rejectsGltf(QStringLiteral("buffer-view-out-of-range-buffer.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"bufferViews":[{"buffer":1,"byteLength":4}]})") ||
            !rejectsGltf(QStringLiteral("buffer-view-invalid-length.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"bufferViews":[{"buffer":0,"byteLength":0}]})") ||
            !rejectsGltf(QStringLiteral("buffer-view-wrong-shape.gltf"),
                         R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"bufferViews":[42]} )")) {
            std::cerr << "GLTF bufferView references with missing or invalid buffers were accepted\n";
            return 1;
        }

        const QString validBufferViewGltfPath = directory.filePath(QStringLiteral("embedded-image.gltf"));
        QFile validBufferViewGltf(validBufferViewGltfPath);
        if (!validBufferViewGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create embedded image GLTF fixture\n";
            return 1;
        }
        validBufferViewGltf.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAA==","byteLength":4}],"bufferViews":[{"buffer":0,"byteLength":4}],"images":[{"bufferView":0,"mimeType":"image/png"}]})");
        validBufferViewGltf.close();
        if (!reloaded.importAvatarModel(QUrl::fromLocalFile(validBufferViewGltfPath))) {
            std::cerr << "Valid embedded bufferView image was rejected: "
                      << reloaded.lastError().toStdString() << '\n';
            return 1;
        }

        const QString malformedGltfPath = directory.filePath(QStringLiteral("malformed.gltf"));
        QFile malformedGltf(malformedGltfPath);
        if (!malformedGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create malformed GLTF fixture\n";
            return 1;
        }
        malformedGltf.write("{not-json");
        malformedGltf.close();
        if (reloaded.importAvatarModel(QUrl::fromLocalFile(malformedGltfPath))) {
            std::cerr << "Malformed GLTF JSON was accepted\n";
            return 1;
        }

        const QString embeddedGltfPath = directory.filePath(QStringLiteral("embedded.gltf"));
        QFile embeddedGltf(embeddedGltfPath);
        if (!embeddedGltf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            std::cerr << "Could not create embedded GLTF fixture\n";
            return 1;
        }
        embeddedGltf.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AA==","byteLength":1}]})");
        embeddedGltf.close();
        if (!reloaded.importAvatarModel(QUrl::fromLocalFile(embeddedGltfPath))) {
            std::cerr << "GLTF with embedded data URI was rejected: "
                      << reloaded.lastError().toStdString() << '\n';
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
