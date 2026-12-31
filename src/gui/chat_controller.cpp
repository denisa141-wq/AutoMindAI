#include "chat_controller.hpp"

#include "ai/conversation_engine.hpp"
#include "ai/diagnostics_agent.hpp"
#include "ai/local_knowledge_store.hpp"
#include "ai/memory_candidate_extractor.hpp"
#include "ai/memory_reconciler.hpp"
#include "ai/hybrid_model_provider.hpp"
#include "ai/openai_compatible_provider.hpp"
#include "ai/anthropic_provider.hpp"
#include "ai/onnxruntime_genai_provider.hpp"
#include "ai/local_model_catalog.hpp"
#include "runtime/inference_advisor.hpp"
#include "runtime/resource_task_scheduler.hpp"
#include "runtime/platform_hardware.hpp"
#include "ai/qt_http_transport.hpp"
#include "ai/openai_compatible_embedding_provider.hpp"
#include "ai/knowledge_retrieval_pipeline.hpp"
#include "ai/persistent_vector_index.hpp"
#include "ai/knowledge_graph.hpp"
#include "ai/source_provenance.hpp"
#include "learning/apsds_job_bridge.hpp"
#include "learning/apsds_planner.hpp"

#include <QDir>
#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <QStringList>
#include <QUuid>
#include <QDateTime>
#include <QPointer>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QEvent>

#include <filesystem>
#include <exception>
#include <chrono>
#include <stop_token>
#include <limits>
#include <algorithm>
#include <utility>
#include <vector>
#include <optional>
#include <unordered_set>

namespace {
constexpr qsizetype kMaxHistoryFileBytes = 8 * 1024 * 1024;
constexpr int kMaxHistoryMessages = 40;
constexpr int kMaxMessageCharacters = 1024 * 1024;
constexpr qint64 kMaxKnowledgeEvidenceBytes = 64LL * 1024LL * 1024LL;
constexpr const char* kKnowledgeIndexStepId = "rebuild-semantic-knowledge-index";
constexpr const char* kKnowledgeEvidencePrefix = "local-knowledge-index-snapshot-sha256:";

std::optional<std::string> knowledge_snapshot_sha256(
    const std::vector<automind::ai::KnowledgeRecord>& records,
    const std::string& embeddingProviderId) {
    if (records.size() > 100000U || embeddingProviderId.empty()) return std::nullopt;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    std::size_t totalBytes = 0U;
    const auto addField = [&](const std::string& value) {
        if (value.size() > static_cast<std::size_t>(kMaxKnowledgeEvidenceBytes) - totalBytes)
            return false;
        totalBytes += value.size();
        const QByteArray length = QByteArray::number(
            static_cast<qulonglong>(value.size()));
        digest.addData(length);
        digest.addData(":", 1);
        digest.addData(value.data(), static_cast<qsizetype>(value.size()));
        digest.addData("\n", 1);
        return true;
    };
    if (!addField(embeddingProviderId)) return std::nullopt;
    for (const auto& record : records) {
        if (!addField(std::to_string(static_cast<int>(record.kind))) ||
            !addField(record.id) || !addField(record.title) ||
            !addField(record.content) || !addField(record.source) ||
            !addField(record.created_utc) ||
            !addField(std::to_string(record.tags.size()))) return std::nullopt;
        for (const auto& tag : record.tags) {
            if (!addField(tag)) return std::nullopt;
        }
    }
    return digest.result().toHex().toStdString();
}

std::optional<std::string> knowledge_evidence_digest(
    const automind::learning::apsds::Goal& goal) {
    const std::string prefix{kKnowledgeEvidencePrefix};
    for (const auto& evidence : goal.proposal.evidence) {
        if (evidence.source.rfind(prefix, 0U) == 0U) {
            const auto digest = evidence.source.substr(prefix.size());
            if (digest.size() == 64U) return digest;
        }
    }
    return std::nullopt;
}

} // namespace

