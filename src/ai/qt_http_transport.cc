#include "ai/qt_http_transport.hpp"

#include <QByteArray>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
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
    const QUrl url(QString::fromUtf8(request.url.data(),
                                     static_cast<qsizetype>(request.url.size())));
    if (!url.isValid() || url.scheme().compare(QStringLiteral("https"),
                                               Qt::CaseInsensitive) != 0 ||
        url.host().isEmpty() || !url.userInfo().isEmpty() ||
        !url.fragment().isEmpty()) {
        return failure("HTTPS transport requires a valid HTTPS URL without user info or fragment");
    }
    if (request.timeout.count() <= 0 ||
        request.timeout.count() > std::numeric_limits<int>::max()) {
        return failure("HTTPS request timeout is outside supported limits");
    }

    QNetworkAccessManager manager;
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
            return failure("HTTPS request contains an invalid header");
        }
        network_request.setRawHeader(name, value);
    }

    const QByteArray payload(request.body.data(),
                             static_cast<qsizetype>(request.body.size()));
    QNetworkReply* reply = manager.post(network_request, payload);
    if (!reply) return failure("HTTPS request could not be started");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QByteArray response_body;
    bool response_too_large = false;
    bool timed_out = false;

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

    timeout.start(static_cast<int>(request.timeout.count()));
    if (!reply->isFinished()) loop.exec();
    timeout.stop();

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

    if (response_too_large) return failure("HTTPS response exceeds the 4 MiB safety limit");
    if (timed_out) return failure("HTTPS request timed out");
    // Qt reports HTTP 4xx/5xx responses through QNetworkReply::error()
    // as well as providing the HTTP status and response body. Preserve those
    // responses so the provider can surface the server's structured error.
    // A missing HTTP status still indicates a transport/TLS failure.
    if (network_error != QNetworkReply::NoError && status == 0L) {
        return failure("HTTPS request failed (network or TLS error)");
    }

    return {status,
            std::string(response_body.constData(),
                        static_cast<std::size_t>(response_body.size())),
            {}};
}

} // namespace automind::ai
