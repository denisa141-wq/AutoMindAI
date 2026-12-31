#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>

#include <filesystem>

class ProfileController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString assistantName READ assistantName WRITE setAssistantName NOTIFY profileChanged)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY profileChanged)
    Q_PROPERTY(QString avatarGender READ avatarGender WRITE setAvatarGender NOTIFY profileChanged)
    Q_PROPERTY(QString avatarStyle READ avatarStyle WRITE setAvatarStyle NOTIFY profileChanged)
    // UI portrait selection is intentionally separate from avatar rig/style and AI identity.
    Q_PROPERTY(QString avatarPortrait READ avatarPortrait WRITE setAvatarPortrait NOTIFY profileChanged)
    Q_PROPERTY(QUrl avatarModelUrl READ avatarModelUrl WRITE setAvatarModelUrl NOTIFY profileChanged)
    Q_PROPERTY(QString voiceId READ voiceId WRITE setVoiceId NOTIFY profileChanged)
    Q_PROPERTY(QString voiceStyle READ voiceStyle WRITE setVoiceStyle NOTIFY profileChanged)
    Q_PROPERTY(QString communicationStyle READ communicationStyle WRITE setCommunicationStyle NOTIFY profileChanged)
    Q_PROPERTY(bool speechEnabled READ speechEnabled WRITE setSpeechEnabled NOTIFY profileChanged)
    Q_PROPERTY(bool firstRun READ firstRun NOTIFY profileChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)

public:
    explicit ProfileController(std::filesystem::path configPath, QObject* parent = nullptr);

    QString assistantName() const; void setAssistantName(const QString& value);
    QString language() const; void setLanguage(const QString& value);
    QString avatarGender() const; void setAvatarGender(const QString& value);
    QString avatarStyle() const; void setAvatarStyle(const QString& value);
    QString avatarPortrait() const; void setAvatarPortrait(const QString& value);
    QUrl avatarModelUrl() const; void setAvatarModelUrl(const QUrl& value);
    QString voiceId() const; void setVoiceId(const QString& value);
    QString voiceStyle() const; void setVoiceStyle(const QString& value);
    QString communicationStyle() const; void setCommunicationStyle(const QString& value);
    bool speechEnabled() const; void setSpeechEnabled(bool value);
    bool firstRun() const;
    QString configPath() const;
    QString lastError() const;

    Q_INVOKABLE bool importAvatarModel(const QUrl& sourceUrl);
    Q_INVOKABLE bool saveProfile();
    Q_INVOKABLE void resetToDefaults();

signals:
    void profileChanged();
    void errorChanged();
    void saved();

private:
    bool load();
    bool validate(QString* reason) const;
    void setError(QString message);

    std::filesystem::path configPath_;
    QString settingsPath_;
    QString assistantName_{QStringLiteral("AutoMind")};
    QString language_{QStringLiteral("ru-RU")};
    QString avatarGender_{QStringLiteral("female")};
    QString avatarStyle_{QStringLiteral("realistic-3d")};
    QString avatarPortrait_{QStringLiteral("classic")};
    QUrl avatarModelUrl_;
    QString voiceId_{QStringLiteral("ru-RU-female-1")};
    QString voiceStyle_{QStringLiteral("calm")};
    QString communicationStyle_{QStringLiteral("technical")};
    bool speechEnabled_{true};
    bool firstRun_{true};
    QString lastError_;
};
