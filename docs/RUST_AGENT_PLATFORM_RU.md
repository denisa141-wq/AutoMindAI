# AutoMindAI: единая платформа Rust-агентов и саморазвития

Дата: 31.12.2026
Состояние: первая реализация в изолированной ветке; не считать интегрированной в релиз до прохождения Cargo/DevAgent проверок.

## 1. Архитектурное решение

C++20 остаётся основным приложенческим ядром AutoMindAI и владельцем существующих интерфейсов, памяти, оркестрации и Android/Qt integration. Rust вводится как язык новых специализированных модулей, а не как замена ядра. Первый Rust-модуль — торговый агент; общий Rust runtime предоставляет контракт обнаружения локальных служб и доверия между агентами.

Языки проекта развиваются по общей системе знаний DevAgent:
- C++20/23 — основное ядро, GUI, платформенные сервисы;
- Kotlin — Android runtime, устройство, голос/аватар, Android federation adapter;
- Rust — торговые алгоритмы, риск-движок, высоконагруженные и изолированные специализированные агенты;
- Python — исследовательские, data/training, тестовые и аналитические worker-сервисы;
- QML, CMake, Gradle/Kotlin DSL, shell и JSON Schema — соответствующие UI, сборка и протоколы.

Языковой профиль не означает, что агент автоматически получает право исполнять произвольный код. Для каждого языка DevAgent обязан иметь отдельную проверенную цепочку parser/linter/build/test, sandbox profile и ограничение доступа к сети/файлам.

## 2. Что адаптируется из готовых проектов

Barter используется как архитектурный ориентир для событийной торговой модели, разделения Strategy/RiskManager, paper trading и backtesting. Его engine не копируется и не добавляется обязательной зависимостью в первый инкремент.

NautilusTrader используется как ориентир по независимому risk engine: pre-trade проверки цены, количества, notional, позиции, баланса и лимитов воздействия. Торговый модуль AutoMindAI сохраняет собственные контракты и политику рисков.

Для финансовой арифметики применяется rust_decimal: цены, количества, комиссии, лимиты и PnL должны храниться в Decimal, а не в бинарном float. mDNS-SD реализуется через mdns-sd на поддерживаемых настольных/серверных платформах.

Источники и версии, использованные при проектировании:
- Barter 0.14.0: https://docs.rs/barter/0.14.0/barter/
- Nautilus risk 0.71.0: https://docs.rs/nautilus-risk/0.71.0/nautilus_risk/
- rust_decimal 1.43.0: https://docs.rs/rust_decimal/1.43.0/rust_decimal/
- mdns-sd 0.23.1: https://docs.rs/mdns-sd/0.23.1/mdns_sd/
- Cargo workspaces: https://doc.rust-lang.org/cargo/reference/workspaces.html

Версии указаны для отслеживания исходной проверки; перед выпуском они должны быть перепроверены через Cargo.lock, аудит зависимостей и SBOM. Не импортировать код сторонних проектов без отдельной проверки лицензии, происхождения и совместимости.

## 3. Архитектура Rust workspace

В каталоге rust создан Cargo workspace:
- automindai-agent-runtime — контракты объявлений узлов, mDNS service discovery и проверка доверия;
- automindai-trading-agent — риск-проверки, paper execution, CLI self-check.

Общий runtime не управляет памятью AutoMindAI и не создаёт второе ядро оркестрации. Его задача — найти действующую локальную службу AutoMindAI и передать кандидата существующему протоколу авторизации/маршрутизации.

## 4. Торговый агент

Первый инкремент намеренно работает только в paper mode. Реальные биржи и реальные ордера отсутствуют.

Перед симуляцией проверяются:
- формат и совпадение инструмента;
- положительная цена и количество;
- последовательность и свежесть котировки;
- срок действия одобрения: симуляция отклоняет одобрение после истечения свежести исходной котировки или заявки; дополнительно сверяется полный снимок рынка (площадка, symbol, sequence, timestamp, bid/ask), чтобы повтор sequence на другой площадке или изменившаяся котировка не использовали старое одобрение;
- допустимый bid/ask spread;
- лимит размера отдельного ордера;
- совокупная экспозиция;
- лимит количества позиции;
- дневной лимит убытка.

Paper execution рассчитывает цену исполнения с моделью проскальзывания и комиссией, используя Decimal. Проверка риска и симуляция отделены от будущих адаптеров бирж. Отказ risk gate не может быть обойдён стратегией.\n\nДобавлен детерминированный event-driven OHLCV backtest. Сигнал рассчитывается после закрытия свечи и исполняется не раньше открытия следующей свечи; комиссии и slippage учитываются в cash/equity. Результат включает return, max drawdown, equity curve, win rate, fees и сделки. Открытая на последней свече позиция маркируется по рынку, но не закрывается искусственно.