ChatController::ChatController(QString configPath, QObject* parent)
    : QObject(parent), configPath_(std::move(configPath)) {
    // Keep CPU counter history across the controller lifetime. The first
    // sample only seeds the counters; later samples can calculate utilization.
    (void)hardwareMonitor_.sample();

    const QString appDataDirectory =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    historyPath_ = appDataDirectory.isEmpty()
        ? QString{}
        : QDir(appDataDirectory).filePath(QStringLiteral("data/chat_history.json"));
    const bool historyLoaded = loadHistory();

    QSettings settings(configPath_, QSettings::IniFormat);
    const auto environment = QProcessEnvironment::systemEnvironment();
    const bool devAgentEnabled = settings.value(
        QStringLiteral("devagent.enabled"), false).toBool();
    QString devAgentExecutable = environment.value(QStringLiteral("AUTOMINDAI_DEVAGENT_EXECUTABLE"));
    if (devAgentExecutable.trimmed().isEmpty())
        devAgentExecutable = settings.value(QStringLiteral("devagent.executable")).toString();
    QString devAgentSocket = environment.value(QStringLiteral("AUTOMINDAI_DEVAGENT_CONTROL_SOCKET"));
    if (devAgentSocket.trimmed().isEmpty())
        devAgentSocket = settings.value(QStringLiteral("devagent.control_socket")).toString();
    if (devAgentEnabled) {
        devAgentClient_ = std::make_unique<DevAgentControlClient>(
            devAgentExecutable, devAgentSocket, nullptr);
        devAgentStatus_ = devAgentClient_->configured()
            ? QStringLiteral("DevAgent настроен; соединение ещё не проверено.")
            : QStringLiteral("DevAgent включён, но executable или control socket не настроен.");
        connect(devAgentClient_.get(), &DevAgentControlClient::busyChanged,
                this, &ChatController::devAgentStateChanged);
        connect(devAgentClient_.get(), &DevAgentControlClient::operationFinished,
                this, [this](const QString& operation, bool success, const QString& output) {
                    devAgentStatus_ = output;
                    emit devAgentStateChanged();
                    emit devAgentOperationFinished(operation, success, output);
                });
    } else {
        devAgentStatus_ = QStringLiteral("DevAgent IPC отключён в конфигурации.");
    }
    const bool cloudFallbackDefault = settings.value(
        QStringLiteral("ai.allow_cloud_fallback"), false).toBool();

    const QString localProviderId = settings.value(
        QStringLiteral("ai.local_provider"), QStringLiteral("ollama")).toString().trimmed().toLower();
    automind::ai::OpenAICompatibleSettings localSettings;
    localSettings.base_url = settings.value(
        QStringLiteral("ai.local_base_url"),
        QStringLiteral("http://127.0.0.1:11434/v1")).toString().toStdString();
    localSettings.model = settings.value(
        QStringLiteral("ai.local_model"),
        QStringLiteral("qwen2.5:7b")).toString().toStdString();

    const QString cloudProviderId = settings.value(
        QStringLiteral("ai.cloud_provider"), QStringLiteral("openai-compatible"))
        .toString().trimmed().toLower();
    const bool useAnthropic = cloudProviderId == QStringLiteral("anthropic");
    const QString cloudApiKey = QProcessEnvironment::systemEnvironment().value(
        useAnthropic ? QStringLiteral("ANTHROPIC_API_KEY")
                     : QStringLiteral("AUTOMINDAI_API_KEY"));
    const QString cloudBaseUrl = settings.value(
        QStringLiteral("ai.cloud_base_url"),
        useAnthropic ? QStringLiteral("https://api.anthropic.com")
                     : QStringLiteral("https://api.openai.com/v1")).toString().trimmed();
    const QString cloudModel = settings.value(
        QStringLiteral("ai.cloud_model"),
        useAnthropic ? QStringLiteral("claude-sonnet-5")
                     : QStringLiteral("gpt-4o-mini")).toString().trimmed();
    automind::ai::OpenAICompatibleSettings cloudSettings;
    cloudSettings.base_url = cloudBaseUrl.toStdString();
    cloudSettings.model = cloudModel.toStdString();
    if (!useAnthropic) cloudSettings.api_key = cloudApiKey.toStdString();
    cloudProviderAvailable_ = (cloudProviderId == QStringLiteral("anthropic") ||
        cloudProviderId == QStringLiteral("openai-compatible")) &&
        !cloudApiKey.isEmpty() && !cloudBaseUrl.isEmpty() && !cloudModel.isEmpty();

    if (localProviderId != QStringLiteral("onnxruntime-genai") &&
        (localSettings.base_url.empty() || localSettings.model.empty())) {
        setStatus(QStringLiteral("Некорректные настройки Ollama: ai.local_base_url и ai.local_model обязательны."));
        return;
    }
    if (localProviderId != QStringLiteral("ollama") &&
        localProviderId != QStringLiteral("onnxruntime-genai")) {
        setStatus(QStringLiteral("Неизвестный локальный AI-провайдер: ") + localProviderId);
        return;
    }

    if (appDataDirectory.isEmpty()) {
        setStatus(QStringLiteral("Не удалось определить пользовательскую папку данных для памяти AutoMindAI."));
        return;
    }

    const QString configuredEvolutionState = QProcessEnvironment::systemEnvironment()
        .value(QStringLiteral("AUTOMINDAI_EVOLUTION_STATE_DIR")).trimmed();
    runtimeStateDirectory_ = configuredEvolutionState.isEmpty()
        ? QDir(QDir::homePath()).filePath(QStringLiteral(".automindai/evolution"))
        : QDir(configuredEvolutionState).absolutePath();
    if (QDir().mkpath(runtimeStateDirectory_) &&
        QFileInfo(runtimeStateDirectory_).isDir() &&
        !QFileInfo(runtimeStateDirectory_).isSymLink()) {
        backgroundJobStore_ = std::make_unique<automind::learning::BackgroundJobStore>(
            std::filesystem::path(QDir(runtimeStateDirectory_)
                .filePath(QStringLiteral("learning-jobs.state")).toStdString()));
        std::string backgroundStoreError;
        if (backgroundJobStore_->load(&backgroundStoreError)) {
            backgroundJobService_ =
                std::make_unique<automind::learning::BackgroundJobService>(
                    *backgroundJobStore_, taskScheduler_);
        } else {
            backgroundJobStore_.reset();
            setStatus(QStringLiteral("Фоновые задания Self-Evolution заблокированы: ") +
                QString::fromStdString(backgroundStoreError));
        }
        lastUserInteraction_ = QDateTime::currentDateTimeUtc();
        if (auto* app = QCoreApplication::instance()) app->installEventFilter(this);
        runtimeHeartbeatTimer_.setInterval(5000);
        connect(&runtimeHeartbeatTimer_, &QTimer::timeout, this,
                [this]() { publishRuntimeHeartbeat(); });
        if (auto* guiApp = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
            connect(guiApp, &QGuiApplication::applicationStateChanged, this,
                    [this](Qt::ApplicationState state) {
                        if (state == Qt::ApplicationActive) {
                            // Window activation is user activity even when the
                            // click happened outside the application event filter.
                            lastUserInteraction_ = QDateTime::currentDateTimeUtc();
                        }
                        publishRuntimeHeartbeat(false, false);
                    });
        }
        runtimeHeartbeatTimer_.start();
        publishRuntimeHeartbeat();
    } else {
        setStatus(QStringLiteral("Фоновая эволюция заблокирована: не удалось создать каталог runtime heartbeat."));
    }
    // Store writable preferences under the user's application data directory.
    // The installation directory may be read-only (for example, Program Files).
    userSettingsPath_ = QDir(appDataDirectory).filePath(QStringLiteral("user-settings.ini"));
    QSettings userSettings(userSettingsPath_, QSettings::IniFormat);
    const bool cloudFallbackRequested = userSettings.value(
        QStringLiteral("ai.allow_cloud_fallback"), cloudFallbackDefault).toBool();
    cloudFallbackEnabled_ = cloudFallbackRequested && cloudProviderAvailable_;

    const QString memoryDataDirectory = QDir(appDataDirectory).filePath(QStringLiteral("data"));
    memoryRevisionPath_ = QDir(memoryDataDirectory).filePath(QStringLiteral("memory_revisions.log"));
    if (!QDir().mkpath(memoryDataDirectory)) {
        setStatus(QStringLiteral("Не удалось создать пользовательскую папку данных для памяти AutoMindAI."));
        return;
    }
    const std::filesystem::path memoryDataPath(memoryDataDirectory.toStdString());
    const std::filesystem::path legacyDataPath =
        std::filesystem::path(configPath_.toStdString()).parent_path() / "data";
    const auto memoryMigration = automind::ai::migrate_store_file(
        legacyDataPath / "memory.bin", memoryDataPath / "memory.bin");
    const auto knowledgeMigration = automind::ai::migrate_store_file(
        legacyDataPath / "knowledge.bin", memoryDataPath / "knowledge.bin");
    if (!memoryMigration.success || !knowledgeMigration.success) {
        setStatus(QStringLiteral("Не удалось безопасно перенести старую память: ") +
            QString::fromStdString(!memoryMigration.success
                ? memoryMigration.error : knowledgeMigration.error));
        return;
    }
    memoryStore_ = std::make_shared<automind::ai::LocalKnowledgeStore>(
        memoryDataPath / "memory.bin");
    knowledgeStore_ = std::make_shared<automind::ai::LocalKnowledgeStore>(
        memoryDataPath / "knowledge.bin");
    const auto memoryLoad = memoryStore_->load();
    const auto knowledgeLoad = knowledgeStore_->load();
    if (!memoryLoad.success || !knowledgeLoad.success) {
        setStatus(QStringLiteral("Ошибка локальной базы: ") +
            QString::fromStdString(!memoryLoad.success ? memoryLoad.error : knowledgeLoad.error));
        return;
    }

    auto transport = std::make_shared<automind::ai::QtHttpTransport>();
    std::shared_ptr<automind::ai::IModelProvider> localProvider;
    QString localProviderLabel;
    if (localProviderId == QStringLiteral("onnxruntime-genai")) {
        automind::ai::OnnxRuntimeGenAISettings genaiSettings;
        QString modelDirectory = settings.value(
            QStringLiteral("ai.genai_model_directory"),
            QStringLiteral("../models/onnxruntime-genai")).toString().trimmed();
        if (QDir::isRelativePath(modelDirectory)) {
            modelDirectory = QDir(QFileInfo(configPath_).absolutePath())
                .absoluteFilePath(modelDirectory);
        }
        genaiSettings.model_directory = modelDirectory.toStdString();
        const auto modelInspection = automind::ai::LocalModelCatalog::inspect(
            std::filesystem::path(genaiSettings.model_directory));
        if (!modelInspection.valid) {
            setStatus(QStringLiteral("Локальная модель не прошла проверку: ") +
                QString::fromStdString(modelInspection.diagnostic));
            return;
        }
        localModelIsOnnx_ = true;
        const std::uint64_t packageMb = modelInspection.size_bytes / (1024ULL * 1024ULL) +
            (modelInspection.size_bytes % (1024ULL * 1024ULL) == 0U ? 0U : 1U);
        localModelMemoryEstimateMb_ = packageMb > std::numeric_limits<std::uint64_t>::max() / 2U
            ? std::numeric_limits<std::uint64_t>::max() : packageMb * 2U;

        QString executionProvider = settings.value(
            QStringLiteral("ai.genai_execution_provider"),
            QStringLiteral("auto")).toString().trimmed().toLower();
        if (executionProvider.isEmpty() || executionProvider == QStringLiteral("auto")) {
            const auto hardware = hardwareMonitor_.sample();
            const auto recommendation = automind::runtime::recommend_inference_device(
                hardware, modelInspection.size_bytes);
            if (recommendation.device == automind::runtime::InferenceDevice::InsufficientMemory) {
                setStatus(QStringLiteral("Недостаточно подтверждённой памяти для запуска локальной модели: ") +
                    QString::fromStdString(recommendation.reason));
                return;
            }
            executionProvider = recommendation.device == automind::runtime::InferenceDevice::DirectML
                ? QStringLiteral("dml") : QStringLiteral("cpu");
        }
        localModelUsesGpu_ = executionProvider == QStringLiteral("dml") ||
            executionProvider == QStringLiteral("directml");
        genaiSettings.execution_provider = executionProvider.toStdString();
        genaiSettings.device_id = settings.value(
            QStringLiteral("ai.genai_device_id"), 0).toInt();
        auto genaiProvider = std::make_shared<automind::ai::OnnxRuntimeGenAIProvider>(
            std::move(genaiSettings));
        // Defer heavyweight model loading until the first request. ChatController
        // executes generation on its worker thread, so application startup stays responsive.
        localProvider = std::move(genaiProvider);
        localProviderLabel = QStringLiteral("ONNX Runtime GenAI");
    } else {
        localProvider = std::make_shared<automind::ai::OpenAICompatibleProvider>(
            transport, std::move(localSettings));
        localProviderLabel = QStringLiteral("Ollama (") +
            settings.value(QStringLiteral("ai.local_model"),
                QStringLiteral("qwen2.5:7b")).toString() + QStringLiteral(")");
    }
    std::shared_ptr<automind::ai::IModelProvider> cloudProvider;
    if (cloudProviderAvailable_ && useAnthropic) {
        automind::ai::AnthropicSettings anthropicSettings;
        anthropicSettings.base_url = cloudBaseUrl.toStdString();
        anthropicSettings.model = cloudModel.toStdString();
        anthropicSettings.api_key = cloudApiKey.toStdString();
        cloudProvider = std::make_shared<automind::ai::AnthropicProvider>(
            transport, std::move(anthropicSettings));
    } else if (cloudProviderAvailable_) {
        cloudProvider = std::make_shared<automind::ai::OpenAICompatibleProvider>(
            transport, std::move(cloudSettings));
    }
    automind::ai::HybridProviderSettings hybridSettings;
    hybridSettings.primary = automind::ai::HybridPrimary::Local;
    hybridSettings.allow_cloud_fallback = cloudFallbackEnabled_ && cloudProviderAvailable_;
    hybridProvider_ = std::make_shared<automind::ai::HybridModelProvider>(
        std::move(localProvider), std::move(cloudProvider), hybridSettings);

    automind::ai::ConversationSettings conversationSettings;
    conversationSettings.system_prompt =
        "Ты AutoMindAI — технический автомобильный диагностический ассистент. "
        "Отвечай по-русски, если пользователь не попросил другой язык. "
        "Разделяй измеренные данные, гипотезы и проверки. Не выдумывай параметры ЭБУ, "
        "распиновки и результаты диагностики. Для опасных операций с прошивкой требуй "
        "идентификацию блока, резервную копию и проверку питания.";
    // Semantic retrieval is opt-in. The endpoint and model must be explicitly
    // configured; credentials are read only from the process environment.
    std::shared_ptr<automind::ai::KnowledgeRetrievalPipeline> retrievalPipeline;
    QString semanticRetrievalStatus;
    const QString embeddingBaseUrl = settings.value(
        QStringLiteral("ai.embedding_base_url"), QString()).toString().trimmed();
    const QString embeddingModel = settings.value(
        QStringLiteral("ai.embedding_model"), QString()).toString().trimmed();
    if (!embeddingBaseUrl.isEmpty() && !embeddingModel.isEmpty()) {
        try {
            automind::ai::OpenAICompatibleSettings embeddingSettings;
            embeddingSettings.base_url = embeddingBaseUrl.toStdString();
            embeddingSettings.model = embeddingModel.toStdString();
            embeddingSettings.api_key = QProcessEnvironment::systemEnvironment()
                .value(QStringLiteral("AUTOMINDAI_EMBEDDING_API_KEY")).toStdString();

            auto embeddingProvider =
                std::make_shared<automind::ai::OpenAICompatibleEmbeddingProvider>(
                    transport, std::move(embeddingSettings));
            vectorIndex_ = std::make_shared<automind::ai::PersistentVectorIndex>(
                memoryDataPath / "knowledge_vectors.bin");
            knowledgeGraph_ = std::make_shared<automind::ai::KnowledgeGraph>(
                memoryDataPath / "knowledge_graph.bin");
            auto provenance = std::make_shared<automind::ai::SourceProvenance>(
                memoryDataPath / "knowledge_provenance.bin");

            const QUrl embeddingUrl(embeddingBaseUrl);
            const QString embeddingHost = embeddingUrl.host().toLower();
            semanticEmbeddingLocal_ = embeddingUrl.isValid() &&
                embeddingUrl.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0 &&
                embeddingUrl.userInfo().isEmpty() && embeddingUrl.fragment().isEmpty() &&
                (embeddingHost == QStringLiteral("127.0.0.1") ||
                 embeddingHost == QStringLiteral("::1"));
            const auto vectorLoad = vectorIndex_->load();
            const auto graphLoad = knowledgeGraph_->load();
            const auto provenanceLoad = provenance->load();
            if (vectorLoad.success && graphLoad.success && provenanceLoad.success) {
                const auto graphSync = knowledgeGraph_->sync_nodes(*knowledgeStore_);
                if (graphSync.success) {
                    retrievalPipeline =
                        std::make_shared<automind::ai::KnowledgeRetrievalPipeline>(
                            std::move(embeddingProvider), vectorIndex_,
                            knowledgeGraph_, std::move(provenance));
                    semanticIndexReady_ = true;
                } else {
                    semanticRetrievalStatus = QStringLiteral("Семантический поиск отключён: не удалось синхронизировать граф знаний: ") +
                        QString::fromStdString(graphSync.error);
                }
            } else {
                const QString diagnostic = !vectorLoad.success
                    ? QString::fromStdString(vectorLoad.error)
                    : (!graphLoad.success
                        ? QString::fromStdString(graphLoad.error)
                        : QString::fromStdString(provenanceLoad.error));
                semanticRetrievalStatus = QStringLiteral("Семантический поиск отключён: ошибка загрузки индекса или графа: ") +
                    diagnostic;
            }
        } catch (const std::exception& error) {
            semanticRetrievalStatus = QStringLiteral("Семантический поиск отключён: ") +
                QString::fromUtf8(error.what());
        } catch (...) {
            semanticRetrievalStatus = QStringLiteral("Семантический поиск отключён из-за неизвестной ошибки инициализации.");
        }
    }

    engine_ = std::make_shared<automind::ai::ConversationEngine>(
        hybridProvider_, std::move(conversationSettings), memoryStore_, knowledgeStore_,
        std::move(retrievalPipeline));
    configured_ = true;
    restoreEngineHistory();
    setStatus(QStringLiteral("Hybrid AI настроен: локальная модель ") +
        localProviderLabel + QStringLiteral(". Облачный резерв ") +
        (cloudFallbackEnabled_ && cloudProviderAvailable_
            ? QStringLiteral("разрешён.") : QStringLiteral("выключен.")) +
        QStringLiteral(" Доступность локального движка будет проверена при первом запросе; история хранится локально."));
    if (!embeddingBaseUrl.isEmpty() && !embeddingModel.isEmpty()) {
        setStatus(status_ + QStringLiteral(" ") +
            (semanticRetrievalStatus.isEmpty()
                ? QStringLiteral("Семантический поиск подключён; сохранённый индекс загружен, новые записи индексируются при добавлении. Автоматическая переиндексация существующей базы при запуске не выполняется.")
                : semanticRetrievalStatus));
    } else {
        setStatus(status_ + QStringLiteral(" Семантический поиск не настроен; используется лексический поиск."));
    }
    if (!historyLoaded) setStatus(status_ + QStringLiteral(" Предыдущий файл истории повреждён или недоступен."));
    initializeSelfEvolutionMaintenance();
    initializeDevAgentApsdsIntegration();
    publishRuntimeHeartbeat(false, true);
}

