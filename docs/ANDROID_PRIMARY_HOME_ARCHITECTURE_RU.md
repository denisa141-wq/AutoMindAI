# Android — временная основная платформа AutoMindAI

Статус решения: принято 2026-12-27.

## Архитектурное решение

На текущем этапе Android-приложение становится основной пользовательской оболочкой и центральной точкой управления AutoMindAI. Через него пользователь запускает диалог, голосовые сценарии, работу с памятью, аватаром, диагностическими функциями и подключёнными сервисами.

Это временный приоритет платформы, а не отказ от кроссплатформенной архитектуры. Android становится главным входом и управляющим контуром; остальные компоненты остаются подключаемыми исполнителями и специализированными средами.

## Роли компонентов

| Компонент | Роль в целевой архитектуре | Ограничение |
|---|---|---|
| Android app | Основной UI, пользовательские разрешения, настройки, сессии, локальная память, маршрутизация запросов и управление подсистемами | Не считать телефон без проверки способным запускать любую крупную модель локально |
| Android local runtime | Локальные модели и обработка, если аппаратный профиль, память, температура и батарея позволяют | Перед запуском проверять RAM, ABI, ускоритель, свободное место и тепловой режим; иметь отказоустойчивый fallback |
| AI/model services | LLM Gateway, локальный сервер модели или явно разрешённый удалённый вычислительный backend | Провайдер-независимый API; облако выключено по умолчанию; никаких секретов в APK/репозитории |
| Speech services | Faster-Whisper для STT и Qwen3-TTS 1.7B для синтеза, локально или на подключённом вычислительном узле | Не считать интегрированными до реального end-to-end теста и проверки потокового аудио |
| Memory | SQLite на Android для локальной памяти; PostgreSQL/Qdrant как подключаемые сервисы синхронизации и семантического поиска | Offline-first; синхронизация явная/настраиваемая, шифрование и контроль удаления обязательны |
| Avatar relay | Авторизованный WSS транспорт состояний, эмоций и речевых событий между Android и avatar host | Только allowlisted presentation events; никакого произвольного выполнения команд |
| UE5.6 avatar host | 3D-рендер, rig, анимация, материалы, lip-sync и тяжёлая графика на совместимом ПК/вычислительном узле | Не утверждать, что UE5.6 Editor Runtime или Android packaging проверены без соответствующей сборки и устройства |
| Desktop Qt | Существующий companion/операторская и интеграционная среда; может выполнять тяжёлые задачи и связывать UE5 | Сохранять совместимость; не удалять и не переписывать в рамках переноса основного UI на Android |
| AutoMindAI DevAgent | Отдельный исполнитель разработки, планирования и проверенных фоновых задач | Не смешивать с Android UI и не давать ему неограниченное выполнение кода или доступ к диагностическим операциям |

## Межплатформенная сеть установок (обязательное требование)

Android — основной пользовательский дом AutoMindAI, но не сетевой монополист и не обязательный шлюз. Каждая установка на Android, Windows, Linux или сервере должна быть самостоятельным доверенным узлом и обмениваться разрешёнными данными с другими установками.

DevAgent/основной оркестратор является предпочтительным маршрутизатором и координатором, но не единственной точкой связи. При его недоступности узлы должны переключаться на прямой peer-to-peer маршрут, альтернативный доверенный relay либо сохранять сообщения в зашифрованной очереди до восстановления связи. Возврат агента не должен приводить к повторному исполнению уже доставленных команд.

Обязательны device identity, взаимное доверие/pairing, capability-based permissions, версионируемый протокол, end-to-end защита приватных payloads, дедупликация, expiry, offline outbox/inbox и безопасное разрешение конфликтов синхронизации. Обнаружение устройств само по себе не означает доверия. Нельзя открывать существующий loopback-only UE5 Companion listener в LAN/Internet.

Полная схема, fallback-порядок, контракты сообщений, границы безопасности и этапы реализации описаны в [DEVICE_FEDERATION_ARCHITECTURE_RU.md](DEVICE_FEDERATION_ARCHITECTURE_RU.md). Наличие этой спецификации не означает, что сетевой mesh уже реализован.

## Принципы работы

1. **Android-first, not Android-only.** Новые пользовательские сценарии сначала проектируются для Android. Общие протоколы и бизнес-логика остаются платформенно-независимыми.
2. **Offline-first.** Сначала доступные локальные возможности. Если ресурсов недостаточно, система сообщает причину и предлагает/использует только заранее настроенный безопасный backend.
3. **Resource-aware.** Перед запуском локальной LLM/STT/TTS оцениваются доступная RAM, свободное хранилище, CPU/GPU/NPU, температура, питание и ожидаемая нагрузка. Фоновые индексация, обучение и саморазвитие ограничиваются и выполняются в idle.
4. **No silent cloud.** Облачные вызовы выключены по умолчанию. ECU-дампы, ключи, личная память и диагностические данные не отправляются без явного выбора пользователя и понятного описания состава данных.
5. **Stable service contracts.** Android не зависит от внутренних классов Qt или UE. Между компонентами — версионированные API, WebSocket/gRPC/REST, схемы сообщений и тесты совместимости.
6. **Fail closed.** Нет авторизации, неизвестна версия протокола, превышен лимит или не прошла проверка ресурса — действие отклоняется безопасно.
7. **Preserve existing work.** Desktop Qt, DevAgent, UE5 avatar assets, skeleton, anatomy и Skin Weights не удалять и не менять из-за смены основной платформы.

