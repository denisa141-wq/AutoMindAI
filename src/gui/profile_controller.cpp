#include "profile_controller.hpp"

#include <QSaveFile>
#include <QTextStream>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDir>
#include <QRegularExpression>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QtEndian>

#include <array>
#include <cmath>

namespace {
QString readValue(const QMap<QString, QString>& values, const QString& key,
                  const QString& fallback) {
    return values.contains(key) ? values.value(key) : fallback;
}

bool oneOf(const QString& value, std::initializer_list<QString> choices) {
    for (const auto& choice : choices) if (value == choice) return true;
    return false;
}
}

ProfileController::ProfileController(std::filesystem::path configPath, QObject* parent)
    : QObject(parent), configPath_(std::move(configPath)) {
    load();
}

bool ProfileController::load() {
    QFile file(QString::fromStdString(configPath_.string()));
    if (!file.exists()) {
        firstRun_ = true;
        emit profileChanged();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setError(QStringLiteral("Cannot read configuration: ") + file.errorString());
        return false;
    }

    QMap<QString, QString> values;
    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) continue;
        const qsizetype separator = line.indexOf('=');
        if (separator <= 0) continue;
        values.insert(line.left(separator).trimmed(), line.mid(separator + 1).trimmed());
    }

    firstRun_ = (readValue(values, "assistant.setup_completed", "false") != "true" &&
                 readValue(values, "assistant.setup_completed", "false") != "1");
    assistantName_ = readValue(values, "assistant.name", assistantName_);
    language_ = readValue(values, "assistant.language", language_);
    avatarGender_ = readValue(values, "assistant.avatar_gender", avatarGender_);
    avatarStyle_ = readValue(values, "assistant.avatar_style", avatarStyle_);
    avatarPortrait_ = readValue(values, "assistant.avatar_portrait", avatarPortrait_);
    avatarModelUrl_ = QUrl(readValue(values, "assistant.avatar_model_url", QString{}));
    voiceId_ = readValue(values, "assistant.voice_id", voiceId_);
    voiceStyle_ = readValue(values, "assistant.voice_style", voiceStyle_);
    communicationStyle_ = readValue(values, "assistant.communication_style", communicationStyle_);
    const QString speech = readValue(values, "assistant.speech_enabled", "true");
    if (speech == "true" || speech == "1") {
        speechEnabled_ = true;
    } else if (speech == "false" || speech == "0") {
        speechEnabled_ = false;
    } else {
        setError(QStringLiteral("assistant.speech_enabled must be true/false or 1/0."));
        emit profileChanged();
        return false;
    }

    QString validationError;
    if (!validate(&validationError)) {
        setError(validationError);
        emit profileChanged();
        return false;
    }
    setError({});
    emit profileChanged();
    return true;
}

bool ProfileController::validate(QString* reason) const {
    if (assistantName_.trimmed().isEmpty() || assistantName_.size() > 48) {
        *reason = QStringLiteral("Имя ассистента должно содержать от 1 до 48 символов."); return false;
    }
    if (!oneOf(language_, {"ru-RU", "en-US", "lv-LV", "de-DE"})) {
        *reason = QStringLiteral("Выберите поддерживаемый язык."); return false;
    }
    if (!oneOf(avatarGender_, {"male", "female", "neutral"})) {
        *reason = QStringLiteral("Некорректный вариант внешности."); return false;
    }
    if (!oneOf(avatarStyle_, {"realistic-3d", "stylized-3d", "2d", "minimal"})) {
        *reason = QStringLiteral("Некорректный стиль аватара."); return false;
    }
    if (!oneOf(avatarPortrait_, {"classic", "cyber"})) {
        *reason = QStringLiteral("Некорректный вариант портрета ассистента."); return false;
    }
    if (!avatarModelUrl_.isEmpty()) {
        const QString scheme = avatarModelUrl_.scheme().toLower();
        const QString suffix = QFileInfo(avatarModelUrl_.path()).suffix().toLower();
        const QFileInfo modelFile(avatarModelUrl_.toLocalFile());
        if (!avatarModelUrl_.isLocalFile() ||
            scheme != QStringLiteral("file") ||
            !oneOf(suffix, {"glb", "gltf"}) ||
            avatarModelUrl_.toString(QUrl::FullyEncoded).size() > 2048 ||
            !modelFile.exists() || !modelFile.isFile() || !modelFile.isReadable()) {
            *reason = QStringLiteral("Выберите существующий и доступный для чтения локальный файл .glb или .gltf."); return false;
        }
    }
    if (!oneOf(voiceStyle_, {"calm", "neutral", "technical", "friendly"})) {
        *reason = QStringLiteral("Некорректный стиль голоса."); return false;
    }
    if (!oneOf(communicationStyle_, {"technical", "concise", "detailed", "friendly"})) {
        *reason = QStringLiteral("Некорректная манера общения."); return false;
    }
    if (voiceId_.isEmpty() || voiceId_.size() > 64) {
        *reason = QStringLiteral("Некорректный идентификатор голоса."); return false;
    }
    return true;
}