void ChatController::initializeDevAgentApsdsIntegration() {
    using automind::learning::BackgroundJobOutcome;
    using automind::learning::LearningJob;
    using automind::learning::LearningJobExecution;
    using automind::learning::LearningJobKind;
    using namespace automind::learning::apsds;
    QSettings settings(configPath_, QSettings::IniFormat);
    const auto environment = QProcessEnvironment::systemEnvironment();
    const bool enabled = settings.value(
        QStringLiteral("devagent.apsds_enabled"), false).toBool();
    if (!enabled) return;
    QString socketPath = environment.value(
        QStringLiteral("AUTOMINDAI_DEVAGENT_CONTROL_SOCKET")).trimmed();
    if (socketPath.isEmpty())
        socketPath = settings.value(QStringLiteral("devagent.apsds_socket")).toString().trimmed();
    if (socketPath.isEmpty())
        socketPath = settings.value(QStringLiteral("devagent.control_socket")).toString().trimmed();
    if (socketPath.isEmpty()) {
        devAgentStatus_ = QStringLiteral("DevAgent APSDS включён, но control socket не задан.");
        emit devAgentStateChanged();
        return;
    }
    if (!backgroundJobStore_ || !backgroundJobService_ || runtimeStateDirectory_.isEmpty()) {
        devAgentStatus_ = QStringLiteral("DevAgent APSDS недоступен: локальное хранилище задач не инициализировано.");
        emit devAgentStateChanged();
        return;
    }
    devAgentApsdsClient_ = std::make_unique<DevAgentApsdsClient>(
        std::filesystem::path(socketPath.toStdString()));
    devAgentApsdsPlanner_ = std::make_unique<PlanningEngine>(
        Policy{{"engineering"}, 1U, 8U},
        std::filesystem::path(runtimeStateDirectory_.toStdString()) /
            "devagent-apsds-goals.state");
    std::string error;
    if (!devAgentApsdsPlanner_->restore(error)) {
        devAgentStatus_ = QStringLiteral("DevAgent APSDS planner заблокирован: ") +
            QString::fromStdString(error);
        devAgentApsdsPlanner_.reset();
        devAgentApsdsClient_.reset();
        emit devAgentStateChanged();
        return;
    }
    // This bridge is intentionally not registered as a background executor.
    // It only submits, inspects, reconciles and explicitly authorizes remote goals.
    devAgentApsdsBridge_ = std::make_unique<JobBridge>(
        *devAgentApsdsPlanner_, *backgroundJobStore_, *backgroundJobService_, 1U,
        [](const Goal&, const Step&, LearningJobExecution&, std::stop_token) {
            return BackgroundJobOutcome::failed("Remote DevAgent goals are not locally executable");
        },
        [](const Goal&, const Step&, const LearningJob&, std::stop_token, std::string& error) {
            error = "Remote DevAgent goals require independent remote verification";
            return false;
        }, LearningJobKind::CodeAnalysis);
    devAgentStatus_ = QStringLiteral("Прямой DevAgent APSDS IPC настроен; соединение ещё не проверено.");
    emit devAgentStateChanged();
}

