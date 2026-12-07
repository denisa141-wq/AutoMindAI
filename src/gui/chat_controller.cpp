#include "chat_controller.hpp"

#include "ai/conversation_engine.hpp"
#include "ai/local_knowledge_store.hpp"
#include "ai/openai_compatible_provider.hpp"
#include "ai/qt_http_transport.hpp"

#include <QMetaObject>
#include <QProcessEnvironment>
#include <QSettings>
#include <QThread>
#include <QVariantMap>
#include <QPointer>

#include <filesystem>
#include <utility>

ChatController::ChatController(QString configPath, QObject* parent)
    : QObject(parent) {
    QSettings settings(configPath, QSettings::IniFormat);
    automind::ai::OpenAICompatibleSettings providerSettings;
    providerSettings.base_url = settings.value(
        QStringLiteral("ai.base_url"),
        QStringLiteral("https://api.openai.com/v1")).toString().toStdString();
    providerSettings.model = settings.value(
        QStringLiteral("ai.model"),
        QStringLiteral("gpt-4o-mini")).toString().toStdString();
    providerSettings.api_key = QProcessEnvironment::systemEnvironment()
        .value(QStringLiteral("AUTOMINDAI_API_KEY")).toStdString();

    if (providerSettings.api_key.empty()) {
        setStatus(QStringLiteral("AI не настроен: задай переменную окружения AUTOMINDAI_API_KEY. Ключ не хранится в файле настроек."));
        return;
    }

    auto memory = std::make_shared<automind::ai::LocalKnowledgeStore>(
        std::filesystem::path(configPath.toStdString()).parent_path() / "data" / "memory.bin");
    auto knowledge = std::make_shared<automind::ai::LocalKnowledgeStore>(
        std::filesystem::path(configPath.toStdString()).parent_path() / "data" / "knowledge.bin");
    const auto memoryLoad = memory->load();
    const auto knowledgeLoad = knowledge->load();
    if (!memoryLoad.success || !knowledgeLoad.success) {
        setStatus(QStringLiteral("Ошибка локальной базы: ") +
            QString::fromStdString(!memoryLoad.success ? memoryLoad.error : knowledgeLoad.error));
        return;
    }

    auto transport = std::make_shared<automind::ai::QtHttpTransport>();
    auto provider = std::make_shared<automind::ai::OpenAICompatibleProvider>(
        std::move(transport), std::move(providerSettings));
    automind::ai::ConversationSettings conversationSettings;
    conversationSettings.system_prompt =
        "Ты AutoMindAI — технический автомобильный диагностический ассистент. "
        "Отвечай по-русски, если пользователь не попросил другой язык. "
        "Разделяй измеренные данные, гипотезы и проверки. Не выдумывай параметры ЭБУ, "
        "распиновки и результаты диагностики. Для опасных операций с прошивкой требуй "
        "идентификацию блока, резервную копию и проверку питания.";
    engine_ = std::make_shared<automind::ai::ConversationEngine>(
        std::move(provider), std::move(conversationSettings), memory, knowledge);
    configured_ = true;
    setStatus(QStringLiteral("Подключённая модель: ") +
        QString::fromStdString(engine_->provider_id()) +
        QStringLiteral(". История диалога хранится в памяти до закрытия приложения."));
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

void ChatController::sendMessage(const QString& message) {
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty() || busy_) return;
    if (!engine_) {
        setStatus(QStringLiteral("Нет подключения к AI. Проверь AUTOMINDAI_API_KEY и настройки ai.base_url / ai.model."));
        return;
    }

    QVariantMap userItem;
    userItem.insert(QStringLiteral("role"), QStringLiteral("Вы"));
    userItem.insert(QStringLiteral("content"), trimmed);
    messages_.append(userItem);
    emit messagesChanged();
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
                assistantItem.insert(QStringLiteral("content"), QString::fromStdString(result.answer));
                guard->messages_.append(assistantItem);
                guard->setStatus(QStringLiteral("Ответ получен."));
            } else {
                QVariantMap errorItem;
                errorItem.insert(QStringLiteral("role"), QStringLiteral("Ошибка"));
                errorItem.insert(QStringLiteral("content"), QString::fromStdString(result.error));
                guard->messages_.append(errorItem);
                guard->setStatus(QStringLiteral("Запрос завершился ошибкой."));
            }
            emit guard->messagesChanged();
        }, Qt::QueuedConnection);
    });
    // Keep the controller busy until the worker has actually exited. This
    // prevents a second request from replacing the only tracked QThread while
    // the previous worker is still completing its shutdown.
    connect(thread_, &QThread::finished, this, [this]() {
        thread_.clear();
        setBusy(false);
    });
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    thread_->start();
}

void ChatController::clearHistory() {
    if (busy_ || !engine_) return;
    engine_->reset();
    messages_.clear();
    emit messagesChanged();
    setStatus(QStringLiteral("История диалога очищена."));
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
