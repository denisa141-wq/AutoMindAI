# Развёртывание AutoMindAI Device Gateway

Статус: сервис, контракт, opt-in DNS-SD/mDNS publisher, RFC 7662 OAuth 2.0 introspection adapter и SQLite anti-replay state реализованы; production deployment остаётся заблокирован до настройки внешнего identity/pairing issuer, TLS-сертификата и постоянного state DB.

## Компоненты

- tools/device_gateway.py — FastAPI WebSocket relay.
- tools/device_gateway_requirements.txt — runtime-зависимости. Опциональный DNS-SD/mDNS publisher — zeroconf 0.154.1 (LGPL-2.1-or-later).
- protocol/device_gateway/v1/ — общий контракт Android/C++/Python.
- Endpoint: wss://<host>:8766/v1/device-gateway/ws.

## Обязательный identity provider

Gateway намеренно не содержит тестовых, встроенных или универсальных токенов. Через переменную AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY=module:factory загружается адаптер, реализующий:

- async verify(token) -> DevicePrincipal | None;
- async authorize_target(principal, target_device_id, capability) -> bool.

DevicePrincipal содержит account_id, device_id, expires_at, capabilities и trusted. Provider должен проверить подпись/хэш токена, срок, отзыв, привязку к account/device и состояние pairing. authorize_target обязан проверить, что получатель доверенный, относится к тому же account и разрешён для запрошенной capability. Нельзя возвращать trusted=True только по факту наличия корректного токена без проверки статуса устройства.

## Готовый адаптер OAuth 2.0 Token Introspection

Файл tools/device_gateway_oauth.py предоставляет реализацию DeviceTokenVerifier
для стандартного OAuth 2.0 Token Introspection (RFC 7662). Factory для
AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY:

device_gateway_oauth:build_verifier

Обязательные настройки:

~~~sh
AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY=device_gateway_oauth:build_verifier
AUTOMINDAI_DEVICE_IDP_INTROSPECTION_URL=https://identity.example.com/oauth2/introspect
AUTOMINDAI_DEVICE_IDP_ISSUER=https://identity.example.com/
AUTOMINDAI_DEVICE_IDP_AUDIENCE=https://automindai.example.com/device-gateway
AUTOMINDAI_DEVICE_IDP_CLIENT_ID=automindai-device-gateway
AUTOMINDAI_DEVICE_IDP_CLIENT_SECRET=<secret-from-secret-manager>
~~~

Адаптер выполняет только HTTPS POST с token в form body и HTTP Basic
authentication клиента. TLS certificate verification включена, redirects
отключены, endpoint не может содержать user-info/query/fragment. Ответ
ограничен 64 KiB; сетевые ошибки, таймауты, не-JSON, oversized response,
неактивный токен и неверные claims означают отказ в доступе. Access token
не помещается в URL и не записывается в лог. Introspection выполняется при
handshake и повторно для каждого входящего сообщения; результат не кешируется,
поэтому отзыв токена виден при следующей проверке.

Introspection response обязан содержать:
- active: true;
- точные iss и aud для настроенных issuer и gateway;
- sub, целочисленные iat и exp; nbf проверяется, если присутствует;
- account_id, device_id, trusted: true;
- capabilities — непустой массив только из capability, перечисленных в
  TYPE_CAPABILITY_KIND в tools/device_gateway.py;
- target_devices — массив конкретных device ID, которым разрешена отправка.
  Wildcard и собственный device ID запрещены.

Максимальный срок access token — 24 часа. trusted и custom claims должны
возвращаться только после проверки сервером identity provider реального pairing,
статуса отзыва устройства и account membership. Gateway повторно сравнивает
capability и список target devices в уже открытой сессии; изменение grant
закрывает сессию. Target дополнительно должен быть онлайн, доверенным и
принадлежать тому же account.

Адаптер не создаёт пользователей, не выполняет pairing и не выдаёт токены:
это остаётся обязанностью внешнего Authorization Server. До его настройки,
выпуска отдельных device tokens и установки TLS certificate/private key
production запуск по-прежнему запрещён. Для production следует хранить
client secret в secret manager или защищённом environment file, доступном
только сервисному пользователю.

Зависимость httpx добавлена в tools/device_gateway_requirements.txt.
Проверки адаптера выполняются через tests/test_device_gateway_oauth.py.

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

# Необязательно: автоматическое обнаружение шлюза агентами в той же LAN.
# Включать только при bind на LAN-интерфейс и корректном WSS/TLS сертификате.
AUTOMINDAI_DEVICE_GATEWAY_MDNS_ENABLED=true
AUTOMINDAI_DEVICE_GATEWAY_MDNS_ADDRESSES=192.168.1.20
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

## Локальное обнаружение агентов

mDNS/DNS-SD по умолчанию выключен. Для включения установите
AUTOMINDAI_DEVICE_GATEWAY_MDNS_ENABLED=true и перечислите конкретные приватные
IPv4 интерфейсы в AUTOMINDAI_DEVICE_GATEWAY_MDNS_ADDRESSES. Loopback, link-local,
multicast, unspecified и публичные адреса отвергаются. Gateway публикует только
стабильный node/device ID, роль gateway, протокол 1, allowlisted capabilities,
WSS endpoint path и SHA-256 отпечаток leaf TLS certificate. Токены, аккаунты,
пароли и содержимое памяти не публикуются.

