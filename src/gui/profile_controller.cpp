#include "profile_controller.hpp"

#include <QSaveFile>
#include <QTextStream>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <array>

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
    if (!oneOf(voiceStyle_, {"calm", "neutral", "energetic", "soft"})) {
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
    avatarStyle_ = "realistic-3d"; avatarModelUrl_.clear();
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
