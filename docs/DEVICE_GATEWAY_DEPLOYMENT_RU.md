# Развёртывание AutoMindAI Device Gateway

Статус: сервис и контракт реализованы; production deployment заблокирован отсутствием identity provider/pairing issuer и TLS-сертификата.

## Компоненты

- tools/device_gateway.py — FastAPI WebSocket relay.
- tools/device_gateway_requirements.txt — runtime-зависимости.
- protocol/device_gateway/v1/ — общий контракт Android/C++/Python.
- Endpoint: wss://<host>:8766/v1/device-gateway/ws.

## Обязательный identity provider

Gateway намеренно не содержит тестовых, встроенных или универсальных токенов. Через переменную AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY=module:factory загружается адаптер, реализующий:

- async verify(token) -> DevicePrincipal | None;
- async authorize_target(principal, target_device_id, capability) -> bool.

DevicePrincipal содержит account_id, device_id, expires_at, capabilities и trusted. Provider должен проверить подпись/хэш токена, срок, отзыв, привязку к account/device и состояние pairing. authorize_target обязан проверить, что получатель доверенный, относится к тому же account и разрешён для запрошенной capability. Нельзя возвращать trusted=True только по факту наличия корректного токена без проверки статуса устройства.

## Запуск

1. Создать изолированное Python venv.
2. Установить tools/device_gateway_requirements.txt.
3. Подготовить production provider и TLS certificate/private key.
4. Выдать каждому устройству отдельный pairing token, привязанный к его device_id.
5. Установить переменные окружения:

~~~sh
AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY=your_identity_provider:build_verifier
AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT=/etc/automindai/tls/fullchain.pem
AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY=/etc/automindai/tls/private.key
AUTOMINDAI_DEVICE_GATEWAY_NODE_ID=gateway-server
AUTOMINDAI_DEVICE_GATEWAY_HOST=0.0.0.0
AUTOMINDAI_DEVICE_GATEWAY_PORT=8766
AUTOMINDAI_DEVICE_GATEWAY_MAX_CONNECTIONS=32
~~~

6. Запустить python tools/device_gateway.py под отдельным непривилегированным системным пользователем. Открыть firewall только на WSS endpoint. Private key и environment file должны читаться только сервисным пользователем.

Сервис отказывается запускаться без provider и TLS cert/key. В текущей рабочей среде FastAPI/Uvicorn не установлены; их установка в системный Python не выполнялась. Сервис не запускался и не опубликован в сеть.

## Безопасность и ограничения v1

- Аутентификация выполняется до accept; токен повторно проверяется во время сессии.
- Требуется WSS/TLS. Клиент передаёт bearer token в HTTP Upgrade header и X-AutoMindAI-Device.
- Allowlist типов/полномочий, default deny, target authorization, expiry, idempotency, contiguous sequence, hop limit, route-loop detection и 120 сообщений/минуту на устройство.
- Неизвестные команды, shell, произвольные файловые операции, выполнение кода и ECU write/flash отсутствуют в протоколе.
- Payload сейчас защищён транспортным TLS. End-to-end encryption не реализовано.
- Relay пересылает сообщения только онлайн-узлам того же account. При offline получателе возвращается offline; durable server queue и Android outbox ещё не реализованы.
- Peer registry, sequence и idempotency cache в текущем сервисе находятся в памяти. После перезапуска gateway активные сессии теряются; нужна последующая интеграция с PostgreSQL/устойчивым хранилищем.
- Для высокой доступности нужны общий identity provider, распределённый peer registry и shared deduplication store; один процесс Gateway не является production HA.

## Проверки

tests/test_device_gateway.py проверяет аутентификацию, TLS fail-closed, маршрутизацию, межаккаунтную изоляцию, дубли, replay/sequence, лимиты payload и route path через fake WebSocket/provider. Эти тесты не заменяют реальный TLS deployment, нагрузочные тесты или проверку на двух физических установках.