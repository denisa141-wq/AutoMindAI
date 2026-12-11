#include "ai/qt_http_transport.hpp"

#include <QByteArray>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkProxy>
#include <QTimer>
#include <QThread>
#include <QUrl>
#include <limits>

namespace automind::ai {
namespace {
constexpr qsizetype kMaxResponseBytes = 4 * 1024 * 1024;

HttpResponse failure(const char* message) {
    return {0, {}, message};
}
} // namespace

HttpResponse QtHttpTransport::post(const HttpRequest& request) {
    return post_cancellable(request, {});
}

HttpResponse QtHttpTransport::post_cancellable(const HttpRequest& request, std::stop_token cancellation) {
    if (cancellation.stop_requested() || QThread::currentThread()->isInterruptionRequested()) {
        return failure("AI request cancelled during application shutdown");
    }
    const QUrl url(QString::fromUtf8(request.url.data(),
                                     static_cast<qsizetype>(request.url.size())));
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    const bool secure_remote = scheme == QStringLiteral("https");
    const bool local_http = scheme == QStringLiteral("http") &&
        (host == QStringLiteral("127.0.0.1") ||
         host == QStringLiteral("localhost") ||
         host == QStringLiteral("::1"));
    if (!url.isValid() || (!secure_remote && !local_http) ||
        host.isEmpty() || !url.userInfo().isEmpty() ||
        !url.fragment().isEmpty()) {
        return failure("Transport permits HTTPS endpoints or HTTP on loopback only");
    }
    if (request.timeout.count() <= 0 ||
        request.timeout.count() > std::numeric_limits<int>::max()) {
        return failure("AI request timeout is outside supported limits");
    }

    QNetworkAccessManager manager;
    if (local_http) manager.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest network_request(url);
    network_request.setHeader(QNetworkRequest::ContentTypeHeader,
                              QStringLiteral("application/json"));
    network_request.setRawHeader("Accept", "application/json");
    network_request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                 QNetworkRequest::ManualRedirectPolicy);

    for (const auto& header : request.headers) {
        const QByteArray name(header.first.data(),
                              static_cast<qsizetype>(header.first.size()));
        const QByteArray value(header.second.data(),
                               static_cast<qsizetype>(header.second.size()));
        if (name.isEmpty() || name.contains('\r') || name.contains('\n') ||
            value.contains('\r') || value.contains('\n')) {
            return failure("AI request contains an invalid header");
        }
        network_request.setRawHeader(name, value);
    }

    const QByteArray payload(request.body.data(),
                             static_cast<qsizetype>(request.body.size()));
    QNetworkReply* reply = manager.post(network_request, payload);
    if (!reply) return failure("AI request could not be started");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QByteArray response_body;
    bool response_too_large = false;
    bool timed_out = false;
    bool interrupted = false;

    QObject::connect(reply, &QIODevice::readyRead, &loop, [&]() {
        const QByteArray chunk = reply->readAll();
        if (chunk.size() > kMaxResponseBytes - response_body.size()) {
            response_too_large = true;
            reply->abort();
            return;
        }
        response_body.append(chunk);
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
        timed_out = true;
        reply->abort();
        loop.quit();
    });

    // QThread::requestInterruption() is cooperative. Poll it on the request's
    // own event loop so shutdown can abort a blocking network operation.
    QTimer interruption_poll;
    interruption_poll.setInterval(25);
    QObject::connect(&interruption_poll, &QTimer::timeout, &loop, [&]() {
        if (cancellation.stop_requested() || QThread::currentThread()->isInterruptionRequested()) {
            interrupted = true;
            reply->abort();
            loop.quit();
        }
    });

    timeout.start(static_cast<int>(request.timeout.count()));
    interruption_poll.start();
    if (cancellation.stop_requested() || QThread::currentThread()->isInterruptionRequested()) {
        interrupted = true;
        reply->abort();
    }
    if (!reply->isFinished() && !interrupted) loop.exec();
    timeout.stop();
    interruption_poll.stop();

    if (!response_too_large) {
        const QByteArray tail = reply->readAll();
        if (tail.size() > kMaxResponseBytes - response_body.size()) {
            response_too_large = true;
        } else {
            response_body.append(tail);
        }
    }

    const auto network_error = reply->error();
    const QVariant status_attribute =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const long status = status_attribute.isValid()
        ? status_attribute.toLongLong() : 0L;
    reply->deleteLater();

    if (response_too_large) return failure("AI response exceeds the 4 MiB safety limit");
    if (interrupted) return failure("AI request cancelled during application shutdown");
    if (timed_out) return failure("AI request timed out");
    // Qt reports HTTP 4xx/5xx responses through QNetworkReply::error()
    // as well as providing the HTTP status and response body. Preserve those
    // responses so the provider can surface the server's structured error.
    // A missing HTTP status still indicates a transport/TLS failure.
    if (network_error != QNetworkReply::NoError && status == 0L) {
        return failure("AI request failed (network or TLS error)");
    }

    return {status,
            std::string(response_body.constData(),
                        static_cast<std::size_t>(response_body.size())),
            {}};
}

} // namespace automind::ai
