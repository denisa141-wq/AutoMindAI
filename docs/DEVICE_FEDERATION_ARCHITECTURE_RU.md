# Федеративная сеть установок AutoMindAI

Статус: целевая архитектура принята; реализация сетевого mesh и сквозные проверки ещё не завершены.
Дата фиксации: 2026-12-27.

## 1. Основное требование

Каждая установка AutoMindAI — Android, Windows, Linux, сервер, desktop Qt или отдельный агент — является самостоятельным узлом единой доверенной сети.

DevAgent/основной оркестратор — предпочтительный логический маршрутизатор и координатор, но не центральная точка отказа. Если он выключен, недоступен, перегружен или изолирован, разрешённые узлы продолжают обмениваться данными напрямую или через доступные альтернативные узлы/транспорты.

Android остаётся временной основной пользовательской платформой и control surface. Это не делает Android обязательным сетевым шлюзом: компьютерные и серверные установки должны иметь возможность общаться без телефона.

## 2. Сетевые роли

- **Android Primary Home:** пользовательский интерфейс, локальные данные телефона, разрешения, pairing UI, просмотр сети, управление политиками обмена.
- **DevAgent / Orchestrator:** предпочтительная маршрутизация, планирование, распределение задач, сводка состояния и координация синхронизации.
- **Peer Node:** любая другая установка AutoMindAI, способная аутентифицировать узлы, публиковать свои возможности и обмениваться разрешёнными сообщениями.
- **Service Node:** специализированная служба (LLM, Faster-Whisper, Qwen3-TTS, PostgreSQL/Qdrant, backup, UE5 host). Не получает автоматически права управления всей сетью.
- **Relay / Rendezvous Node:** вспомогательный узел для обнаружения и доставки сообщений, когда прямое соединение невозможно. Relay не должен читать содержимое end-to-end зашифрованных payloads.

Одна установка может совмещать несколько ролей. Роль не даёт дополнительных полномочий без отдельного разрешения.

## 3. Маршрутизация и отказоустойчивость

При отправке сообщения маршрутизатор выбирает путь по следующему порядку:

1. DevAgent/основной оркестратор, если он доступен, авторизован и объявляет подходящую возможность.
2. Прямое соединение отправитель → получатель (LAN, VPN или иной явно разрешённый транспорт).
3. Доступный доверенный relay/rendezvous узел.
4. Локальная durable outbox: сообщение сохраняется в зашифрованной очереди и доставляется после восстановления связи.

Нельзя бесконечно ждать основной агент. Должны быть короткие таймауты обнаружения/соединения, circuit breaker и ограниченный backoff. Сетевой маршрут и идентичность получателя разделены: смена маршрута не меняет адресата и не расширяет разрешения.

Когда DevAgent возвращается, он может получить подписанные статусы узлов и согласовать очередь/состояние, но не должен дублировать уже доставленные команды. Для команд применяются уникальный message_id, idempotency key, срок действия и подтверждение результата.

## 4. Обнаружение узлов и установление доверия

- LAN discovery через mDNS/DNS-SD или локальный broadcast — только механизм обнаружения, не аутентификация.
- Для удалённых сетей — явный rendezvous/relay endpoint или пользовательски настроенный VPN.
- Новая установка получает уникальный device_id и ключевую пару устройства.
- Pairing выполняется через QR/короткий код с подтверждением на обеих сторонах либо через уже доверенный администраторский узел.
- Сертификаты/ключи отзываются; у каждого узла есть состояние trusted, pending, revoked.
- Неизвестный узел не может отправлять команды, читать память или объявлять себя агентом.
- Смена IP, hostname или маршрута не должна создавать новую личность устройства.

## 5. Транспорт

Транспорт выбирается адаптером, не бизнес-логикой:

- WSS/TLS 1.3 — совместимый основной транспорт для control/messages и сетей с NAT.
- QUIC — перспективный peer transport для multiplexing и устойчивого переключения сети, если доступна проверенная библиотека.
- gRPC — внутренние вызовы между сервисами и потоковые API; не обязательный транспорт для каждого мобильного peer.
- LAN discovery — mDNS/DNS-SD; не пересылать payloads через discovery.
- Loopback IPC — только для локального Qt ↔ UE5 Companion и локальных сервисов.

