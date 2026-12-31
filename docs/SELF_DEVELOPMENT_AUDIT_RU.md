# AutoMindAI — журнал изменений саморазвития агентов

Дата работ: 31.12.2026 / 01.01.2027 (серверные журналы UTC)
Базовый commit: 6e7a3ae02f565763f4c98c63626e941956f2f346
Базовая ветка: main
Рабочая ветка: work/rust-agent-foundation-20261231
Назначение: единый merge-ready candidate для AutoMindAI, DevAgent и Rust Trading Agent.

## Сохранение параллельной работы

Перед началом сверены main, актуальный commit и отдельные рабочие копии. В процессе main продвинулся до 6e7a3ae (WorkManager job IDs и launcher assets). Candidate перебазирован на этот commit. Совместное изменение DeviceFederationRuntime.kt объединено: сохранены WorkManager Configuration.Provider, WorkManager startup и module consumers; добавлены Android discovery startup и event mappings. Рабочая копия /mnt/workspace/AutoMindAI-projects/AutoMindAI с незакоммиченными изменениями другого агента не изменялась. GitHub и Desktop Commander не использовались.

Резервная точка перед переносом: branch backup/rust-agent-foundation-before-main-integration. Исходные изменения перед rebase сохранены в локальном Git stash и успешно восстановлены.

## Принятые архитектурные решения

1. C++20 остаётся основным приложенческим ядром и владельцем существующей оркестрации, памяти и интерфейсов. Rust добавляется как специализированная подсистема, не заменяя ядро.
2. Торговый агент реализован отдельным Rust workspace. Первая версия ограничена deterministic paper trading; реальные ордера, API-ключи бирж и вывод средств отсутствуют.
3. Общение устройств использует существующий Python Device Gateway с TLS, pairing, target authorization, per-device capabilities, rate/sequence/idempotency checks. Новый параллельный gateway не создавался.
4. DNS-SD/mDNS publisher Gateway включается только явно. Он рекламирует только частный LAN IPv4, стабильный node ID, WSS path, role, allowlisted capabilities и SHA-256 fingerprint TLS certificate. Без активного identity verifier и доступной TLS certificate/private-key пары публикация не запускается.
5. Android NsdManager и Rust mdns-sd обнаруживают кандидатов. Multicast discovery не является аутентификацией: оно не создаёт доверенный маршрут и не отправляет pairing token. Сохранённое доверие, pairing и TLS fingerprint verification остаются обязательными.
6. Qt CompanionServer для Unreal/avatar оставлен без изменений: loopback-only, non-TLS companion path не используется как общий агентский шлюз.
7. Саморазвитие проектируется как Observe → Research → Learn → Propose → Validate → Review → Promote → Rollback. Кандидаты не изменяют production/main автоматически.
8. Для каждого языка указан отдельный quality profile и официальные источники. Модельный вывод не является исполняемой командой; используются фиксированные symbolic allowlists.

## Состав candidate

- rust/: Cargo workspace, shared agent runtime/discovery, trust store, trading strategy, Decimal risk engine, paper execution, CLI self-check.
- tools/device_gateway_discovery.py: opt-in DNS-SD publisher существующего Gateway.
- android/.../LocalGatewayDiscovery.kt: bounded NsdManager discovery; modern service-info callbacks на Android 14+ при наличии extension API, fallback для старых устройств.
- tools/learning/programming_languages.v1.json: каталог C++, Rust, Kotlin, Python, QML, CMake/Gradle и протокольных контрактов.
- protocol/agent_discovery/v1: общий service record.
- protocol/agent_collaboration/v1: события статуса, capabilities, proposal и validation result.
- protocol/trading_agent/v1: только paper market/signal/risk/fill payloads.
- Python/C++/Kotlin Device Gateway: синхронные allowlists agent.collaboration и trading.paper.
- .github/workflows/rust-agent-quality.yml: fmt, Clippy и Cargo tests. Workflow только добавлен локально; GitHub workflow не запускался.

## Проверки

- DevAgent C++ Release build + CTest после интеграции compiler discovery/runtime hardening: 28 тестов зарегистрировано, 26 прошли, 2 корректно пропущены (restricted executor и Build/Test Engine) из-за отсутствия Landlock syscall на серверном ядре; отдельный fail-closed тест прошёл. Компиляторные helper discovery и Rust evolution audit тесты прошли.
- Rust: cargo fmt --all -- --check; cargo clippy --workspace --all-targets --locked -- -D warnings; cargo test --workspace --locked — 30/30 тестов; --self-check создал только симулированный fill; --backtest-self-check провёл детерминированный replay синтетических OHLCV с комиссией и slippage.
- Android: :app:testDebugUnitTest — 163 теста, 0 failures, 0 errors, 0 skipped; :app:assembleDebug — BUILD SUCCESSFUL.
- Android :app:lintDebug — BUILD SUCCESSFUL, 0 errors и 95 warnings (общее приложение; отдельные предупреждения, преимущественно существующие локализационные/плагинные, не являются ошибками).
- Python Device Gateway discovery: 9 тестов.
- Python Device Gateway: 8 тестов.
- Python cross-language/schema/security contract: 7 тестов.
- C++ Device Gateway protocol test собран с -std=c++20 -Wall -Wextra -Wpedantic -Werror и завершился успешно.
- Все JSON schemas/catalog files прошли python -m json.tool.
- git diff --check прошёл.
- APK проверен apksigner: APK Signature Scheme v2 — true; aapt подтвердил package com.automindai, versionName 0.4.0, versionCode 4, minSdk 26, targetSdk 36, compileSdk 37.