bool ProfileController::importAvatarModel(const QUrl& sourceUrl) {
    if (sourceUrl.isEmpty()) {
        setError(QStringLiteral("Файл 3D-модели не выбран."));
        return false;
    }

    const QString fileName = sourceUrl.fileName();
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (!oneOf(suffix, {"glb", "gltf"})) {
        setError(QStringLiteral("Поддерживаются только файлы .glb и .gltf."));
        return false;
    }

    // Android's native document picker can return content:// URLs. Qt's Android
    // file engine can read these while the picker-granted permission is active.
    // Copy the selected document into app-private storage so RuntimeLoader can
    // reopen it on later launches without depending on a transient URI grant.
    const QString sourceName = sourceUrl.isLocalFile()
        ? sourceUrl.toLocalFile()
        : sourceUrl.toString(QUrl::FullyEncoded);
    QFile source(sourceName);
    if (!source.open(QIODevice::ReadOnly)) {
        setError(QStringLiteral("Не удалось открыть выбранную модель: ") + source.errorString());
        return false;
    }

    constexpr qint64 maximumModelBytes = 512LL * 1024LL * 1024LL;
    // Some Android document providers report an unknown size (0 or -1)
    // even when the stream contains data. Enforce the upper bound while
    // copying and reject an empty stream after the copy instead.
    if (source.size() > maximumModelBytes) {
        setError(QStringLiteral("Размер модели не должен превышать 512 МБ."));
        return false;
    }

    // GLB is a binary container, not just a filename extension. Validate its
    // version and declared total length before accepting it for RuntimeLoader.
    quint32 expectedGlbBytes = 0;
    if (suffix == QStringLiteral("glb")) {
        QFile headerSource(sourceName);
        if (!headerSource.open(QIODevice::ReadOnly)) {
            setError(QStringLiteral("Не удалось повторно открыть GLB для проверки: ") + headerSource.errorString());
            return false;
        }
        const QByteArray header = headerSource.read(12);
        if (header.size() != 12 || header.left(4) != QByteArray("glTF", 4)) {
            setError(QStringLiteral("Файл GLB не содержит корректный заголовок glTF."));
            return false;
        }
        const auto* headerBytes = reinterpret_cast<const uchar*>(header.constData());
        const quint32 version = qFromLittleEndian<quint32>(headerBytes + 4);
        expectedGlbBytes = qFromLittleEndian<quint32>(headerBytes + 8);
        if (version != 2 || expectedGlbBytes < 20 ||
            (source.size() > 0 && source.size() != expectedGlbBytes)) {
            setError(QStringLiteral("Некорректная версия GLB или длина файла не совпадает с заголовком."));
            return false;
        }
    }

    // A standalone .gltf file may reference sibling .bin files or textures.
    // Since this importer copies one document, accepting external URIs would
    // create a model that appears imported but cannot be rendered afterwards.
    if (suffix == QStringLiteral("gltf")) {
        // Parse through a second handle. Some Android document providers expose
        // content URIs as non-seekable streams, so the copy handle must remain
        // untouched until the sequential copy below.
        constexpr qint64 maximumGltfJsonBytes = 64LL * 1024LL * 1024LL;
        QFile jsonSource(sourceName);
        if (!jsonSource.open(QIODevice::ReadOnly)) {
            setError(QStringLiteral("Не удалось повторно открыть GLTF для проверки: ") + jsonSource.errorString());
            return false;
        }
        if (jsonSource.size() > maximumGltfJsonBytes) {
            setError(QStringLiteral("JSON-файл GLTF превышает лимит 64 МБ. Используйте GLB для крупных моделей."));
            return false;
        }
        const QByteArray jsonData = jsonSource.read(maximumGltfJsonBytes + 1);
        if (jsonData.isEmpty() || jsonData.size() > maximumGltfJsonBytes || !jsonSource.atEnd()) {
            setError(QStringLiteral("Не удалось прочитать JSON-файл GLTF или превышен лимит 64 МБ."));
            return false;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(jsonData, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            setError(QStringLiteral("Файл GLTF содержит некорректный JSON."));
            return false;
        }
        const QJsonObject root = document.object();
        const QJsonValue assetValue = root.value(QStringLiteral("asset"));
        if (!assetValue.isObject() ||
            assetValue.toObject().value(QStringLiteral("version")).toString() != QStringLiteral("2.0")) {
            setError(QStringLiteral("Поддерживается только корректный glTF 2.0 с объектом asset."));
            return false;
        }
        for (const QString& section : {QStringLiteral("buffers"), QStringLiteral("images")}) {
            const QJsonValue sectionValue = root.value(section);
            if (sectionValue.isUndefined())
                continue;
            if (!sectionValue.isArray()) {
                setError(QStringLiteral("Раздел ") + section + QStringLiteral(" в GLTF должен быть массивом."));
                return false;
            }
            const QJsonArray entries = sectionValue.toArray();
            for (const QJsonValue& entry : entries) {
                if (!entry.isObject()) {
                    setError(QStringLiteral("Элемент раздела ") + section + QStringLiteral(" должен быть объектом."));
                    return false;
                }
                const QJsonObject resource = entry.toObject();
                const bool hasUri = resource.contains(QStringLiteral("uri"));
                if (hasUri && !resource.value(QStringLiteral("uri")).isString()) {
                    setError(QStringLiteral("Некорректное поле uri в GLTF."));
                    return false;
                }
                const QString uri = resource.value(QStringLiteral("uri")).toString();
                if (hasUri &&
                    (uri.isEmpty() || !uri.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive) ||
                     !uri.contains(QLatin1Char(',')))) {
                    setError(QStringLiteral("Этот GLTF ссылается на внешние или некорректные ресурсы. Упакуйте модель в GLB или встроите ресурсы в data: URI."));
                    return false;
                }

                if (section == QStringLiteral("buffers")) {
                    const QJsonValue byteLength = resource.value(QStringLiteral("byteLength"));
                    if (!hasUri || !byteLength.isDouble() ||
                        !std::isfinite(byteLength.toDouble()) ||
                        byteLength.toDouble() < 1 ||
                        std::floor(byteLength.toDouble()) != byteLength.toDouble()) {
                        setError(QStringLiteral("Каждый buffer в отдельном GLTF должен иметь встроенный data: URI и положительный byteLength."));
                        return false;
                    }
                } else {
                    const bool hasBufferView = resource.contains(QStringLiteral("bufferView"));
                    if (hasUri && hasBufferView) {
                        setError(QStringLiteral("Изображение GLTF не может одновременно содержать uri и bufferView."));
                        return false;
                    }
                    if (hasBufferView) {
                        const QJsonValue bufferView = resource.value(QStringLiteral("bufferView"));
                        const QJsonValue mimeType = resource.value(QStringLiteral("mimeType"));
                        if (!bufferView.isDouble() || !std::isfinite(bufferView.toDouble()) ||
                            bufferView.toDouble() < 0 ||
                            std::floor(bufferView.toDouble()) != bufferView.toDouble() ||
                            !mimeType.isString() || !mimeType.toString().startsWith(QStringLiteral("image/"))) {
                            setError(QStringLiteral("Изображение GLTF с bufferView должно иметь корректные bufferView и mimeType."));
                            return false;
                        }
                    } else if (!hasUri) {
                        setError(QStringLiteral("Изображение GLTF должно содержать встроенный data: URI или bufferView."));
                        return false;
                    }
                }
            }
        }

        // Validate the indirection used by embedded images:
        // images[].bufferView -> bufferViews[].buffer -> buffers[].
        const QJsonValue bufferViewsValue = root.value(QStringLiteral("bufferViews"));
        const QJsonArray buffers = root.value(QStringLiteral("buffers")).toArray();
        const bool hasBufferViews = !bufferViewsValue.isUndefined();
        if (hasBufferViews && !bufferViewsValue.isArray()) {
            setError(QStringLiteral("Раздел bufferViews в GLTF должен быть массивом."));
            return false;
        }
        const QJsonArray bufferViews = bufferViewsValue.toArray();
        const auto isNonNegativeInteger = [](const QJsonValue& value) {
            return value.isDouble() && std::isfinite(value.toDouble()) &&
                   value.toDouble() >= 0 &&
                   std::floor(value.toDouble()) == value.toDouble();
        };
        const auto isPositiveInteger = [](const QJsonValue& value) {
            return value.isDouble() && std::isfinite(value.toDouble()) &&
                   value.toDouble() > 0 &&
                   std::floor(value.toDouble()) == value.toDouble();
        };

        for (const QJsonValue& viewValue : bufferViews) {
            if (!viewValue.isObject()) {
                setError(QStringLiteral("Каждый bufferView в GLTF должен быть объектом."));
                return false;
            }
            const QJsonObject view = viewValue.toObject();
            const QJsonValue bufferIndex = view.value(QStringLiteral("buffer"));
            const QJsonValue byteLength = view.value(QStringLiteral("byteLength"));
            const QJsonValue byteOffset = view.value(QStringLiteral("byteOffset"));
            if (!isNonNegativeInteger(bufferIndex) ||
                bufferIndex.toDouble() >= buffers.size() ||
                !isPositiveInteger(byteLength) ||
                (!byteOffset.isUndefined() && !isNonNegativeInteger(byteOffset))) {
                setError(QStringLiteral("bufferView содержит недопустимую ссылку на buffer или некорректные границы данных."));
                return false;
            }
        }

        const QJsonArray images = root.value(QStringLiteral("images")).toArray();
        for (const QJsonValue& imageValue : images) {
            if (!imageValue.isObject())
                continue; // The object-shape check above already reports this.
            const QJsonObject image = imageValue.toObject();
            if (!image.contains(QStringLiteral("bufferView")))
                continue;
            const QJsonValue index = image.value(QStringLiteral("bufferView"));
            if (!hasBufferViews || !isNonNegativeInteger(index) ||
                index.toDouble() >= bufferViews.size()) {
                setError(QStringLiteral("Изображение GLTF ссылается на отсутствующий bufferView."));
                return false;
            }
        }
    }

    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (appData.isEmpty()) {
        setError(QStringLiteral("Не удалось определить приватный каталог приложения."));
        return false;
    }
    const QString modelDirectory = QDir(appData).filePath(QStringLiteral("avatar_models"));
    if (!QDir().mkpath(modelDirectory)) {
        setError(QStringLiteral("Не удалось создать каталог для 3D-модели."));
        return false;
    }

    const QString destinationPath = QDir(modelDirectory).filePath(
        QStringLiteral("assistant_avatar.") + suffix);
    QSaveFile destination(destinationPath);
    if (!destination.open(QIODevice::WriteOnly)) {
        setError(QStringLiteral("Не удалось создать локальную копию модели: ") + destination.errorString());
        return false;
    }

    QByteArray buffer;
    buffer.resize(1024 * 1024);
    qint64 totalWritten = 0;
    while (!source.atEnd()) {
        const qint64 bytesRead = source.read(buffer.data(), buffer.size());
        if (bytesRead <= 0) {
            destination.cancelWriting();
            setError(QStringLiteral("Ошибка чтения выбранной модели: ") + source.errorString());
            return false;
        }
        const qint64 bytesWritten = destination.write(buffer.constData(), bytesRead);
        if (bytesWritten != bytesRead) {
            destination.cancelWriting();
            setError(QStringLiteral("Ошибка копирования модели: ") + destination.errorString());
            return false;
        }
        totalWritten += bytesWritten;
        if (totalWritten > maximumModelBytes) {
            destination.cancelWriting();
            setError(QStringLiteral("Модель превышает допустимый размер 512 МБ."));
            return false;
        }
    }

    if (totalWritten == 0) {
        destination.cancelWriting();
        setError(QStringLiteral("Выбранный файл пуст."));
        return false;
    }

    if (expectedGlbBytes != 0 && totalWritten != expectedGlbBytes) {
        destination.cancelWriting();
        setError(QStringLiteral("Фактическая длина GLB не совпадает с заголовком."));
        return false;
    }

    if (!destination.commit()) {
        setError(QStringLiteral("Не удалось завершить копирование модели: ") + destination.errorString());
        return false;
    }

    avatarModelUrl_ = QUrl::fromLocalFile(destinationPath);
    setError({});
    emit profileChanged();
    return true;
}