void ChatController::initializeSelfEvolutionMaintenance() {
    using namespace automind::learning;
    using namespace automind::learning::apsds;
    if (!backgroundJobStore_ || !backgroundJobService_ || !engine_ ||
        !knowledgeStore_ || !vectorIndex_ || !knowledgeGraph_ ||
        !semanticIndexReady_) return;
    // Never send local knowledge to a remote embedding endpoint implicitly.
    if (!semanticEmbeddingLocal_) {
        setStatus(status_ + QStringLiteral(
            " Автоматическая переиндексация отключена: embedding endpoint не является прямым numeric loopback HTTP."));
        return;
    }

    const auto records = knowledgeStore_->records();
    const auto embeddingProviderId = engine_->semantic_embedding_provider_id();
    const auto sourceDigest = knowledge_snapshot_sha256(records, embeddingProviderId);
    if (!sourceDigest) {
        setStatus(status_ + QStringLiteral(
            " Self-Evolution: не удалось безопасно построить снимок локальной базы знаний."));
        return;
    }
    const auto knowledgeCount = static_cast<std::size_t>(std::count_if(
        records.begin(), records.end(), [](const auto& record) {
            return record.kind == automind::ai::RecordKind::Knowledge;
        }));
    const auto vectorCount = vectorIndex_->size();
    const auto graphCount = knowledgeGraph_->node_count();
    std::vector<std::string> expectedVectorIds;
    expectedVectorIds.reserve(knowledgeCount);
    std::vector<std::string> actualVectorIds = vectorIndex_->record_ids();
    std::vector<std::string> missingGraphIds;
    for (const auto& record : records) {
        if (record.kind == automind::ai::RecordKind::Knowledge)
            expectedVectorIds.push_back(record.id);
        if (!knowledgeGraph_->contains_node(record.id))
            missingGraphIds.push_back(record.id);
    }
    std::sort(expectedVectorIds.begin(), expectedVectorIds.end());
    std::sort(actualVectorIds.begin(), actualVectorIds.end());
    std::sort(missingGraphIds.begin(), missingGraphIds.end());
    const auto actualProviderIds = vectorIndex_->provider_ids();
    const std::vector<std::string> expectedProviderIds = knowledgeCount == 0U
        ? std::vector<std::string>{} : std::vector<std::string>{embeddingProviderId};
    const bool providerDrift = actualProviderIds != expectedProviderIds;
    const bool vectorDrift = actualVectorIds != expectedVectorIds || providerDrift ||
        (knowledgeCount > 0U && vectorIndex_->dimensions() == 0U);
    const bool graphDrift = graphCount != records.size() || !missingGraphIds.empty();
    const bool indexDrift = vectorDrift || graphDrift;

    // Bind the goal identity to the actual drift, not only entry counts.
    // Equal-sized but stale indexes must produce a fresh, executable goal.
    QCryptographicHash driftHash(QCryptographicHash::Sha256);
    for (const auto& id : actualVectorIds) {
        driftHash.addData(id.data(), static_cast<qsizetype>(id.size()));
        driftHash.addData("\n", 1);
    }
    for (const auto& providerId : actualProviderIds) {
        driftHash.addData(providerId.data(), static_cast<qsizetype>(providerId.size()));
        driftHash.addData("\n", 1);
    }
    const std::string graphCountText = std::to_string(graphCount);
    const std::string vectorDimensionsText = std::to_string(vectorIndex_->dimensions());
    driftHash.addData(vectorDimensionsText.data(), static_cast<qsizetype>(vectorDimensionsText.size()));
    driftHash.addData(graphCountText.data(), static_cast<qsizetype>(graphCountText.size()));
    for (const auto& id : missingGraphIds) {
        driftHash.addData(id.data(), static_cast<qsizetype>(id.size()));
        driftHash.addData("\n", 1);
    }
    const auto driftDigest = driftHash.result().toHex().toStdString();

    Policy policy{{"internal-maintenance"}, 2U, 4U};
    const auto journal = std::filesystem::path(runtimeStateDirectory_.toStdString()) /
        "apsds-knowledge-index-goals.state";
    apsdsPlanner_ = std::make_unique<PlanningEngine>(std::move(policy), journal);
    std::string error;
    if (!apsdsPlanner_->restore(error)) {
        setStatus(status_ + QStringLiteral(" Self-Evolution planner заблокирован: ") +
            QString::fromStdString(error));
        apsdsPlanner_.reset();
        return;
    }

    auto existingGoals = apsdsPlanner_->goals();
    std::optional<std::string> activeGoalId;
    for (const auto& goal : existingGoals) {
        if (goal.status != GoalStatus::Active) continue;
        const auto evidenceDigest = knowledge_evidence_digest(goal);
        const bool supportedGoal = goal.proposal.domain == "internal-maintenance" &&
            goal.proposal.risk == Risk::InternalReversible &&
            goal.proposal.steps.size() == 1U &&
            goal.proposal.steps.front().id == kKnowledgeIndexStepId &&
            !goal.proposal.steps.front().requires_approval &&
            !goal.proposal.steps.front().approved &&
            !goal.proposal.steps.front().completed &&
            goal.proposal.resource_units == 1U;
        if (!supportedGoal || !evidenceDigest || *evidenceDigest != *sourceDigest ||
            activeGoalId.has_value()) {
            if (!apsdsPlanner_->reject_goal(goal.proposal.id, error)) {
                setStatus(status_ + QStringLiteral(" Self-Evolution отклонил устаревшую цель с ошибкой: ") +
                    QString::fromStdString(error));
                apsdsPlanner_.reset();
                return;
            }
        } else {
            activeGoalId = goal.proposal.id;
        }
    }
    existingGoals = apsdsPlanner_->goals();
    const bool snapshotPreviouslyVerified = std::any_of(
        existingGoals.begin(), existingGoals.end(), [&](const Goal& goal) {
            const auto digest = knowledge_evidence_digest(goal);
            return goal.status == GoalStatus::Completed && digest &&
                *digest == *sourceDigest &&
                goal.proposal.domain == "internal-maintenance" &&
                goal.proposal.risk == Risk::InternalReversible &&
                goal.proposal.resource_units == 1U &&
                goal.proposal.steps.size() == 1U &&
                goal.proposal.steps.front().id == kKnowledgeIndexStepId &&
                !goal.proposal.steps.front().requires_approval &&
                !goal.proposal.steps.front().approved;
        });
    if (!indexDrift && snapshotPreviouslyVerified) {
        if (activeGoalId && !apsdsPlanner_->reject_goal(*activeGoalId, error)) {
            setStatus(status_ + QStringLiteral(" Self-Evolution не смог закрыть уже выполненную цель: ") +
                QString::fromStdString(error));
            apsdsPlanner_.reset();
            return;
        }
        return;
    }

    Proposal proposal;
    proposal.id = activeGoalId.value_or(
        "knowledge-index-reconcile-" + sourceDigest->substr(0U, 16U) + "-" +
        driftDigest.substr(0U, 16U) + "-" + std::to_string(knowledgeCount) + "-" +
        std::to_string(vectorCount) + "-" + std::to_string(graphCount));
    if (!activeGoalId && std::any_of(existingGoals.begin(), existingGoals.end(),
            [&](const Goal& goal) { return goal.proposal.id == proposal.id; })) {
        proposal.id += "-repair-" + std::to_string(existingGoals.size());
    }
    proposal.title = "Reconcile local semantic knowledge index";
    proposal.domain = "internal-maintenance";
    proposal.priority = 30;
    proposal.resource_units = 1U;
    proposal.risk = Risk::InternalReversible;
    proposal.evidence.push_back({
        std::string(kKnowledgeEvidencePrefix) + *sourceDigest,
        "local_index_snapshot_sha256=" + *sourceDigest + ";embedding_provider_id=" +
            embeddingProviderId + ";records=" +
            std::to_string(records.size()) + ";knowledge_records=" +
            std::to_string(knowledgeCount) + ";vector_entries=" +
            std::to_string(vectorCount) + ";graph_nodes=" + std::to_string(graphCount) +
            ";index_drift_sha256=" + driftDigest
    });
    proposal.steps.push_back({
        kKnowledgeIndexStepId,
        "Rebuild semantic vectors and synchronize graph nodes from the authoritative local knowledge store"
    });
    if (!activeGoalId && !apsdsPlanner_->submit(proposal, error)) {
        setStatus(status_ + QStringLiteral(" Self-Evolution не создал задачу индексации: ") +
            QString::fromStdString(error));
        apsdsPlanner_.reset();
        return;
    }

    apsdsJobBridge_ = std::make_unique<JobBridge>(
        *apsdsPlanner_, *backgroundJobStore_, *backgroundJobService_, 1024U,
        [this](const Goal& goal, const Step& step,
               LearningJobExecution& execution, std::stop_token token) {
            if (token.stop_requested())
                return BackgroundJobOutcome::paused("Knowledge index maintenance cancelled");
            if (goal.proposal.domain != "internal-maintenance" ||
                goal.proposal.risk != Risk::InternalReversible ||
                step.id != kKnowledgeIndexStepId || step.requires_approval || step.approved) {
                return BackgroundJobOutcome::failed(
                    "Knowledge maintenance handler rejected an unsupported APSDS step");
            }
            const auto expectedDigest = knowledge_evidence_digest(goal);
            const auto currentRecords = knowledgeStore_
                ? knowledgeStore_->records() : std::vector<automind::ai::KnowledgeRecord>{};
            const auto currentDigest = knowledgeStore_
                ? knowledge_snapshot_sha256(currentRecords, engine_->semantic_embedding_provider_id()) : std::nullopt;
            if (!expectedDigest || !currentDigest || *expectedDigest != *currentDigest) {
                std::string rejectError;
                if (!apsdsPlanner_ || !apsdsPlanner_->reject_goal(goal.proposal.id, rejectError))
                    return BackgroundJobOutcome::failed(
                        "Local knowledge evidence changed and the stale goal could not be rejected: " +
                        rejectError);
                return BackgroundJobOutcome::failed(
                    "Local knowledge evidence changed; stale APSDS goal was rejected");
            }
            const auto rebuilt = engine_->rebuild_semantic_knowledge_index(token);
            if (!rebuilt.success) {
                if (token.stop_requested())
                    return BackgroundJobOutcome::paused("Knowledge index maintenance cancelled at a safe checkpoint");
                return BackgroundJobOutcome::failed(
                    rebuilt.error.empty() ? "Semantic index rebuild failed" : rebuilt.error);
            }
            if (token.stop_requested())
                return BackgroundJobOutcome::paused("Knowledge index maintenance paused after rebuild");
            if (!execution.checkpoint(90U,
                    "source-sha256=" + *expectedDigest + ";semantic-index-rebuilt")) {
                return BackgroundJobOutcome::failed(
                    "Could not persist semantic index maintenance checkpoint");
            }
            return BackgroundJobOutcome::completed();
        },
        [this](const Goal& goal, const Step& step, const LearningJob&,
               std::stop_token token, std::string& verificationError) {
            if (token.stop_requested()) {
                verificationError = "Independent knowledge index QA was cancelled";
                return false;
            }
            if (!knowledgeStore_ || !vectorIndex_ || !knowledgeGraph_ ||
                !engine_ || step.id != kKnowledgeIndexStepId ||
                goal.proposal.domain != "internal-maintenance" ||
                goal.proposal.risk != Risk::InternalReversible ||
                goal.proposal.resource_units != 1U ||
                step.requires_approval || step.approved || step.completed) {
                verificationError = "Knowledge index QA dependencies or scope are invalid";
                return false;
            }
            const auto expectedDigest = knowledge_evidence_digest(goal);
            const auto currentRecords = knowledgeStore_->records();
            const auto currentDigest = knowledge_snapshot_sha256(currentRecords, engine_->semantic_embedding_provider_id());
            if (!expectedDigest || !currentDigest || *expectedDigest != *currentDigest) {
                std::string rejectError;
                if (!apsdsPlanner_ || !apsdsPlanner_->reject_goal(goal.proposal.id, rejectError))
                    verificationError = "Local knowledge changed; stale goal rejection failed: " + rejectError;
                else
                    verificationError = "Local knowledge changed during maintenance; stale goal rejected";
                return false;
            }
            std::unordered_set<std::string> recordIds;
            std::vector<std::string> expectedVectorIds;
            expectedVectorIds.reserve(currentRecords.size());
            for (const auto& record : currentRecords) {
                if (record.id.empty() || !recordIds.insert(record.id).second ||
                    !knowledgeGraph_->contains_node(record.id)) {
                    verificationError = "Independent QA found invalid records or missing graph nodes";
                    return false;
                }
                if (record.kind == automind::ai::RecordKind::Knowledge)
                    expectedVectorIds.push_back(record.id);
            }
            auto actualVectorIds = vectorIndex_->record_ids();
            std::sort(expectedVectorIds.begin(), expectedVectorIds.end());
            std::sort(actualVectorIds.begin(), actualVectorIds.end());
            const auto actualProviderIds = vectorIndex_->provider_ids();
            const auto expectedProviderId = engine_->semantic_embedding_provider_id();
            const std::vector<std::string> expectedProviderIds = expectedVectorIds.empty()
                ? std::vector<std::string>{} : std::vector<std::string>{expectedProviderId};
            if (actualVectorIds != expectedVectorIds ||
                actualProviderIds != expectedProviderIds ||
                (!expectedVectorIds.empty() && vectorIndex_->dimensions() == 0U) ||
                knowledgeGraph_->node_count() != currentRecords.size()) {
                verificationError = "Independent QA found missing, stale, or unexpected vector records or graph nodes";
                return false;
            }
            return true;
        }, LearningJobKind::KnowledgeIndex);
    if (!apsdsJobBridge_->register_handler(&error)) {
        setStatus(status_ + QStringLiteral(" Self-Evolution handler не зарегистрирован: ") +
            QString::fromStdString(error));
        apsdsJobBridge_.reset();
        apsdsPlanner_.reset();
        return;
    }
    const auto queued = apsdsJobBridge_->enqueue_ready_steps(&error);
    if (!queued) {
        setStatus(status_ + QStringLiteral(" Self-Evolution не поставил задачу в очередь: ") +
            QString::fromStdString(error));
        apsdsJobBridge_.reset();
        apsdsPlanner_.reset();
        return;
    }
    if (*queued == 0U) {
        const auto currentGoals = apsdsPlanner_->goals();
        const auto currentGoal = std::find_if(currentGoals.begin(), currentGoals.end(),
            [&](const Goal& goal) { return goal.proposal.id == proposal.id; });
        if (currentGoal == currentGoals.end() || currentGoal->status != GoalStatus::Active ||
            std::all_of(currentGoal->proposal.steps.begin(), currentGoal->proposal.steps.end(),
                [](const Step& step) { return step.completed; })) return;
    }
    if (!backgroundJobService_->start(&error)) {
        setStatus(status_ + QStringLiteral(" Self-Evolution worker не запущен: ") +
            QString::fromStdString(error));
        apsdsJobBridge_.reset();
        apsdsPlanner_.reset();
        return;
    }
    setStatus(status_ + QStringLiteral(
        " Self-Evolution: задача согласования локального семантического индекса поставлена в очередь; запуск только в простое и при локальном embedding endpoint."));
}

