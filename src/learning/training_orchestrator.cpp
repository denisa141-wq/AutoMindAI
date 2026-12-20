#include "learning/training_orchestrator.hpp"

#include <QDir>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include <cmath>

namespace automind::learning {
namespace {
constexpr int kRequestTimeoutMs = 30000;
constexpr int kPollIntervalMs = 3000;

void setError(QString* target, const QString& value) {
    if (target) *target = value;
}
}

TrainingOrchestrator::TrainingOrchestrator(QObject* parent)
    : QObject(parent), network_(new QNetworkAccessManager(this)) {}

TrainingOrchestrator::~TrainingOrchestrator() {
    for (auto* timer : timers_) {
        if (timer) timer->stop();
    }
    for (auto* reply : activeReplies_) {
        if (reply) {
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
        }
    }
}

bool TrainingOrchestrator::isAllowedGatewayUrl(const QString& value) {
    const QUrl url(value, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QStringLiteral("http") ||
        url.userInfo().size() != 0 || !url.query().isEmpty() ||
        !url.fragment().isEmpty() ||
        (url.path().isEmpty() == false && url.path() != QStringLiteral("/"))) {
        return false;
    }
    QHostAddress address;
    if (!address.setAddress(url.host())) {
        if (url.host().compare(QStringLiteral("localhost"), Qt::CaseInsensitive) != 0)
            return false;
        return url.port(-1) == -1 || (url.port() >= 1 && url.port() <= 65535);
    }
    return address.isLoopback() &&
           (url.port(-1) == -1 || (url.port() >= 1 && url.port() <= 65535));
}

bool TrainingOrchestrator::setGatewayUrl(const QString& url) {
    if (!isAllowedGatewayUrl(url)) {
        gatewayUrl_.clear();
        return false;
    }
    gatewayUrl_ = QUrl(url, QUrl::StrictMode).toString(QUrl::FullyEncoded);
    if (gatewayUrl_.endsWith(QLatin1Char('/'))) gatewayUrl_.chop(1);
    return true;
}

bool TrainingOrchestrator::setApiKey(const QString& key) {
    const QString normalized = key.trimmed();
    if (!normalized.isEmpty() && normalized.size() < 32) {
        apiKey_.clear();
        return false;
    }
    apiKey_ = normalized;
    return true;
}

QString TrainingOrchestrator::gatewayUrl() const { return gatewayUrl_; }

bool TrainingOrchestrator::validateRequest(const TrainingRequest& request,
                                            QString* error) {
    if (request.mode != QStringLiteral("sft") && request.mode != QStringLiteral("dpo")) {
        setError(error, QStringLiteral("mode must be sft or dpo"));
        return false;
    }
    if (request.datasetPath.trimmed().isEmpty() ||
        !QDir::isAbsolutePath(request.datasetPath) ||
        request.datasetPath.size() > 4096 ||
        request.datasetPath.contains(QChar::Null) ||
        request.datasetPath.contains(QLatin1Char('\\n')) ||
        request.datasetPath.contains(QLatin1Char('\\r'))) {
        setError(error, QStringLiteral("datasetPath must be an absolute path of at most 4096 characters"));
        return false;
    }
    static const QRegularExpression modelPattern(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*/[A-Za-z0-9][A-Za-z0-9._-]*$"));
    if (!modelPattern.match(request.baseModel).hasMatch() &&
        !QDir::isAbsolutePath(request.baseModel)) {
        setError(error, QStringLiteral("baseModel must be an allowlisted model ID or absolute local path"));
        return false;
    }
    if (request.epochs < 1 || request.epochs > 10 ||
        request.loraRank < 1 || request.loraRank > 256 ||
        !std::isfinite(request.learningRate) ||
        request.learningRate <= 0.0 || request.learningRate > 0.01) {
        setError(error, QStringLiteral("training parameters are outside permitted limits"));
        return false;
    }
    if (error) error->clear();
    return true;
}

bool TrainingOrchestrator::isValidCandidateVersion(const QString& version) {
    static const QRegularExpression pattern(
        QStringLiteral("^v[0-9]{8}_[0-9]{6}_[a-f0-9]{8}$"));
    return pattern.match(version).hasMatch();
}

void TrainingOrchestrator::startTraining(const TrainingRequest& request) {
    QString validationError;
    if (gatewayUrl_.isEmpty() || !isAllowedGatewayUrl(gatewayUrl_)) {
        emit jobFailed({}, QStringLiteral("Training Gateway URL is invalid or not loopback"));
        return;
    }
    if (!validateRequest(request, &validationError)) {
        emit jobFailed({}, validationError);
        return;
    }

    QNetworkRequest networkRequest(QUrl(gatewayUrl_ + QStringLiteral("/train")));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader,
                             QStringLiteral("application/json"));
    networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                QNetworkRequest::ManualRedirectPolicy);
    if (!apiKey_.isEmpty())
        networkRequest.setRawHeader("X-API-Key", apiKey_.toUtf8());