bool ProfileController::saveProfile() {
    QString reason;
    if (!validate(&reason)) { setError(reason); return false; }

    const QString path = QString::fromStdString(configPath_.string());
    QFile input(path);
    QStringList lines;
    if (input.exists()) {
        if (!input.open(QIODevice::ReadOnly | QIODevice::Text)) {
            setError(QStringLiteral("Не удалось прочитать конфигурацию: ") + input.errorString()); return false;
        }
        QTextStream in(&input);
        while (!in.atEnd()) lines.append(in.readLine());
        input.close();
    }

    const QMap<QString, QString> updates{
        {"assistant.name", assistantName_.trimmed()}, {"assistant.language", language_},
        {"assistant.avatar_gender", avatarGender_}, {"assistant.avatar_style", avatarStyle_},
        {"assistant.avatar_portrait", avatarPortrait_},
        {"assistant.avatar_model_url", avatarModelUrl_.toString(QUrl::FullyEncoded)},
        {"assistant.voice_id", voiceId_}, {"assistant.voice_style", voiceStyle_},
        {"assistant.communication_style", communicationStyle_},
        {"assistant.speech_enabled", speechEnabled_ ? "true" : "false"},
        {"assistant.setup_completed", "true"}
    };
    QSet<QString> written;
    const QRegularExpression keyPattern(QStringLiteral(R"(^\s*([^#;=]+?)\s*=)"));
    for (QString& line : lines) {
        const auto match = keyPattern.match(line);
        if (!match.hasMatch()) continue;
        const QString key = match.captured(1).trimmed();
        if (updates.contains(key)) {
            line = key + QStringLiteral(" = ") + updates.value(key);
            written.insert(key);
        }
    }
    if (!lines.isEmpty() && !lines.last().isEmpty()) lines.append(QString());
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        if (!written.contains(it.key())) lines.append(it.key() + QStringLiteral(" = ") + it.value());
    }

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(QStringLiteral("Не удалось создать каталог конфигурации.")); return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(QStringLiteral("Не удалось сохранить конфигурацию: ") + output.errorString()); return false;
    }
    QTextStream out(&output);
    for (const QString& line : lines) out << line << '\n';
    out.flush();
    if (out.status() != QTextStream::Ok) {
        output.cancelWriting();
        setError(QStringLiteral("Ошибка записи конфигурации.")); return false;
    }
    if (!output.commit()) {
        setError(QStringLiteral("Ошибка атомарного сохранения: ") + output.errorString()); return false;
    }
    firstRun_ = false;
    setError({});
    emit profileChanged();
    emit saved();
    return true;
}