ChatController::~ChatController() {
    runtimeHeartbeatTimer_.stop();
    publishRuntimeHeartbeat(true, false);
    // APSDS worker owns no UI objects, but uses the controller-owned planner,
    // bridge and job store. Join it before those members are destroyed.
    if (devAgentThread_) {
        auto* worker = devAgentThread_.data();
        if (worker->isRunning()) {
            worker->requestInterruption();
            worker->wait();
        }
        // QThread lives in the GUI thread. Its finished->deleteLater event may
        // still be queued while this destructor blocks that event loop in wait().
        // Delete explicitly after join so the QThread object cannot leak at shutdown.
        delete worker;
        devAgentThread_.clear();
    }
    if (backgroundJobService_) backgroundJobService_->stop();
    if (auto* app = QCoreApplication::instance()) app->removeEventFilter(this);
    if (thread_ && thread_->isRunning()) {
        // Do not start a cloud fallback while the application is shutting down.
        if (hybridProvider_) {
            automind::ai::HybridProviderSettings providerSettings;
            providerSettings.primary = automind::ai::HybridPrimary::Local;
            providerSettings.allow_cloud_fallback = false;
            hybridProvider_->set_settings(providerSettings);
        }
        thread_->requestInterruption();
        thread_->wait();
    }
}