    const QJsonObject body{
        {QStringLiteral("mode"), request.mode},
        {QStringLiteral("dataset_path"), request.datasetPath},
        {QStringLiteral("base_model"), request.baseModel},
        {QStringLiteral("use_qlora"), request.useQLoRA},
        {QStringLiteral("epochs"), request.epochs},
        {QStringLiteral("lr"), request.learningRate},
        {QStringLiteral("lora_r"), request.loraRank}
    };
    auto* reply = network_->post(networkRequest,
        QJsonDocument(body).toJson(QJsonDocument::Compact));
    activeReplies_.insert(reply);
    auto* timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    timeout->start(kRequestTimeoutMs);
    connect(reply, &QNetworkReply::finished, this, [this, reply, timeout]() {
        timeout->stop();
        activeReplies_.remove(reply);
        const QByteArray bytes = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            emit jobFailed({}, errorText);
            return;
        }
        QJsonParseError parseError{};
        const auto document = QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            emit jobFailed({}, QStringLiteral("Training Gateway returned invalid JSON"));
            return;
        }
        const QJsonObject object = document.object();
        const QString jobId = object.value(QStringLiteral("job_id")).toString();
        static const QRegularExpression idPattern(QStringLiteral("^[a-f0-9]{16}$"));
        if (!idPattern.match(jobId).hasMatch()) {
            emit jobFailed({}, object.value(QStringLiteral("detail")).toString(
                QStringLiteral("Training Gateway response has an invalid job_id")));
            return;
        }
        emit jobQueued(jobId);
        auto* timer = new QTimer(this);
        timers_.insert(jobId, timer);
        connect(timer, &QTimer::timeout, this,
                [this, jobId]() { pollJobStatus(jobId); });
        timer->start(kPollIntervalMs);
        pollJobStatus(jobId);
    });
}

void TrainingOrchestrator::stopPolling(const QString& jobId) {
    if (auto* timer = timers_.take(jobId)) {
        timer->stop();
        timer->deleteLater();
    }
    polling_.remove(jobId);
}

void TrainingOrchestrator::failReply(QNetworkReply* reply, const QString& context,
                                      const QString& jobId) {
    const QString reason = context + QStringLiteral(": ") + reply->errorString();
    activeReplies_.remove(reply);
    reply->deleteLater();
    if (jobId.isEmpty()) emit jobFailed({}, reason);
    else {
        stopPolling(jobId);
        emit jobFailed(jobId, reason);
    }
}

void TrainingOrchestrator::pollJobStatus(const QString& jobId) {
    if (polling_.contains(jobId)) return;
    polling_.insert(jobId);
    QNetworkRequest request(QUrl(gatewayUrl_ + QStringLiteral("/jobs/") + jobId));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    if (!apiKey_.isEmpty()) request.setRawHeader("X-API-Key", apiKey_.toUtf8());
    auto* reply = network_->get(request);
    activeReplies_.insert(reply);
    auto* timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    timeout->start(kRequestTimeoutMs);
    connect(reply, &QNetworkReply::finished, this, [this, reply, timeout, jobId]() {
        timeout->stop();
        activeReplies_.remove(reply);
        polling_.remove(jobId);
        const QByteArray bytes = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            stopPolling(jobId);
            emit jobFailed(jobId, errorText);
            return;
        }
        QJsonParseError parseError{};
        const auto document = QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            stopPolling(jobId);
            emit jobFailed(jobId, QStringLiteral("Training Gateway returned invalid job JSON"));
            return;
        }
        const QJsonObject object = document.object();
        const QString status = object.value(QStringLiteral("status")).toString();
        const int progress = qBound(0, object.value(QStringLiteral("progress")).toInt(0), 100);
        emit jobProgress(jobId, status, progress);
        if (status == QStringLiteral("done") || status == QStringLiteral("completed")) {
            const QString version = object.value(QStringLiteral("version")).toString();
            stopPolling(jobId);
            if (!isValidCandidateVersion(version)) {
                emit jobFailed(jobId, QStringLiteral("Training Gateway returned an invalid candidate version"));
                return;
            }
            emit jobFinished(jobId, version);
        } else if (status == QStringLiteral("failed") ||
                   status == QStringLiteral("cancelled")) {
            const QString reason = object.value(QStringLiteral("error")).toString(
                QStringLiteral("Training job did not complete"));
            stopPolling(jobId);
            emit jobFailed(jobId, reason);
        } else if (status != QStringLiteral("queued") &&
                   status != QStringLiteral("running")) {
            stopPolling(jobId);
            emit jobFailed(jobId, QStringLiteral("Training Gateway returned an unknown job status"));
        }
    });
}

} // namespace automind::learning
