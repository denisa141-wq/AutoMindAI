#include "chat_controller.hpp"

#include "ai/conversation_engine.hpp"
#include "ai/local_knowledge_store.hpp"
#include "ai/hybrid_model_provider.hpp"
#include "ai/openai_compatible_provider.hpp"
#include "ai/qt_http_transport.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSettings>
#include <QThread>
#include <QVariantMap>
#include <QPointer>

#include <filesystem>
#include <utility>
#include <vector>

namespace {
constexpr qsizetype kMaxHistoryFileBytes = 8 * 1024 * 1024;
constexpr int kMaxHistoryMessages = 40;
constexpr int kMaxMessageCharacters = 1024 * 1024;

} // namespace

ChatController::ChatController(QString configPath, QObject* parent)
    : QObject(parent), configPath_(std::move(configPath)) {
    const QString appDataDirectory =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    historyPath_ = appDataDirectory.isEmpty()
        ? QString{}
        : QDir(appDataDirectory).filePath(QStringLiteral("data/chat_history.json"));
    const bool historyLoaded = loadHistory();

    QSettings settings(configPath_, QSettings::IniFormat);
    const bool cloudFallbackRequested = settings.value(
        QStringLiteral("ai.allow_cloud_fallback"), false).toBool();

    automind::ai::OpenAICompatibleSettings localSettings;
    localSettings.base_url = settings.value(
        QStringLiteral("ai.local_base_url"),
        QStringLiteral("http://127.0.0.1:11434/v1")).toString().toStdString();
    localSettings.model = settings.value(
        QStringLiteral("ai.local_model"),
        QStringLiteral("qwen2.5:7b")).toString().toStdString();

    automind::ai::OpenAICompatibleSettings cloudSettings;
    cloudSettings.base_url = settings.value(
        QStringLiteral("ai.cloud_base_url"),
        QStringLiteral("https://api.openai.com/v1")).toString().toStdString();
    cloudSettings.model = settings.value(
        QStringLiteral("ai.cloud_model"),
        QStringLiteral("gpt-4o-mini")).toString().toStdString();
    cloudSettings.api_key = QProcessEnvironment::systemEnvironment()
        .value(QStringLiteral("AUTOMINDAI_API_KEY")).toStdString();
    cloudProviderAvailable_ = !cloudSettings.api_key.empty() &&
        !cloudSettings.base_url.empty() && !cloudSettings.model.empty();
    cloudFallbackEnabled_ = cloudFallbackRequested && cloudProviderAvailable_;

    if (localSettings.base_url.empty() || localSettings.model.empty()) {
        setStatus(QStringLiteral("Некорректные настройки локального AI: ai.local_base_url и ai.local_model обязательны."));
        return;
    }

    if (appDataDirectory.isEmpty()) {
        setStatus(QStringLiteral("Не удалось определить пользовательскую папку данных для памяти AutoMindAI."));
        return;
    }
    const QString memoryDataDirectory = QDir(appDataDirectory).filePath(QStringLiteral("data"));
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
    auto memory = std::make_shared<automind::ai::LocalKnowledgeStore>(
        memoryDataPath / "memory.bin");
    auto knowledge = std::make_shared<automind::ai::LocalKnowledgeStore>(
        memoryDataPath / "knowledge.bin");
    const auto memoryLoad = memory->load();
    const auto knowledgeLoad = knowledge->load();
    if (!memoryLoad.success || !knowledgeLoad.success) {
        setStatus(QStringLiteral("Ошибка локальной базы: ") +
            QString::fromStdString(!memoryLoad.success ? memoryLoad.error : knowledgeLoad.error));
        return;
    }

    auto transport = std::make_shared<automind::ai::QtHttpTransport>();
    auto localProvider = std::make_shared<automind::ai::OpenAICompatibleProvider>(
        transport, std::move(localSettings));
    std::shared_ptr<automind::ai::IModelProvider> cloudProvider;
    if (cloudProviderAvailable_) {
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
    engine_ = std::make_shared<automind::ai::ConversationEngine>(
        hybridProvider_, std::move(conversationSettings), memory, knowledge);
    configured_ = true;
    restoreEngineHistory();
    setStatus(QStringLiteral("Hybrid AI настроен: локальная модель ") +
        QString::fromStdString(settings.value(QStringLiteral("ai.local_model"),
            QStringLiteral("qwen2.5:7b")).toString().toStdString()) +
        QStringLiteral(" через Ollama. Облачный резерв ") +
        (cloudFallbackEnabled_ && cloudProviderAvailable_
            ? QStringLiteral("разрешён.") : QStringLiteral("выключен.")) +
        QStringLiteral(" Доступность Ollama будет проверена при первом запросе; история хранится локально."));
    if (!historyLoaded) setStatus(status_ + QStringLiteral(" Предыдущий файл истории повреждён или недоступен."));
}

ChatController::~ChatController() {
    if (thread_ && thread_->isRunning()) {
        thread_->requestInterruption();
        thread_->wait();
    }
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

bool ChatController::setCloudFallbackEnabled(bool enabled) {
    if (busy_ || !hybridProvider_) return false;
    if (enabled && !cloudProviderAvailable_) {
        setStatus(QStringLiteral("Облачный резерв недоступен: задай AUTOMINDAI_API_KEY. Ключ хранится только в переменной окружения."));
        return false;
    }
    QSettings settings(configPath_, QSettings::IniFormat);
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
        ? QStringLiteral("Локальная модель остаётся основной. При её сбое запрос может быть отправлен в облако.")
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
        const auto content = item.value(QStringLiteral("content")).toString();
        if (content.isEmpty() || content.size() > kMaxMessageCharacters) return false;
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
    const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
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
    if (trimmed.isEmpty() || busy_) return;
    if (!engine_) {
        setStatus(QStringLiteral("Локальный AI не инициализирован. Проверь ai.local_base_url и ai.local_model."));
        return;
    }

    QVariantMap userItem;
    userItem.insert(QStringLiteral("role"), QStringLiteral("Вы"));
    userItem.insert(QStringLiteral("content"), trimmed);
    messages_.append(userItem);
    while (messages_.size() > kMaxHistoryMessages) messages_.removeAt(0);
    emit messagesChanged();
    if (!saveHistory()) setStatus(QStringLiteral("Не удалось сохранить историю чата на диск."));

    setBusy(true);
    setStatus(QStringLiteral("Ожидание ответа модели…"));

    const QPointer<ChatController> guard(this);
    const auto engine = engine_;
    thread_ = QThread::create([guard, engine, trimmed]() {
        const auto result = engine->send(trimmed.toStdString());
        if (!guard) return;
        QMetaObject::invokeMethod(guard, [guard, result]() {
            if (!guard) return;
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
                // Keep the submitted user turn in restored context after a failed request.
                guard->restoreEngineHistory();
                guard->setStatus(QStringLiteral("Запрос завершился ошибкой."));
            }
            emit guard->interactionModeChanged();
            emit guard->messagesChanged();
        }, Qt::QueuedConnection);
    });
    connect(thread_, &QThread::finished, this, [this]() {
        thread_.clear();
        setBusy(false);
    });
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    thread_->start();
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
    emit busyChanged();
}