bool ChatController::eventFilter(QObject* watched, QEvent* event) {
    if (event) {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseMove:
        case QEvent::HoverMove:
        case QEvent::KeyPress:
        case QEvent::Wheel:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TabletPress:
        case QEvent::TabletMove:
        case QEvent::InputMethod: {
            const QDateTime now = QDateTime::currentDateTimeUtc();
            const bool wasIdle = !lastUserInteraction_.isValid() ||
                lastUserInteraction_.secsTo(now) >= 60;
            lastUserInteraction_ = now;
            if (wasIdle) publishRuntimeHeartbeat(false, false);
            break;
        }
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void ChatController::publishRuntimeHeartbeat(bool shuttingDown, bool refreshResources) {
    if (runtimeStateDirectory_.isEmpty()) return;
    const QFileInfo stateInfo(runtimeStateDirectory_);
    if (!stateInfo.isDir() || stateInfo.isSymLink()) return;
    const auto* guiApp = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    const bool appActive = !shuttingDown && configured_ && guiApp &&
        guiApp->applicationState() == Qt::ApplicationActive;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    bool backgroundAllowed = false;
    if (refreshResources && appActive) {
        const auto hardware = hardwareMonitor_.sample();
        const auto decision = resourceGovernor_.update(hardware);
        runtimeResourceObservedAt_ = now;
        runtimeResourceSnapshotValid_ = true;
        runtimeResourcePressureValue_ = decision.pressure;
        runtimeHeavyTasksAllowed_ = decision.profile.allow_background_heavy_tasks;
        backgroundAllowed = decision.pressure == automind::runtime::ResourcePressure::Normal &&
            decision.profile.allow_background_heavy_tasks;

        // The shared scheduler also needs a fresh idle memory budget; otherwise
        // a valid ResourceGovernor admission could still fail its 1 GiB job lease.
        // Do not overwrite the foreground inference budget while a turn is active.
        if (!busy_) {
            automind::runtime::AiTaskPolicy schedulerPolicy;
            schedulerPolicy.max_parallel_tasks = decision.profile.max_parallel_tasks;
            schedulerPolicy.allow_background_heavy_tasks =
                decision.profile.allow_background_heavy_tasks;
            const bool ramKnown = hardware.total_ram_mb > 0U &&
                hardware.available_ram_mb > 0U &&
                hardware.available_ram_mb <= hardware.total_ram_mb;
            if (ramKnown) {
                const auto ramBudget = hardware.available_ram_mb > 1024U
                    ? hardware.available_ram_mb - 1024U : 0U;
                if (decision.profile.allow_background_heavy_tasks) {
                    const bool gpuKnown = hardware.gpu_compute_available &&
                        hardware.available_dedicated_gpu_memory_mb >= 1024U;
                    schedulerPolicy.memory_budget_known = gpuKnown && ramBudget > 0U;
                    schedulerPolicy.available_task_memory_mb = schedulerPolicy.memory_budget_known
                        ? std::min(ramBudget, hardware.available_dedicated_gpu_memory_mb) : 0U;
                } else {
                    schedulerPolicy.memory_budget_known = true;
                    schedulerPolicy.available_task_memory_mb = ramBudget;
                }
            }
            taskScheduler_.update_policy(schedulerPolicy);
        }
        switch (decision.pressure) {
        case automind::runtime::ResourcePressure::Normal:
            runtimeResourcePressure_ = QStringLiteral("none");
            break;
        case automind::runtime::ResourcePressure::Moderate:
            runtimeResourcePressure_ = QStringLiteral("moderate");
            break;
        case automind::runtime::ResourcePressure::Severe:
            runtimeResourcePressure_ = QStringLiteral("severe");
            break;
        case automind::runtime::ResourcePressure::Critical:
            runtimeResourcePressure_ = QStringLiteral("critical");
            break;
        }
    } else if (!appActive) {
        runtimeResourcePressure_ = QStringLiteral("unknown");
        runtimeResourceSnapshotValid_ = false;
    } else if (runtimeResourceSnapshotValid_ && runtimeResourceObservedAt_.isValid() &&
               runtimeResourceObservedAt_ <= now &&
               runtimeResourceObservedAt_.msecsTo(now) <= 15000) {
        backgroundAllowed =
            runtimeResourcePressureValue_ == automind::runtime::ResourcePressure::Normal &&
            runtimeHeavyTasksAllowed_;
    } else {
        runtimeResourceSnapshotValid_ = false;
    }

    const bool interacting = !shuttingDown &&
        (busy_ || !lastUserInteraction_.isValid() || lastUserInteraction_.secsTo(now) < 60);

    // Pass the same in-memory ResourceGovernor decision to the native job
    // service. The heartbeat file remains an external scheduling signal, not
    // an authorization source. Stale or unavailable samples fail closed.
    if (backgroundJobService_) {
        automind::learning::BackgroundWorkContext context;
        const qint64 sampleAgeMs = runtimeResourceObservedAt_.isValid()
            ? runtimeResourceObservedAt_.msecsTo(now) : -1;
        context.runtime_context_validated = runtimeResourceSnapshotValid_ &&
            sampleAgeMs >= 0 && sampleAgeMs <= 15000;
        context.enabled = configured_;
        context.foreground_busy = !appActive || interacting;
        // A live vehicle-diagnostics session lifecycle is not yet connected.
        // Do not infer vehicle diagnostics from chat activity or local DTC decoding.
        context.vehicle_diagnostics_active = false;
        context.heavy_task = true;
        context.resource_pressure = runtimeResourcePressureValue_;
        context.heavy_tasks_allowed = runtimeHeavyTasksAllowed_;
        (void)backgroundJobService_->apply_runtime_context(context);
    }

    QJsonObject payload;
    payload.insert(QStringLiteral("schema_version"), 2);
    payload.insert(QStringLiteral("observed_at"),
                   static_cast<double>(QDateTime::currentMSecsSinceEpoch()) / 1000.0);
    payload.insert(QStringLiteral("app_active"), appActive);
    payload.insert(QStringLiteral("user_interacting"), interacting);
    // No live vehicle-diagnostics session is wired into ChatController yet.
    // Chat generation and the local decode-dtc command are not vehicle diagnostics.
    payload.insert(QStringLiteral("diagnostics_active"), false);
    payload.insert(QStringLiteral("resource_pressure"), runtimeResourcePressure_);
    payload.insert(QStringLiteral("background_allowed"), backgroundAllowed);
    const QString path = QDir(runtimeStateDirectory_).filePath(
        QStringLiteral("runtime-status.json"));
    if (QFileInfo(path).isSymLink()) return;
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) return;
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (output.write(bytes) != bytes.size()) {
        output.cancelWriting();
        return;
    }
    (void)output.commit();
}

QVariantList ChatController::messages() const { return messages_; }
QString ChatController::status() const { return status_; }
bool ChatController::busy() const { return busy_; }
bool ChatController::configured() const { return configured_; }
bool ChatController::cloudFallbackEnabled() const { return cloudFallbackEnabled_; }
bool ChatController::cloudFallbackAvailable() const { return cloudProviderAvailable_; }
QString ChatController::interactionMode() const {
    if (!engine_) return QStringLiteral("diagnostics");
    const auto modeId = automind::ai::InteractionModeRouter::id(engine_->interaction_mode());
    return QString::fromLatin1(modeId.data(), static_cast<qsizetype>(modeId.size()));
}
bool ChatController::automaticMode() const {
    return !engine_ || engine_->automatic_interaction_mode();
}

bool ChatController::startDevAgentApsdsOperation(
    QString operation, std::function<std::pair<bool, QString>()> work) {
    if (!devAgentApsdsClient_ || !work || devAgentApsdsBusy_ ||
        (devAgentThread_ && devAgentThread_->isRunning())) return false;

    devAgentApsdsBusy_ = true;
    emit devAgentStateChanged();
    const QPointer<ChatController> guard(this);
    auto* worker = QThread::create(
        [guard, operation, work = std::move(work)]() mutable {
            std::pair<bool, QString> result;
            try {
                result = work();
            } catch (const std::exception& error) {
                result = {false, QStringLiteral("DevAgent IPC exception: ") +
                    QString::fromUtf8(error.what())};
            } catch (...) {
                result = {false, QStringLiteral("DevAgent IPC failed with an unknown exception")};
            }
            if (!guard) return;
            QMetaObject::invokeMethod(guard,
                [guard, operation, result = std::move(result)]() mutable {
                    if (!guard) return;
                    guard->devAgentStatus_ = result.second;
                    guard->devAgentApsdsBusy_ = false;
                    emit guard->devAgentStateChanged();
                    emit guard->devAgentOperationFinished(
                        operation, result.first, result.second);
                }, Qt::QueuedConnection);
        });
    if (!worker) {
        devAgentApsdsBusy_ = false;
        devAgentStatus_ = QStringLiteral("Не удалось создать DevAgent IPC worker.");
        emit devAgentStateChanged();
        return false;
    }
    devAgentThread_ = worker;
    const QPointer<QThread> workerGuard(worker);
    connect(worker, &QThread::finished, this, [this, workerGuard]() {
        if (devAgentThread_ == workerGuard) devAgentThread_.clear();
        emit devAgentStateChanged();
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
    return true;
}

bool ChatController::devAgentConfigured() const noexcept {
    return (devAgentApsdsClient_ != nullptr) ||
        (devAgentClient_ && devAgentClient_->configured());
}

bool ChatController::devAgentBusy() const noexcept {
    return devAgentApsdsBusy_ || (devAgentClient_ && devAgentClient_->busy());
}

QString ChatController::devAgentStatus() const { return devAgentStatus_; }

bool ChatController::checkDevAgent() {
    if (devAgentApsdsClient_) {
        auto* client = devAgentApsdsClient_.get();
        return startDevAgentApsdsOperation(QStringLiteral("status"), [client]() {
            const auto result = client->status();
            return std::make_pair(result.success(),
                QString::fromStdString(result.message));
        });
    }
    return devAgentClient_ && devAgentClient_->requestStatus();
}

bool ChatController::listDevAgentGoals() {
    if (devAgentApsdsClient_) {
        auto* client = devAgentApsdsClient_.get();
        return startDevAgentApsdsOperation(QStringLiteral("goals"), [client]() {
            const auto result = client->goals();
            if (!result.success())
                return std::make_pair(false, QString::fromStdString(result.message));
            std::vector<automind::learning::apsds::DevAgentRemoteGoal> goals;
            std::string parseError;
            if (!automind::learning::apsds::DevAgentApsdsClient::parse_goals(
                    result.message, goals, parseError)) {
                return std::make_pair(false,
                    QStringLiteral("Ответ Goals отклонён: ") +
                    QString::fromStdString(parseError));
            }
            QStringList lines;
            lines.reserve(static_cast<qsizetype>(goals.size()));
            for (const auto& goal : goals) {
                lines.append(QString::fromStdString(goal.id + " · " + goal.title +
                    " · " + goal.domain + " · " + goal.status));
                for (const auto& step : goal.steps) {
                    lines.append(QStringLiteral("  — ") +
                        QString::fromStdString(step.id) +
                        (step.requires_approval
                            ? (step.approved ? QStringLiteral(" [одобрено]") : QStringLiteral(" [требует одобрения]"))
                            : QStringLiteral(" [без одобрения]")) +
                        (step.completed ? QStringLiteral(" [завершено]") : QString()));
                }
            }
            return std::make_pair(true, lines.isEmpty()
                ? QStringLiteral("DevAgent: активных целей не возвращено.")
                : lines.join(QLatin1Char('\n')));
        });
    }
    return devAgentClient_ && devAgentClient_->requestGoals();
}

bool ChatController::authorizeDevAgentStep(const QString& goalId, const QString& stepId) {
    if (goalId.trimmed().isEmpty() || stepId != QStringLiteral("workspace-audit"))
        return false;
    if (devAgentApsdsBridge_ && devAgentApsdsClient_) {
        auto* bridge = devAgentApsdsBridge_.get();
        auto* client = devAgentApsdsClient_.get();
        const auto goal = goalId.toStdString();
        const auto step = stepId.toStdString();
        return startDevAgentApsdsOperation(QStringLiteral("authorize"),
            [bridge, client, goal, step]() {
                const auto result = bridge->authorize_remote_workspace_audit(
                    goal, step, *client);
                return std::make_pair(result.success(),
                    QString::fromStdString(result.message));
            });
    }
    return devAgentClient_ && devAgentClient_->authorizeStep(goalId, stepId);
}

bool ChatController::requestDevAgentWorkspaceAudit() {
    const QString goalId = QStringLiteral("workspace-audit-") +
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    return submitDevAgentEngineeringGoal(
        goalId, QStringLiteral("Workspace audit"), 50,
        QStringLiteral("chat-ui-explicit-request"),
        QStringLiteral("Operator explicitly requested a bounded workspace audit through the AutoMindAI interface."),
        QStringLiteral("workspace-audit"),
        QStringLiteral("Run the allow-listed, read-only engineering workspace audit; do not execute arbitrary shell commands."));
}

bool ChatController::reconcileDevAgentEngineeringGoal(const QString& goalId) {
    if (!devAgentApsdsBridge_ || !devAgentApsdsClient_ || goalId.trimmed().isEmpty())
        return false;
    auto* bridge = devAgentApsdsBridge_.get();
    auto* client = devAgentApsdsClient_.get();
    const auto goal = goalId.toStdString();
    return startDevAgentApsdsOperation(QStringLiteral("reconcile"),
        [bridge, client, goal]() {
            const auto result = bridge->reconcile_remote_workspace_audit(goal, *client);
            return std::make_pair(result.success(),
                QString::fromStdString(result.message));
        });
}

bool ChatController::submitDevAgentEngineeringGoal(
    const QString& goalId, const QString& title, int priority,
    const QString& evidenceSource, const QString& evidence,
    const QString& stepId, const QString& stepDescription) {
    if (goalId.trimmed().isEmpty() || title.trimmed().isEmpty() ||
        evidenceSource.trimmed().isEmpty() || evidence.trimmed().isEmpty() ||
        stepId != QStringLiteral("workspace-audit") ||
        stepDescription.trimmed().isEmpty() || priority < 0 || priority > 100) {
        devAgentStatus_ = QStringLiteral("Отклонено: разрешена только корректная engineering/workspace-audit заявка.");
        emit devAgentStateChanged();
        return false;
    }
    if (devAgentApsdsBridge_ && devAgentApsdsPlanner_ && devAgentApsdsClient_) {
        using namespace automind::learning::apsds;
        Proposal proposal;
        proposal.id = goalId.toStdString();
        proposal.title = title.toStdString();
        proposal.domain = "engineering";
        proposal.priority = priority;
        proposal.resource_units = 1U;
        proposal.risk = Risk::InternalReversible;
        proposal.evidence.push_back({evidenceSource.toStdString(), evidence.toStdString()});
        proposal.steps.push_back({stepId.toStdString(), stepDescription.toStdString()});
        auto* planner = devAgentApsdsPlanner_.get();
        auto* bridge = devAgentApsdsBridge_.get();
        auto* client = devAgentApsdsClient_.get();
        const auto goal = goalId.toStdString();
        const auto displayGoalId = goalId;
        return startDevAgentApsdsOperation(QStringLiteral("submit"),
            [planner, bridge, client, goal, displayGoalId,
             proposal = std::move(proposal)]() mutable {
                std::string error;
                if (!planner->submit(std::move(proposal), error)) {
                    return std::make_pair(false,
                        QStringLiteral("Локальная APSDS заявка отклонена: ") +
                        QString::fromStdString(error));
                }
                const auto result = bridge->delegate_workspace_audit(goal, *client);
                return std::make_pair(result.success(),
                    QStringLiteral("Goal ID: ") + displayGoalId +
                    QStringLiteral(" · ") + QString::fromStdString(result.message));
            });
    }
    return devAgentClient_ && devAgentClient_->submitEngineeringGoal(
        goalId, title, priority, evidenceSource, evidence, stepId, stepDescription);
}

QVariantList ChatController::memoryRecords(const QString& query) const {
    QVariantList result;
    if (!memoryStore_) return result;
    const auto trimmed = query.trimmed();
    const auto appendRecord = [&result](const automind::ai::KnowledgeRecord& record) {
        if (record.kind != automind::ai::RecordKind::Memory) return;
        QVariantMap item;
        item.insert(QStringLiteral("id"), QString::fromStdString(record.id));
        item.insert(QStringLiteral("title"), QString::fromStdString(record.title));
        item.insert(QStringLiteral("content"), QString::fromStdString(record.content));
        item.insert(QStringLiteral("source"), QString::fromStdString(record.source));
        item.insert(QStringLiteral("createdUtc"), QString::fromStdString(record.created_utc));
        result.append(item);
    };
    if (trimmed.isEmpty()) {
        for (const auto& record : memoryStore_->records()) appendRecord(record);
    } else {
        for (const auto& hit : memoryStore_->search(trimmed.toStdString(), 100))
            appendRecord(hit.record);
    }
    return result;
}

bool ChatController::saveMemoryRecord(const QString& id, const QString& title,
                                      const QString& content, bool userApproved) {
    if (!memoryStore_ || busy_ || !userApproved) return false;
    const QString cleanTitle = title.trimmed();
    const QString cleanContent = content.trimmed();
    if (cleanTitle.isEmpty() || cleanContent.isEmpty() ||
        cleanTitle.size() > 256 || cleanContent.size() > 8192) {
        setStatus(QStringLiteral("Запись памяти не сохранена: проверь название и текст (до 256/8192 символов)."));
        return false;
    }

    automind::ai::KnowledgeRecord record;
    if (!id.trimmed().isEmpty()) {
        const auto existing = memoryStore_->records();
        const auto found = std::find_if(existing.begin(), existing.end(), [&](const auto& item) {
            return item.id == id.toStdString() && item.kind == automind::ai::RecordKind::Memory;
        });
        if (found == existing.end()) {
            setStatus(QStringLiteral("Запись памяти не найдена или не относится к памяти пользователя."));
            return false;
        }
        record = *found;
    } else {
        record.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        record.kind = automind::ai::RecordKind::Memory;
        record.source = "user-approved-manual-entry";
        record.created_utc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toStdString();
        record.tags = {"user-approved", "manual-entry"};
    }
    record.title = cleanTitle.toStdString();
    record.content = cleanContent.toStdString();
    const auto saved = memoryStore_->upsert(std::move(record));
    if (!saved.success) {
        setStatus(QStringLiteral("Не удалось сохранить память: ") + QString::fromStdString(saved.error));
        return false;
    }
    emit memoryRecordsChanged();
    setStatus(QStringLiteral("Запись памяти сохранена локально."));
    return true;
}

bool ChatController::deleteMemoryRecord(const QString& id, bool userConfirmed) {
    if (!memoryStore_ || busy_ || !userConfirmed || id.trimmed().isEmpty()) return false;
    const auto existing = memoryStore_->records();
    const auto found = std::find_if(existing.begin(), existing.end(), [&](const auto& item) {
        return item.id == id.toStdString() && item.kind == automind::ai::RecordKind::Memory;
    });
    if (found == existing.end()) {
        setStatus(QStringLiteral("Запись памяти не найдена."));
        return false;
    }
    const auto erased = memoryStore_->erase(id.toStdString());
    if (!erased.success) {
        setStatus(QStringLiteral("Не удалось удалить запись: ") + QString::fromStdString(erased.error));
        return false;
    }
    emit memoryRecordsChanged();
    setStatus(QStringLiteral("Запись памяти удалена."));
    return true;
}

QVariantList ChatController::pendingMemoryCandidates() const {
    QVariantList result;
    result.reserve(static_cast<qsizetype>(pendingMemoryCandidates_.size()));
    for (const auto& entry : pendingMemoryCandidates_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), entry.id);
        item.insert(QStringLiteral("title"), QString::fromStdString(entry.candidate.title));
        item.insert(QStringLiteral("content"), QString::fromStdString(entry.candidate.content));
        item.insert(QStringLiteral("sourceText"), QString::fromStdString(entry.candidate.source_text));
        item.insert(QStringLiteral("explanation"), QString::fromStdString(entry.proposal.explanation));
        item.insert(QStringLiteral("similarity"), entry.proposal.similarity);
        item.insert(QStringLiteral("changeKind"), entry.proposal.kind == automind::ai::MemoryChangeKind::Create
            ? QStringLiteral("Новая запись")
            : entry.proposal.kind == automind::ai::MemoryChangeKind::Update
                ? QStringLiteral("Возможное обновление")
                : QStringLiteral("Возможный дубликат"));
        result.append(item);
    }
    return result;
}

bool ChatController::approveMemoryCandidate(const QString& id) {
    if (!memoryStore_ || busy_ || id.trimmed().isEmpty()) return false;
    const auto found = std::find_if(pendingMemoryCandidates_.begin(), pendingMemoryCandidates_.end(),
        [&](const PendingMemoryEntry& entry) { return entry.id == id; });
    if (found == pendingMemoryCandidates_.end()) return false;

    automind::ai::MemoryRevisionJournal journal(
        std::filesystem::path(memoryRevisionPath_.toStdString()));
    automind::ai::MemoryReconciler reconciler;
    const auto timestamp = QDateTime::currentDateTimeUtc()
        .toString(Qt::ISODateWithMs).toStdString();
    const auto committed = reconciler.commit(found->proposal, *memoryStore_, journal, true, timestamp);
    if (!committed.success) {
        setStatus(QStringLiteral("Не удалось применить предложение памяти: ") +
                  QString::fromStdString(committed.error));
        return false;
    }

    const bool changed = committed.changed;
    pendingMemoryCandidates_.erase(found);
    emit memoryCandidatesChanged();
    if (changed) emit memoryRecordsChanged();
    setStatus(changed
        ? QStringLiteral("Подтверждённая информация сохранена. История изменений записана.")
        : QStringLiteral("Обнаружен дубликат. Существующая запись оставлена без изменений."));
    return true;
}

bool ChatController::rejectMemoryCandidate(const QString& id) {
    if (busy_ || id.trimmed().isEmpty()) return false;
    const auto found = std::find_if(pendingMemoryCandidates_.begin(), pendingMemoryCandidates_.end(),
        [&](const PendingMemoryEntry& entry) { return entry.id == id; });
    if (found == pendingMemoryCandidates_.end()) return false;
    pendingMemoryCandidates_.erase(found);
    emit memoryCandidatesChanged();
    setStatus(QStringLiteral("Предложение памяти отклонено. База не изменена."));
    return true;
}

bool ChatController::setCloudFallbackEnabled(bool enabled) {
    if (busy_ || !hybridProvider_) return false;
    if (enabled && !cloudProviderAvailable_) {
        setStatus(QStringLiteral("Облачный резерв недоступен: задай AUTOMINDAI_API_KEY. Ключ хранится только в переменной окружения."));
        return false;
    }
    QSettings settings(userSettingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("ai.allow_cloud_fallback"), enabled);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        setStatus(QStringLiteral("Не удалось сохранить настройку облачного резерва."));
        return false;
    }
    cloudFallbackEnabled_ = enabled;
    automind::ai::HybridProviderSettings providerSettings;
    providerSettings.primary = automind::ai::HybridPrimary::Local;
    providerSettings.allow_cloud_fallback = enabled;
    hybridProvider_->set_settings(providerSettings);
    emit providerSettingsChanged();
    setStatus(enabled
        ? QStringLiteral("Локальная модель остаётся основной. При её сбое, серьёзной/критической нагрузке или нехватке подтверждённой памяти запрос может быть направлен в облако.")
        : QStringLiteral("Облачный резерв выключен. Контекст диалога остаётся на устройстве."));
    return true;
}