Текущий Qt CompanionServer намеренно слушает только loopback и обслуживает одного локального UE5 companion. Его нельзя просто перевести на 0.0.0.0 ради сетевой федерации. Для федерации нужен отдельный Device Gateway с TLS, pairing, авторизацией и rate limits; он может передавать только allowlisted presentation-события в существующий loopback CompanionServer.

## 6. Формат сообщения

Все сетевые сообщения должны иметь версионируемую оболочку:

~~~json
{
  "protocol": 1,
  "message_id": "uuid",
  "idempotency_key": "uuid",
  "source_device_id": "device-a",
  "target": { "device_id": "device-b" },
  "kind": "event",
  "type": "memory.note.updated",
  "created_at": "2026-12-27T00:00:00Z",
  "expires_at": "2026-12-28T00:00:00Z",
  "sequence": 42,
  "capability": "memory.sync",
  "payload_encryption": "e2e-v1",
  "payload": {}
}
~~~

Схема иллюстративная. Реальные поля, типы, подписи, сериализация и миграции должны быть определены в общем protocol package и покрыты contract tests. Не использовать произвольный тип команд.

## 7. Синхронизация данных

- Каждая установка сохраняет свои данные локально и продолжает работу offline.
- Синхронизация — отдельная разрешаемая capability и отдельная политика для каждого класса данных.
- Для заметок/записей: идентификатор объекта, owner device, revision, updated_at, tombstone и provenance.
- Для параллельных правок: детерминированное разрешение конфликтов либо сохранение обеих версий с явным merge; нельзя молча терять данные.
- Для append-only событий: per-device monotonic sequence и дедупликация по message_id.
- Для состояния, которое допускает объединение, можно применить CRDT после выбора и тестирования конкретного типа; не внедрять CRDT для всех данных без необходимости.
- Удаление должно синхронизировать tombstone, а политика retention — учитывать офлайн-узлы и отзыв доступа.
- Крупные файлы передавать отдельным chunked transfer протоколом с hash, resume и ограничением размера; метаданные и бинарные файлы имеют разные ACL.
- Семантические embeddings/Qdrant — производная копия, которую можно перестроить из разрешённых исходных записей, а не единственный источник истины.

## 8. Безопасность и границы полномочий

- TLS для транспорта и end-to-end encryption для приватных payloads, когда relay/маршрутизатор не должен читать данные.
- Авторизация capability-based: например chat.exchange, memory.read, memory.write, model.infer, avatar.present, diagnostics.read, file.transfer.
- Default deny. Pairing не означает автоматическое разрешение на чтение всей памяти или управление ECU.
- Разделить идентичность устройства, пользователя и агента.
- Секреты хранить в Android Keystore/OS credential store; никогда не передавать API keys между peers как обычные поля.
- Команды DevAgent/агентов — только типизированные, ограниченные схемой, с timeout, cancellation, audit trail и отдельной политикой.
- Никаких удалённых shell, arbitrary code execution, произвольных файловых путей или ECU write-команд через общий mesh.
- Для автомобильной диагностики по умолчанию read-only; опасные операции остаются за отдельными safety gate и явным пользовательским подтверждением.
- Rate limits, replay protection, message size limits, expiry, revocation, audit log и защита от циклической маршрутизации обязательны.

## 9. Состояния доступности и автономная работа

Узел публикует heartbeat, версию протокола, набор capabilities, ограничения ресурсов и сетевое состояние. Не публикуются секреты, содержимое личной памяти и лишняя телеметрия.

Состояния: online, degraded, offline, pairing_required, revoked. Статус online не является доказательством доступности каждой функции: capability health проверяется отдельно.

При потере сети:
- локальный диалог и локальная память продолжают работать;
- исходящие события помещаются в ограниченную зашифрованную очередь;
- устаревшие команды с истёкшим expires_at не исполняются;
- при восстановлении связи выполняются дедупликация, доставка и reconciliation;
- пользователь видит, какие данные синхронизированы, ожидают отправки или конфликтуют.

