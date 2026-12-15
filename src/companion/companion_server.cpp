#include "companion_server.hpp"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace automind::companion {

CompanionServer::CompanionServer(QObject* parent)
    : QObject(parent),
      server_(QStringLiteral("AutoMindAI Companion"),
              QWebSocketServer::NonSecureMode, this) {
    connect(&server_, &QWebSocketServer::newConnection,
            this, &CompanionServer::acceptConnections);
}

CompanionServer::~CompanionServer() { stop(); }

bool CompanionServer::start(const QString& sessionId, const QString& token,
                            QString* error) {
    stop();
    if (sessionId.isEmpty() || sessionId.size() > 128 || token.size() < 32) {
        if (error) *error = QStringLiteral("Invalid companion session or token");
        return false;
    }
    sessionId_ = sessionId;
    token_ = token.toUtf8();
    lastSequence_ = 0;
    authenticated_ = false;
    if (!server_.listen(QHostAddress::LocalHost, 0)) {
        if (error) *error = server_.errorString();
        token_.clear();
        return false;
    }
    if (error) error->clear();
    return true;
}

void CompanionServer::stop() {
    // Clear the guarded member before closing: close() may synchronously emit
    // disconnected(), whose handler also clears socket_. Keeping a local
    // pointer avoids dereferencing a null QPointer after that re-entrant signal.
    QWebSocket* socket = socket_.data();
    socket_.clear();
    if (socket) {
        disconnect(socket, nullptr, this, nullptr);
        socket->close(QWebSocketProtocol::CloseCodeGoingAway,
                      QStringLiteral("Host shutdown"));
        socket->deleteLater();
    }
    server_.close();
    token_.clear();
    sessionId_.clear();
    authenticated_ = false;
    lastSequence_ = 0;
}

quint16 CompanionServer::port() const { return server_.serverPort(); }
bool CompanionServer::isAuthenticated() const { return authenticated_; }

bool CompanionServer::send(const Message& message, QString* error) {
    if (!socket_ || !authenticated_) {
        if (error) *error = QStringLiteral("Companion is not authenticated");
        return false;
    }
    if (message.session_id != sessionId_) {
        if (error) *error = QStringLiteral("Outgoing message session mismatch");
        return false;
    }
    const QByteArray bytes = encode(message, error);
    if (bytes.isEmpty()) return false;
    socket_->sendTextMessage(QString::fromUtf8(bytes));
    return true;
}

void CompanionServer::acceptConnections() {
    while (server_.hasPendingConnections()) {
        QWebSocket* candidate = server_.nextPendingConnection();
        if (!candidate) continue;
        if (!candidate->peerAddress().isLoopback() || socket_) {
            candidate->close(QWebSocketProtocol::CloseCodePolicyViolated,
                             QStringLiteral("Loopback peer only; one client allowed"));
            candidate->deleteLater();
            continue;
        }
        socket_ = candidate;
        connect(candidate, &QWebSocket::textMessageReceived,
                this, &CompanionServer::handleTextMessage);
        connect(candidate, &QWebSocket::disconnected, this, [this, candidate] {
            if (socket_ == candidate) {
                socket_.clear();
                authenticated_ = false;
                emit connectionClosed();
            }
            candidate->deleteLater();
        });
        connect(candidate, &QWebSocket::binaryMessageReceived, this,
                [this](const QByteArray&) {
                    rejectClient(QStringLiteral("Binary WebSocket messages are not supported"));
                });
    }
}

void CompanionServer::handleTextMessage(const QString& text) {
    if (text.toUtf8().size() > kMaxMessageBytes) {
        rejectClient(QStringLiteral("Message exceeds 64 KiB limit"));
        return;
    }
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(text.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        rejectClient(QStringLiteral("Invalid JSON object"));
        return;
    }
    const auto object = document.object();

    if (!authenticated_) {
        const auto suppliedType = object.value(QStringLiteral("type"));
        const auto suppliedToken = object.value(QStringLiteral("token"));
        if (suppliedType.toString() != QStringLiteral("auth") ||
            !suppliedToken.isString() ||
            suppliedToken.toString().toUtf8() != token_) {
            rejectClient(QStringLiteral("Companion authentication failed"));
            return;
        }
        authenticated_ = true;
        // Explicit acknowledgement lets the companion distinguish successful
        // token validation from a merely established WebSocket connection.
        QJsonObject acknowledgement;
        acknowledgement.insert(QStringLiteral("type"), QStringLiteral("auth.accepted"));
        acknowledgement.insert(QStringLiteral("session_id"), sessionId_);
        socket_->sendTextMessage(QString::fromUtf8(
            QJsonDocument(acknowledgement).toJson(QJsonDocument::Compact)));
        // Keep the ephemeral token for the lifetime of this server so the same
        // companion can re-authenticate after a transient transport disconnect.
        emit authenticated();
        return;
    }

    const auto decoded = decode(text.toUtf8());
    if (!decoded.success) {
        rejectClient(decoded.error);
        return;
    }
    const auto& message = decoded.message;
    if (message.session_id != sessionId_ || message.sequence <= lastSequence_) {
        rejectClient(QStringLiteral("Session mismatch or non-increasing sequence"));
        return;
    }
    if (message.type != QStringLiteral("companion.ready") &&
        message.type != QStringLiteral("companion.health") &&
        message.type != QStringLiteral("companion.error") &&
        message.type != QStringLiteral("companion.closed")) {
        rejectClient(QStringLiteral("Event is not permitted in companion-to-host direction"));
        return;
    }
    lastSequence_ = message.sequence;
    emit messageReceived(message);
}

void CompanionServer::rejectClient(const QString& reason) {
    emit protocolError(reason);
    if (socket_) {
        socket_->close(QWebSocketProtocol::CloseCodePolicyViolated, reason);
    }
}

} // namespace automind::companion
