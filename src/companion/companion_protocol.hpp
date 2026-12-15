#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QtGlobal>
#include <QString>

namespace automind::companion {

inline constexpr int kProtocolVersion = 1;
inline constexpr qsizetype kMaxMessageBytes = 64 * 1024;

struct Message {
    int protocol{kProtocolVersion};
    QString type;
    QString session_id;
    quint64 sequence{0};
    QJsonObject payload;
};

struct ValidationResult {
    bool success{false};
    QString error;
    Message message;
};

[[nodiscard]] QByteArray encode(const Message& message, QString* error = nullptr);
[[nodiscard]] ValidationResult decode(const QByteArray& bytes);

} // namespace automind::companion