void ChatController::setInteractionMode(const QString& mode) {
    if (!engine_ || busy_) return;
    if (mode == QStringLiteral("auto")) {
        engine_->use_automatic_interaction_mode();
    } else if (mode == QStringLiteral("diagnostics")) {
        engine_->set_interaction_mode(automind::ai::InteractionMode::Diagnostics);
    } else if (mode == QStringLiteral("programming")) {
        engine_->set_interaction_mode(automind::ai::InteractionMode::Programming);
    } else if (mode == QStringLiteral("social")) {
        engine_->set_interaction_mode(automind::ai::InteractionMode::Social);
    } else {
        return;
    }
    emit interactionModeChanged();
}

bool ChatController::loadHistory() {
    if (historyPath_.isEmpty()) return false;
    QFile file(historyPath_);
    if (!file.exists()) return true;
    if (file.size() < 0 || file.size() > kMaxHistoryFileBytes ||
        !file.open(QIODevice::ReadOnly)) return false;

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) return false;
    const auto root = document.object();
    if (root.value(QStringLiteral("version")).toInt(-1) != 1 ||
        !root.value(QStringLiteral("messages")).isArray()) return false;

    const auto array = root.value(QStringLiteral("messages")).toArray();
    if (array.size() > kMaxHistoryMessages) return false;
    QVariantList loaded;
    for (const auto& value : array) {
        if (!value.isObject()) return false;
        const auto item = value.toObject();
        const auto role = item.value(QStringLiteral("role")).toString();
        const auto content = item.value(QStringLiteral("content")).toString();
        if ((role != QStringLiteral("user") && role != QStringLiteral("assistant")) ||
            content.isEmpty() || content.size() > kMaxMessageCharacters) return false;
        QVariantMap message;
        message.insert(QStringLiteral("role"),
            role == QStringLiteral("user") ? QStringLiteral("Вы") : QStringLiteral("AutoMindAI"));
        message.insert(QStringLiteral("content"), content);
        loaded.append(message);
    }
    messages_ = std::move(loaded);
    emit messagesChanged();
    return true;
}

bool ChatController::saveHistory() const {
    if (historyPath_.isEmpty()) return false;
    QJsonArray array;
    for (const auto& value : messages_) {
        const auto item = value.toMap();
        const auto role = item.value(QStringLiteral("role")).toString();
        if (role != QStringLiteral("Вы") && role != QStringLiteral("AutoMindAI")) continue;
        QString content = item.value(QStringLiteral("content")).toString();
        if (content.isEmpty()) continue;
        // Keep the newest part of an oversized message instead of rejecting
        // the entire history file. Avoid leaving a dangling UTF-16 high surrogate.
        if (content.size() > kMaxMessageCharacters) {
            content.truncate(kMaxMessageCharacters);
            if (!content.isEmpty() && content.back().isHighSurrogate()) content.chop(1);
        }
        QJsonObject stored;
        stored.insert(QStringLiteral("role"),
            role == QStringLiteral("Вы") ? QStringLiteral("user") : QStringLiteral("assistant"));
        stored.insert(QStringLiteral("content"), content);
        array.append(stored);
    }
    while (array.size() > kMaxHistoryMessages) array.removeAt(0);

    const QFileInfo info(historyPath_);
    if (!QDir().mkpath(info.absolutePath())) return false;
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("messages"), array);
    QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    // Bound the file by dropping the oldest complete messages first. A single
    // capped message is safely below the 8 MiB file limit.
    while (bytes.size() > kMaxHistoryFileBytes && array.size() > 1) {
        array.removeAt(0);
        root.insert(QStringLiteral("messages"), array);
        bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    }
    if (bytes.size() > kMaxHistoryFileBytes) return false;

    QSaveFile file(historyPath_);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void ChatController::restoreEngineHistory() {
    if (!engine_) return;
    std::vector<automind::ai::ChatMessage> restored;
    restored.reserve(static_cast<std::size_t>(messages_.size()));
    for (const auto& value : messages_) {
        const auto item = value.toMap();
        const auto role = item.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("Ошибка")) continue;
        const auto messageRole = role == QStringLiteral("Вы")
            ? automind::ai::MessageRole::User : automind::ai::MessageRole::Assistant;
        restored.push_back({messageRole,
            item.value(QStringLiteral("content")).toString().toStdString()});
    }
    const auto result = engine_->restore_history(std::move(restored));
    if (!result.success) setStatus(QString::fromStdString(result.error));
}