APK: AutoMindAI 0.4.0 debug build, 13,041,171 bytes.
SHA-256: c793b52c375254eb3b52a49f92ce6ff014f3a5a1c1d7330e72886f134e2ad318

## Что не считать готовым release

- Gateway mDNS publisher не включён в production автоматически; нужны рабочий identity/pairing provider, TLS certificate/key, приватный LAN адрес и deployment configuration.
- Rust пока не имеет authenticated WSS client, live TLS pinning/handshake и устойчивого pairing/trust persistence.
- Android discovery показывает кандидата, но не заменяет paired route и fingerprint enrollment.
- DevAgent получил hardened GCC toolchain discovery, изолированный C++ Build/Test profile и расширенный Rust Evolution Audit. Cargo-specific restricted build/test profile и собственный mDNS browser DevAgent ещё не реализованы. На текущем серверном ядре Landlock syscall отсутствует (ENOSYS), поэтому restricted Build/Test Engine правильно остаётся отключённым; нельзя подменять его небезопасным запуском.
- Торговый агент не подключён к живому market feed, историческому data loader, broker/exchange adapter, portfolio persistence или внешнему реальному исполнению. Backtest core есть, но полноценная историческая выборка, out-of-sample/holdout evaluation и обучение торговой модели ещё не выполнены.
- Supply-chain аудит через cargo-audit/cargo-deny и SBOM не выполнен: инструменты отсутствовали в доступном toolchain.
- Перед повышением Android targetSdk до 37 требуется отдельно учесть local-network permission flow.

Этот candidate является проверенным интеграционным фундаментом, но не готовым live-trading или production-федеративным релизом.

## Внешние архитектурные источники, проверенные при адаптации

- Barter Rust trading ecosystem: https://github.com/barter-rs/barter-rs — event-driven engine, Strategy/RiskManager separation, mock execution and statistics.
- NautilusTrader architecture: https://nautilustrader.io/docs/latest/concepts/overview/ — shared research/simulation/live domain model, deterministic event processing, explicit backtest/live differences.
- AutoAgents: https://github.com/liquidos-ai/AutoAgents — modular multi-agent coordination and typed tool interfaces.
- Self-improving agent harness: https://github.com/superradiant-research/self-improving-agent-harness — experiment/feedback loop; adapted as isolated proposal and validation lifecycle, not as permission for autonomous production writes.
- Android NSD official documentation: https://developer.android.com/develop/connectivity/wifi/use-nsd — local DNS-SD discovery contract.

Only architectural ideas and interface patterns were adapted. No upstream source files were copied into the project. Upstream licenses must be reviewed separately before any future code-level reuse.

## Дополнительное слияние DevAgent

Коммит 8c19fed (hardening toolchain discovery, runtime retry/quarantine, Rust Evolution Audit) объединён без конфликтов в integration candidate 132d1b6. Сохранены отдельная рабочая копия Android phone-readiness и отдельная Rust ветка. Проверки выполнены в чистой integration worktree:
- DevAgent CMake Release build: успешно.
- CTest: 28 зарегистрировано, 26 прошло, 2 skipped из-за ENOSYS на landlock_create_ruleset; fail-closed поведение отдельно прошло.
- Rust Debug/Release: 30/30 тестов в обоих профилях, Clippy -D warnings, оба CLI self-check.
- Python Gateway/discovery/schema: 24 теста.
- C++ Gateway protocol contract: успешно.
- Git merge не затронул незакоммиченные Android изменения другого агента.


## 01.01.2027 — улучшение оценки торгового агента

В текущую линию добавлены метрики по закрытым сделкам: gross profit/loss,
profit factor, expectancy на сделку, средняя прибыль и средний абсолютный
убыток. Значения рассчитываются по net PnL сделок после комиссий и slippage.
Для отсутствия убыточных сделок profit factor возвращается как null, а не
как искусственное бесконечное число; средние значения и expectancy также
остаются null, если для расчёта нет соответствующих сделок.

Добавлена хронологическая holdout-оценка: свежая стратегия прогревает своё
состояние на раннем train-prefix, но сигналы train-сегмента не исполняются;
ордера и метрики рассчитываются только на последующем test-suffix. Доля
разделения задаётся целыми basis points. Проверки покрывают метрики на
заранее заданной последовательности прибыльной и убыточной сделок,
warm-up без сделок на train и отклонение пустого test/train сегмента.

Граница готовности не изменилась: это локальная детерминированная
симуляция. Исторический market-data loader, walk-forward, независимый
неиспользованный финальный набор данных, проверка survivorship/data-snooping,
обучение стратегии и live execution не реализованы. Реальные ордера по-прежнему
отсутствуют.