Объявление создаётся только при жизненном цикле реально запущенного Gateway;
на shutdown запись снимается. Это не включает анонимный доступ: Android/DevAgent
всё равно должны пройти штатную pairing/authentication и target authorization
через существующий gateway. mDNS сам по себе не является доверенным источником.
Адреса/маршрутизаторы должны пропускать multicast DNS (UDP 5353) в соответствующем
локальном сегменте. Обычный роутер не переносит mDNS через подсети.

Новая служба использует общий контракт
protocol/agent_discovery/v1/service-advertisement.schema.json. Rust scanner
может найти объявление и показать endpoint, но не отправляет токен и не
подключается к нему автоматически в этой версии. Android NsdManager и DevAgent
должны быть подключены к этому же контракту, а discovered route допускается в
клиент только после проверки сохранённого доверия и сертификата.

## События DevAgent и торгового агента

В protocol/device_gateway/v1 добавлены две capability, которые не выдаются
автоматически:
- agent.collaboration — agent.status, agent.capabilities,
  agent.knowledge.proposal, agent.validation.result;
- trading.paper — trading.market.snapshot, trading.signal,
  trading.risk.decision, trading.paper.fill.

Все эти сообщения принимаются только как event и должны проходить существующую
проверку pairing, доверия, account boundary, target authorization, TTL,
idempotency, sequence и rate limits. В v1 нет сообщения для live order placement,
вывода средств, передачи API-ключей или shell/code execution.

Payload-схемы:
- protocol/agent_collaboration/v1/agent-event.schema.json
- protocol/trading_agent/v1/paper-event.schema.json

Добавление типов в общий протокол ещё не означает, что торговый агент уже
подключён к WSS: Rust WSS client, получение market feed и обмен событиями будут
отдельным этапом. Capability должна быть явно назначена pairing/identity
provider только доверенным агентам.


## Проверенные security references

- RFC 7662 — OAuth 2.0 Token Introspection: https://datatracker.ietf.org/doc/html/rfc7662
- RFC 8725 — JSON Web Token Best Current Practices: https://datatracker.ietf.org/doc/html/rfc8725
- OWASP WebSocket Security Cheat Sheet: https://cheatsheetseries.owasp.org/cheatsheets/WebSocket_Security_Cheat_Sheet.html


## Постоянное anti-replay хранилище

Для production Device Gateway обязателен параметр:

~~~sh
AUTOMINDAI_DEVICE_GATEWAY_STATE_DB=/var/lib/automindai/device-gateway/state.sqlite3
~~~

Создайте отдельный каталог с правами только для сервисного пользователя (0700),
а файл базы создаётся с правами 0600. Путь должен быть абсолютным; symlink,
:memory: и каталог с group/world permissions отклоняются. Gateway использует
SQLite WAL и synchronous FULL. При отсутствии state DB production startup
отказывается запускаться.

В одной транзакции BEGIN IMMEDIATE сохраняются:
- последний принятый sequence каждого device;
- idempotency key и срок его действия;
- sliding-window rate-limit timestamps.

Это сохраняет защиту от повторов и последовательность после перезапуска и
между несколькими процессами на одном сервере. SQLite database должна находиться
на локальной файловой системе; NFS и общая база между разными хостами не
поддерживаются. Это хранилище anti-replay не является offline message queue:
relay по-прежнему доставляет сообщения только онлайн-устройствам. Durable
Android outbox и серверная очередь offline-сообщений остаются отдельными задачами.


## Проверка идентичности Gateway в handshake

После TLS и проверки pairing server отправляет gateway.session.ready с
gateway_node_id. Android client сравнивает его с Device ID, сохранённым для
конкретного WSS route, и отдельно сверяет собственный device_id, protocol,
session_id и next_sequence. При несовпадении route отклоняется до отправки
федеративных сообщений. Это обнаруживает неверно настроенный endpoint или
не тот Gateway за доверенным URL; сам URL по-прежнему должен быть введён
пользователем как доверенный WSS endpoint с валидным TLS сертификатом.


## WebSocket Origin allowlist

Нативный Android-клиент не отправляет Origin header. Если Gateway используется
браузерными клиентами, задайте точный список origin:

~~~sh
AUTOMINDAI_DEVICE_GATEWAY_ALLOWED_ORIGINS=https://app.example.com,https://admin.example.com
~~~

Сравнение выполняется по полному значению scheme + host + port. Wildcard,
substring matching и неуказанные browser origins запрещены. Если переменная
пуста, любые запросы с Origin отклоняются; native WSS-клиенты без Origin
продолжают работать. Это дополняет bearer authentication, но не заменяет TLS.


## Ограничение размера WebSocket сообщений

Размер сериализованного WebSocket frame ограничен 64 KiB; payload — 48 KiB,
чтобы оставить место для envelope metadata. Ограничение действует на Android
client и сервере, oversized frames отклоняются.