void ProfileController::resetToDefaults() {
    assistantName_ = "AutoMind"; language_ = "ru-RU"; avatarGender_ = "female";
    avatarStyle_ = "realistic-3d"; avatarPortrait_ = "classic"; avatarModelUrl_.clear();
    voiceId_ = "ru-RU-female-1"; voiceStyle_ = "calm";
    communicationStyle_ = "technical"; speechEnabled_ = true;
    emit profileChanged();
}

void ProfileController::setError(QString message) {
    if (lastError_ == message) return;
    lastError_ = std::move(message); emit errorChanged();
}

#define PROFILE_GETSET(Type, Getter, Setter, member) \
Type ProfileController::Getter() const { return member; } \
void ProfileController::Setter(const Type& value) { if (member == value) return; member = value; emit profileChanged(); }
PROFILE_GETSET(QString, assistantName, setAssistantName, assistantName_)
PROFILE_GETSET(QString, language, setLanguage, language_)
PROFILE_GETSET(QString, avatarGender, setAvatarGender, avatarGender_)
PROFILE_GETSET(QString, avatarStyle, setAvatarStyle, avatarStyle_)
PROFILE_GETSET(QString, avatarPortrait, setAvatarPortrait, avatarPortrait_)
PROFILE_GETSET(QString, voiceId, setVoiceId, voiceId_)
PROFILE_GETSET(QString, voiceStyle, setVoiceStyle, voiceStyle_)
PROFILE_GETSET(QString, communicationStyle, setCommunicationStyle, communicationStyle_)
#undef PROFILE_GETSET
QUrl ProfileController::avatarModelUrl() const { return avatarModelUrl_; }
void ProfileController::setAvatarModelUrl(const QUrl& value) {
    if (avatarModelUrl_ == value) return;
    avatarModelUrl_ = value;
    emit profileChanged();
}
bool ProfileController::speechEnabled() const { return speechEnabled_; }
void ProfileController::setSpeechEnabled(bool value) { if (speechEnabled_ == value) return; speechEnabled_ = value; emit profileChanged(); }
bool ProfileController::firstRun() const { return firstRun_; }
QString ProfileController::configPath() const { return QString::fromStdString(configPath_.string()); }
QString ProfileController::lastError() const { return lastError_; }