## Целевая схема взаимодействия

```text
Android AutoMindAI (primary app / control plane)
  ├─ Chat + conversation orchestrator
  ├─ Local memory (SQLite) + optional sync/search services
  ├─ Resource & permission manager
  ├─ Model router
  │    ├─ local LLM runtime (when device profile permits)
  │    └─ configured model service / optional cloud fallback
  ├─ Speech router
  │    ├─ Faster-Whisper STT
  │    └─ Qwen3-TTS streaming output
  └─ authenticated WSS avatar relay
          └─ Desktop/UE5.6 avatar host (3D rendering and animation)

AutoMindAI DevAgent remains a separate controlled engineering service.
```

## Приоритеты реализации

### P0 — надёжный Android shell

- Единая навигация, состояние модулей, обработка ошибок и восстановление после process death.
- Защищённое хранение credentials в Android Keystore; никаких ключей в логах.
- Системный монитор ресурсов и единая политика выбора локального/удалённого backend.
- Единая сессия диалога, отмена запросов, таймауты и корректное закрытие потоков.

### P1 — единый AI Gateway

- Единый Android-facing интерфейс для локальной GGUF/Qwen, OpenAI-compatible локального сервера и необязательного облачного fallback.
- Streaming tokens, backpressure, cancel, retry с идемпотентностью и диагностика причины fallback.
- Общий формат сообщений и capabilities вместо привязки UI к конкретной модели.

### P2 — голосовой контур

- Русский push-to-talk/voice session с явным разрешением микрофона.
- Потоковая передача аудио в Faster-Whisper и возврат partial/final transcripts.
- Потоковый Qwen3-TTS с реальным PCM playback, cancellation и таймингами.
- Реальные phoneme/viseme events для lip-sync; не генерировать фиктивные тайминги.

### P3 — память

- SQLite остаётся рабочей offline-памятью Android.
- Схема экспорта/импорта, версионирование, шифрование и конфликты синхронизации.
- PostgreSQL/Qdrant подключаются как опциональный сервис; semantic search маркируется готовым только после проверки retrieval quality и доступа.

### P4 — аватар

- Android -> authenticated WSS relay -> Desktop Qt host -> loopback-only UE5 Companion.
- Relay identity/token issuer, истечение/отзыв токенов, rate limits, protocol negotiation и аудит сессий.
- End-to-end тест состояния, эмоций, речи и reconnect.
- Не менять skeleton, anatomy, Skin Weights и MetaHuman assets без отдельного аудита.

### P5 — автомобильная диагностика

- Android UI для read-only OBD-II сценариев и отображения данных.
- Подключение адаптеров только после проверки разрешений, протокола и совместимости.
- Любые записи/кодирование ECU остаются заблокированными до идентификации ECU, проверенного backup, стабильного питания, safety review и отдельного подтверждения пользователя.

## Проверяемые критерии

- Android unit tests, APK build, manifest/security inspection и dependency audit проходят.
- На реальном устройстве проверены install/upgrade, cold start, process death, reboot, low storage, permissions, microphone, audio output, network loss и reconnect.
- На каждом устройстве публикуется capability profile; неподдерживаемые функции явно disabled, а не маскируются.
- STT, LLM и TTS подтверждены сквозными тестами с измеренными latency, RAM, thermal throttling и качеством русского языка.
- Avatar relay и UE5 host проверены end-to-end; одна лишь компиляция Android клиента не считается интеграцией аватара.
- UE5.6 Editor Runtime и физическое устройство отмечаются отдельно, если недоступны.

## Текущая исходная точка (не путать с целевым состоянием)

По локальной рабочей проверке 2026-12-27:

- Android commit `85a47ce` добавил защищённый клиент avatar relay, состояния/эмоции и локальную SQLite библиотеку знаний.
- Для этого Android состояния были получены 102/102 unit tests, успешная сборка debug APK и проверка APK Signature Scheme v2.
- APK содержит ABI `arm64-v8a` и `x86_64`; это не подтверждает запуск на физическом устройстве.
- Android WSS relay backend ещё не развёрнут; production token issuer не подключён.
- На Android используется системный TTS; Qwen3-TTS 1.7B end-to-end не подключён.
- Faster-Whisper end-to-end на Android не подтверждён.
- UE5.6 Android runtime и физическое устройство не проверены.
- GitHub push не выполнен; работа сохранена локально.

Все пункты выше — датированная контрольная точка. Статус изменяется только после фактического теста.

## Federated device network implementation update (2026-12-27)

Android now includes a Device Network configuration screen, persistent installation ID, separately encrypted pairing token, shared protocol-v1 envelope validation, and a WSS client that tries the configured orchestrator first, then trusted direct peers, then a relay. The server-side FastAPI relay is implemented in `tools/device_gateway.py`; it requires a production identity provider and TLS certificate/key and is not deployed yet. See `docs/DEVICE_FEDERATION_ARCHITECTURE_RU.md` and `docs/DEVICE_GATEWAY_DEPLOYMENT_RU.md`.