## 10. Этапы реализации

1. **P0 — контракт:** общий C++/Kotlin protocol schema, device identity, capability model, message envelope, compatibility tests.
2. **P1 — LAN peers:** pairing, mDNS discovery, WSS/TLS direct peer transport, heartbeat и текстовые сообщения Android ↔ desktop.
3. **P2 — агент как предпочтительный router:** маршрутизация через DevAgent, timeout/circuit breaker, direct peer fallback и тест остановки агента.
4. **P3 — durable sync:** outbox/inbox, acknowledgements, deduplication, offline queues, conflict handling для заметок.
5. **P4 — relay/NAT traversal:** optional relay, end-to-end encryption, reconnect и мобильная смена Wi-Fi/сотовой сети.
6. **P5 — сервисы:** LLM/STT/TTS/UE5/Qt capability discovery и ограниченный вызов сервисов через сеть.
7. **P6 — hardening:** threat model, fuzzing, replay/DoS tests, key rotation/revocation, multi-device soak tests.

## 11. Критерии приёмки

- Две установки обмениваются сообщениями через DevAgent.
- После остановки DevAgent те же разрешённые узлы обмениваются сообщениями напрямую.
- Если direct path недоступен, используется разрешённый relay либо durable queue.
- После восстановления сети нет потери подтверждённых сообщений и повторного исполнения неидемпотентных команд.
- Неавторизованный/отозванный peer не получает доступ.
- Изменения IP и кратковременная смена Wi-Fi/мобильной сети не ломают identity.
- Синхронизация конфликтующих заметок не теряет версии.
- Android, Windows/Linux и сервер используют совместимые версии протокола.
- Нельзя считать федерацию готовой по наличию документа или компиляции: нужны интеграционные тесты на двух и более реальных установках.

## 12. Текущий статус

На момент фиксации:
- Android является временным primary home.
- Существующий CompanionServer — loopback-only локальный транспорт Qt ↔ UE5 Companion; это не сетевой mesh и не multi-device gateway.
- Android AvatarRelayClient — отдельный клиентский контур для avatar relay; он не реализует peer federation.
- Общий Device Gateway relay, WebSocket protocol, DNS-SD/mDNS discovery publisher, RFC 7662 OAuth 2.0 introspection adapter и SQLite anti-replay state реализованы. Для production ещё нужны внешний pairing/identity issuer и TLS certificate/key; durable offline outbox, E2E, desktop peer clients и multi-install sync остаются незавершёнными.
- Этот документ фиксирует архитектурные требования и критерии проверки, а не утверждает готовность функций.

## 13. Реализация первого контура (2026-12-27)

Добавлен общий protocol v1 package:
- `protocol/device_gateway/v1/device-message.schema.json` — строгая JSON Schema оболочки сообщения;
- `protocol/device_gateway/v1/gateway-session.schema.json` — контракт установления сессии, передачи и ACK;
- `protocol/device_gateway/v1/capabilities.json` — allowlist возможностей и запрещённых операций.

В C++20 добавлены `src/sync/device_gateway_protocol.*`: проверка версии, идентификаторов, типа/возможности, срока действия, sequence, размера payload, TLS, аутентификации источника, capability grant и циклов маршрутизации. `choose_gateway_route` выбирает orchestrator → direct peer → relay → durable outbox. Это policy/core, не сетевой сервер.

В Android добавлены `DeviceFederationProtocol`, `DeviceFederationClient`, постоянный installation device_id, отдельный AES-GCM Android Keystore alias для pairing token и экран настройки трёх WSS-маршрутов. Клиент пробует trusted orchestrator, затем явно настроенные direct peers и relay. При потере маршрута после установления сессии переходит к следующему кандидату. Gateway выдаёт стартовый `next_sequence`; входящие сообщения проверяются по протоколу, session, target, TTL, sequence, capability/type, idempotency и hop path.