void ChatController::sendMessage(const QString& message) {
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty()) return;
    if (busy_) {
        // A new user utterance takes priority over the current assistant turn.
        pendingUserMessage_ = trimmed;
        cancelCurrentTurn();
        return;
    }
    if (!engine_) {
        setStatus(QStringLiteral("Локальный AI не инициализирован. Проверь ai.local_base_url и ai.local_model."));
        return;
    }

    // Explicit, local-only DTC decoding; this does not connect to a vehicle.
    if (trimmed.startsWith(QStringLiteral("decode-dtc:"), Qt::CaseSensitive)) {
        QVariantMap userItem;
        userItem.insert(QStringLiteral("role"), QStringLiteral("Вы"));
        userItem.insert(QStringLiteral("content"), trimmed);
        messages_.append(userItem);

        const auto agent = automind::ai::create_diagnostics_agent();
        const auto result = agent->execute({
            QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(),
            trimmed.toStdString()
        });

        QVariantMap resultItem;
        if (result.success) {
            const QString answer = QString::fromStdString(result.output);
            resultItem.insert(QStringLiteral("role"), QStringLiteral("AutoMindAI"));
            resultItem.insert(QStringLiteral("content"), answer);
            emit assistantResponseReceived(answer);
            setStatus(QStringLiteral("Коды DTC декодированы локально; подключение к автомобилю не выполнялось."));
        } else {
            resultItem.insert(QStringLiteral("role"), QStringLiteral("Ошибка"));
            resultItem.insert(QStringLiteral("content"), QString::fromStdString(result.error));
            setStatus(QStringLiteral("Не удалось декодировать переданные коды DTC."));
        }
        messages_.append(resultItem);
        while (messages_.size() > kMaxHistoryMessages) messages_.removeAt(0);
        emit messagesChanged();
        if (!saveHistory()) setStatus(QStringLiteral("Результат обработан, но историю не удалось сохранить."));
        return;
    }

    if (memoryStore_ && pendingMemoryCandidates_.size() < 20U) {
        automind::ai::MemoryCandidateExtractor extractor;
        const auto extracted = extractor.extract(trimmed.toStdString());
        for (const auto& candidate : extracted) {
            if (pendingMemoryCandidates_.size() >= 20U) break;
            PendingMemoryEntry entry;
            entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            const auto createdUtc = QDateTime::currentDateTimeUtc()
                .toString(Qt::ISODateWithMs).toStdString();
            automind::ai::MemoryReconciler reconciler;
            entry.candidate = candidate;
            entry.proposal = reconciler.propose(candidate, *memoryStore_,
                entry.id.toStdString(), createdUtc);
            pendingMemoryCandidates_.push_back(std::move(entry));
            emit memoryCandidatesChanged();
        }
    }

    QVariantMap userItem;
    userItem.insert(QStringLiteral("role"), QStringLiteral("Вы"));
    userItem.insert(QStringLiteral("content"), trimmed);
    messages_.append(userItem);
    while (messages_.size() > kMaxHistoryMessages) messages_.removeAt(0);
    emit messagesChanged();
    if (!saveHistory()) setStatus(QStringLiteral("Не удалось сохранить историю чата на диск."));

    const auto hardware = hardwareMonitor_.sample();
    const auto resourceDecision = resourceGovernor_.update(hardware);
    automind::runtime::AiTaskPolicy taskPolicy;
    taskPolicy.max_parallel_tasks = resourceDecision.profile.max_parallel_tasks;
    taskPolicy.allow_background_heavy_tasks =
        resourceDecision.profile.allow_background_heavy_tasks;
    if (localModelIsOnnx_ &&
        resourceDecision.pressure != automind::runtime::ResourcePressure::Severe &&
        resourceDecision.pressure != automind::runtime::ResourcePressure::Critical) {
        if (localModelUsesGpu_) {
            taskPolicy.memory_budget_known = hardware.gpu_compute_available &&
                hardware.available_dedicated_gpu_memory_mb > 512U;
            taskPolicy.available_task_memory_mb = taskPolicy.memory_budget_known
                ? hardware.available_dedicated_gpu_memory_mb - 512U : 0U;
        } else {
            taskPolicy.memory_budget_known = hardware.available_ram_mb > 1024U;
            taskPolicy.available_task_memory_mb = taskPolicy.memory_budget_known
                ? hardware.available_ram_mb - 1024U : 0U;
        }
    }
    taskScheduler_.update_policy(taskPolicy);
    // ResourceGovernor was updated from the persistent monitor above. Do not
    // count a second immediate sample as another hysteresis interval.
    publishRuntimeHeartbeat(false, false);

    const bool systemMemoryKnown = hardware.total_ram_mb > 0U &&
        hardware.available_ram_mb > 0U &&
        hardware.available_ram_mb <= hardware.total_ram_mb;
    const bool localMemoryBudgetAvailable = systemMemoryKnown &&
        resourceDecision.profile.max_local_model_memory_mb > 0U &&
        (!localModelIsOnnx_ ||
         (taskPolicy.memory_budget_known && localModelMemoryEstimateMb_ > 0U &&
          localModelMemoryEstimateMb_ <= taskPolicy.available_task_memory_mb &&
          (localModelUsesGpu_ ||
           localModelMemoryEstimateMb_ <= resourceDecision.profile.max_local_model_memory_mb)));
    const bool routeToCloudForResourceLimits =
        automind::runtime::should_use_cloud_for_resource_limits(
            resourceDecision.pressure, cloudFallbackEnabled_, cloudProviderAvailable_,
            localMemoryBudgetAvailable);
    const bool localInferenceAllowed =
        automind::runtime::should_allow_local_for_resource_limits(
            resourceDecision.pressure, localMemoryBudgetAvailable);
    if (!routeToCloudForResourceLimits && !localInferenceAllowed) {
        const bool severePressure =
            resourceDecision.pressure == automind::runtime::ResourcePressure::Severe ||
            resourceDecision.pressure == automind::runtime::ResourcePressure::Critical;
        const QString explanation = severePressure
            ? QStringLiteral("Локальный вывод приостановлен из-за высокой нагрузки на систему.")
            : QStringLiteral("Локальный вывод приостановлен: недостаточно подтверждённой памяти для модели.");
        const QString nextStep = cloudProviderAvailable_ && !cloudFallbackEnabled_
            ? QStringLiteral("Облачный резерв выключен; запрос не будет передан в облако.")
            : QStringLiteral("Освободи ресурсы и повтори запрос.");
        QVariantMap errorItem;
        errorItem.insert(QStringLiteral("role"), QStringLiteral("Ошибка"));
        errorItem.insert(QStringLiteral("content"), explanation + QStringLiteral(" ") + nextStep);
        messages_.append(errorItem);
        while (messages_.size() > kMaxHistoryMessages) messages_.removeAt(0);
        emit messagesChanged();
        (void)saveHistory();
        setStatus(explanation + QStringLiteral(" ") + nextStep);
        return;
    }
    automind::runtime::AiTaskRequest taskRequest;
    taskRequest.task_class = automind::runtime::AiTaskClass::ForegroundInference;
    taskRequest.requires_memory_budget = localModelIsOnnx_ && !routeToCloudForResourceLimits;
    taskRequest.estimated_memory_mb = routeToCloudForResourceLimits ? 0U : localModelMemoryEstimateMb_;

    activeTurnId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!turnCoordinator_.begin(activeTurnId_.toStdString())) {
        activeTurnId_.clear();
        setStatus(QStringLiteral("Не удалось открыть новый ход диалога."));
        return;
    }
    activeCancellation_ = std::make_shared<std::stop_source>();
    const auto cancellation = activeCancellation_;

    if (hybridProvider_) {
        automind::ai::HybridProviderSettings providerSettings;
        providerSettings.primary = routeToCloudForResourceLimits
            ? automind::ai::HybridPrimary::Cloud
            : automind::ai::HybridPrimary::Local;
        providerSettings.allow_cloud_fallback = cloudFallbackEnabled_ &&
            !routeToCloudForResourceLimits;
        providerSettings.allow_local_fallback = !routeToCloudForResourceLimits;
        hybridProvider_->set_settings(providerSettings);
    }

    setBusy(true);
    setStatus(QStringLiteral("Ожидание ресурса AI-планировщика…"));

    const QPointer<ChatController> guard(this);
    const auto engine = engine_;
    const QString turnId = activeTurnId_;
    auto* scheduler = &taskScheduler_;
    thread_ = QThread::create([guard, engine, scheduler, taskRequest, trimmed, turnId, cancellation]() {
        std::string admissionError;
        auto lease = scheduler->acquire(taskRequest, std::chrono::seconds(30),
            &admissionError, cancellation->get_token());
        automind::ai::ConversationResult result;
        if (cancellation->stop_requested()) {
            result = {false, {}, "Conversation turn cancelled"};
        } else if (lease) {
            // ConversationEngine currently exposes synchronous provider generation.
            // Preserve history and suppress the result if cancellation arrives while it runs.
            if (guard) (void)guard->turnCoordinator_.transition(
                turnId.toStdString(), automind::ai::ConversationTurnState::Thinking);
            const auto previousHistory = engine->history();
            result = engine->send(trimmed.toStdString(), cancellation->get_token());
            if (cancellation->stop_requested()) {
                (void)engine->restore_history(previousHistory);
                result = {false, {}, "Conversation turn cancelled"};
            } else if (result.success && guard) {
                (void)guard->turnCoordinator_.transition(
                    turnId.toStdString(), automind::ai::ConversationTurnState::Speaking);
            }
        } else {
            result = {false, {}, std::move(admissionError)};
        }
        if (!guard || cancellation->stop_requested()) return;
        QMetaObject::invokeMethod(guard, [guard, result, turnId, cancellation]() {
            if (!guard || cancellation->stop_requested() ||
                !guard->turnCoordinator_.is_current(turnId.toStdString())) return;
            if (result.success) {
                QVariantMap assistantItem;
                assistantItem.insert(QStringLiteral("role"), QStringLiteral("AutoMindAI"));
                const QString answer = QString::fromStdString(result.answer);
                assistantItem.insert(QStringLiteral("content"), answer);
                guard->messages_.append(assistantItem);
                emit guard->assistantResponseReceived(answer);
                while (guard->messages_.size() > kMaxHistoryMessages)
                    guard->messages_.removeAt(0);
                if (!guard->saveHistory())
                    guard->setStatus(QStringLiteral("Ответ получен, но историю не удалось сохранить."));
                else
                    guard->setStatus(QStringLiteral("Ответ получен и сохранён."));
            } else {
                QVariantMap errorItem;
                errorItem.insert(QStringLiteral("role"), QStringLiteral("Ошибка"));
                errorItem.insert(QStringLiteral("content"), QString::fromStdString(result.error));
                guard->messages_.append(errorItem);
                guard->restoreEngineHistory();
                guard->setStatus(QStringLiteral("Запрос завершился ошибкой."));
            }
            (void)guard->turnCoordinator_.complete(turnId.toStdString());
            emit guard->interactionModeChanged();
            emit guard->messagesChanged();
        }, Qt::QueuedConnection);
    });
    connect(thread_, &QThread::finished, this, [this, turnId]() {
        if (hybridProvider_) {
            automind::ai::HybridProviderSettings providerSettings;
            providerSettings.primary = automind::ai::HybridPrimary::Local;
            providerSettings.allow_cloud_fallback = cloudFallbackEnabled_;
            providerSettings.allow_local_fallback = true;
            hybridProvider_->set_settings(providerSettings);
        }
        thread_.clear();
        if (activeTurnId_ == turnId) {
            activeTurnId_.clear();
            activeCancellation_.reset();
        }
        setBusy(false);
        if (!pendingUserMessage_.isEmpty()) {
            const QString nextMessage = pendingUserMessage_;
            pendingUserMessage_.clear();
            QTimer::singleShot(0, this, [this, nextMessage]() { sendMessage(nextMessage); });
        }
    });
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    thread_->start();
}

void ChatController::cancelCurrentTurn() {
    if (!busy_ || activeTurnId_.isEmpty()) return;
    if (activeCancellation_) activeCancellation_->request_stop();
    (void)turnCoordinator_.cancel(activeTurnId_.toStdString());
    emit assistantResponseCancelled();
    setStatus(QStringLiteral("Текущий ответ отменяется; новый запрос будет обработан после остановки текущего вызова."));
}

void ChatController::clearHistory() {
    if (busy_) return;
    if (engine_) engine_->reset();
    messages_.clear();
    emit messagesChanged();
    const bool removed = historyPath_.isEmpty() ||
        !QFile::exists(historyPath_) || QFile::remove(historyPath_);
    setStatus(removed
        ? QStringLiteral("История диалога очищена.")
        : QStringLiteral("История очищена в интерфейсе, но файл на диске удалить не удалось."));
}

void ChatController::setStatus(QString value) {
    if (status_ == value) return;
    status_ = std::move(value);
    emit statusChanged();
}

void ChatController::setBusy(bool value) {
    if (busy_ == value) return;
    busy_ = value;
    publishRuntimeHeartbeat(false, false);
    emit busyChanged();
}