Обучение торгового агента:
1. Стратегия предлагает сигнал.
2. Риск-движок проверяет допустимость ордера.
3. Только симулятор исполняет ордер.
4. Все сделки и рыночные данные получают timestamp, sequence, источник и идентификатор стратегии.
5. Метрики считаются на тренировочном периоде и отдельно на holdout периоде.
6. Кандидат стратегии отклоняется при превышении drawdown, ухудшении контрольной выборки или нарушении ограничений риска.
7. Новый набор параметров остаётся экспериментальным; production/live promotion не реализован.

Live trading нельзя включить простым конфигурационным переключателем. Для него потребуются отдельные venue adapters, отдельное хранение credentials, idempotency, rate limits, kill switch, проверка правил площадки, интеграционные тесты и отдельное разрешение владельца.

## 5. Саморазвитие всех агентов и программы

Общий цикл саморазвития:
1. Observe — собирать технические события, ошибки и метрики работы без скрытого сбора пользовательских данных.
2. Research — искать официальные документы, стандарты, исходные проекты и лицензии; фиксировать версию, источник, дату проверки и checksum.
3. Learn — превращать проверенную информацию в версионированное знание, тест-векторы и примеры по языкам.
4. Propose — генерировать изменение только в private self-development sandbox.
5. Validate — форматирование, статический анализ, сборка, unit/integration tests, security checks и regression tests в профиле конкретного языка.
6. Review — независимая проверка другим агентом/QA; проверяющий не должен просто повторять вывод автора.
7. Promote — перенос только проверенного кандидата через существующий DevAgent verified lifecycle. Автоматическая публикация или изменение production/main без соответствующего разрешения запрещены.
8. Rollback — у каждого принятого артефакта должна быть известная предыдущая версия и проверенный способ возврата.

Обучение знаний, обновление стратегий, изменение промптов и обучение весов модели — разные операции. Экспериментальный training plane не получает доступ к production memory, секретам, ECU, банковским счетам или активам.

## 6. Ограничения текущей реализации

- В исходном репозитории до данного инкремента не обнаружены файлы .rs, Cargo.toml или Cargo.lock. Имеются C++ Rust Evolution Audit/QA компоненты, которые умеют инвентаризировать Rust/Cargo файлы, но не заменяют Rust toolchain.
- Rust workspace прошёл cargo fmt, cargo clippy с -D warnings, cargo test --workspace --locked и paper/backtest self-check; эти проверки включены в release workflow.
- DevAgent Build/Test Engine сейчас ориентирован на C++20. Cargo build/test должен быть подключён отдельным фиксированным Rust profile, а не произвольной командой от модели.
- Python Device Gateway получил опциональный mDNS publisher, Android NsdManager и Rust mdns-sd умеют находить сервисы; Rust WSS client, live TLS pinning/handshake и автоматическое создание trust route ещё не интегрированы.
- Android/Kotlin обнаруживает сервис, но оставляет найденный узел кандидатом до pairing и проверки доверия. C++/Qt DevAgent пока не имеет mDNS browse adapter и Cargo-specific restricted build/test profile.
- Allowlist протокола синхронно расширен в Python Gateway, C++, Kotlin и JSON Schema отдельными agent.collaboration/trading.paper event capabilities; межъязыковые contract tests прошли. Выдача этих capabilities конкретному устройству остаётся обязанностью pairing/identity provider.
- Нет живого market-data adapter, загрузчика реальных исторических datasets, exchange adapter, live execution, portfolio persistence или обученного trading policy. Backtest engine принимает уже проверенный OHLCV slice; self-check использует синтетические данные.
- Нельзя считать обнаруженный mDNS узел доверенным и нельзя подключаться к нему до сверки fingerprint с локальным trusted-device registry.

## 7. Release gates

- Cargo workspace: fmt, clippy -D warnings, cargo test --workspace --locked, reproducible build.
- Supply chain: cargo audit, cargo deny (license/advisories/sources), SBOM and checksums.
- Discovery: тесты TXT validation, protocol mismatch, unknown-peer pairing, fingerprint change, interface loss, timeout, duplicate discovery and shutdown.
- Integration: Rust/C++/Kotlin schema parity; Android NSD, desktop/server mDNS, local IPC and trusted remote relay.
- Trading: risk boundary tests, stale feed, spread widening, out-of-order sequence, daily loss, drawdown, fees, slippage, deterministic replay, holdout evaluation.
- DevAgent: fixed Cargo build/test profile in restricted sandbox; no network during candidate build; no arbitrary build commands from model output.
- Regression: existing CMake/CTest, Android Gradle unit/lint/build and device federation contract tests remain green.

Дополнительная граница первой реализации: Rust TrustedPeerStore пока хранится
только в памяти процесса. Он служит тестируемой моделью проверки прав, но не
заменяет постоянное защищённое хранилище identity Android/desktop и не реализует
UI сопряжения, отзыв ключей или подписанный процесс ротации сертификатов.

Android-first local discovery is wired through NsdManager at application
startup with a bounded 15-second browse and modern callbacks on API 34+. It surfaces
candidates but deliberately does not auto-connect or pass pairing tokens based on
multicast announcements.
Rust trading agent also performs a bounded discovery scan when launched.
C++ DevAgent NSD integration and authenticated Rust WSS client remain future
integration steps.