Добавлен `tools/device_gateway.py` — fail-closed FastAPI WebSocket relay. Он требует внедрённый identity provider (`verify` + `authorize_target`), проверяет pairing и capability перед приёмом/маршрутизацией каждого сообщения, повторно валидирует token в сессии, применяет лимит соединений и 120 сообщений/минуту на устройство, ограничивает payload и маршрут, пересылает только доверенным peer того же account и возвращает ACK. Запуск без TLS cert/key и identity provider запрещён. Gateway хранит только живые соединения и краткосрочную дедупликацию в памяти.

Границы текущей реализации:
- Серверный Device Gateway relay и endpoint WebSocket реализованы, добавлен RFC 7662 OAuth 2.0 Token Introspection adapter. Gateway не развернут: требуется настроить внешний production identity-provider / pairing issuer и TLS certificate/key; без этих настроек он намеренно закрывает подключения.
- Ввод endpoint вручную; mDNS/DNS-SD discovery пока не подключён.
- Текущий Android client использует TLS транспорт и bearer pairing token. E2E encryption не реализовано и `e2e-v1` намеренно отклоняется.
- Android durable outbox/inbox и гарантированная доставка офлайн ещё не подключены. Серверный relay пересылает только онлайн-получателям и отвечает `offline`, если peer не подключён. Существующий C++ `DurableSyncQueue` относится к подписанным sync events и не считается автоматической очередью нового gateway envelope.
- Desktop Qt/Windows/Linux peer client и интеграция DevAgent как работающего router ещё не подключены.
- Прямой fallback клиента работает при недоступности текущего WSS endpoint только для заранее настроенных и доверенных WSS endpoints; message-level retry при ответе `offline` и автоматический mesh discovery пока не подключены.
- C++ validation core получает результат TLS/auth/capability проверки от внешнего transport/identity слоя; сам по себе не аутентифицирует peer и не парсит JSON payload.

Текущая готовность: общий контракт и policy, серверный relay, Android client/config UI, mDNS discovery publisher и RFC 7662 introspection adapter реализованы. Production federation остаётся INTEGRATION_REQUIRED до настройки внешнего identity/pairing issuer и TLS, реализации durable delivery, E2E и multi-install tests.

Дополнительная граница Android v1: соединение пока принадлежит экрану DeviceNetworkActivity и закрывается при уничтожении Activity. Общий app-scoped runtime/foreground service, автопереподключение при запуске приложения и API для модулей (Chat/Knowledge/Avatar/Voice) являются следующим этапом интеграции; сейчас нельзя считать, что все Android-модули уже отправляют события через Gateway.


## Android application-scoped module runtime (2026-12-27)

Added `AutoMindAIApplication` and `DeviceFederationRuntime`: a single OkHttp WSS client now belongs to the application process rather than `DeviceNetworkActivity`. The runtime restores a previously paired session on app process startup when encrypted token and explicit WSS routes are configured. Closing the settings screen no longer disconnects the session. Modules subscribe through a typed event bus (`CHAT`, `KNOWLEDGE`, `AVATAR`, `VOICE`, `MODEL`, `SYSTEM`); message types are isolated by module allowlists. Outgoing messages are created with per-session sequence allocation under one lock to prevent concurrent modules creating sequence gaps.

Chat can explicitly send to the configured target device and receive `chat.message`. Avatar state and speech start/end presentation events can be published to that target. Knowledge sync is opt-in and disabled by default; when enabled, local note upserts/tombstones are sent to the configured target and an application-scoped `KnowledgeFederationAdapter` persists incoming notes even when the Knowledge screen is closed. Remote notes are stored with source-device/origin-note identity. SQLite schema v2 adds origin columns and a unique origin index through a data-preserving migration. Transport is TLS only; knowledge note payloads do not have end-to-end encryption.

Chat UI presentation is currently subscribed while `MainActivity` is alive; a durable chat inbox is not yet implemented. Avatar/Voice state events are presentation hints, not streamed audio or full remote avatar replication. The runtime is application-process scoped, not a foreground service. It survives Activity navigation but Android may stop the app process in the background; automatic always-on/background delivery, durable outbox, and offline queue remain future work. A disconnected send is rejected and local knowledge data remains stored.
