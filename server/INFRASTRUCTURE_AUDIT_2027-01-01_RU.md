# Аудит серверной инфраструктуры AutoMindAI — 2027-01-01

## Итог

**Termalin Connector восстановлен и доступен.** Проведена read-only проверка фактического runtime. Подключение ведёт к Alibaba Cloud PAI DSW workspace-контейнеру, а не к обычной Ubuntu VM с systemd/Docker. Внутри этого контейнера сервисы AutoMindAI на момент проверки не обнаружены как запущенные процессы и не слушают ожидаемые порты. Никакие сервисы, данные или конфигурации не изменялись.

Важно: это доказывает отсутствие обнаруженных процессов/слушателей в текущем DSW-контейнере, но не исключает, что сервисы размещены в другом хосте или удалённой инфраструктуре.

## Фактическая среда

- Termalin server: `dsw-612782-c6746645-m66vg`; Connector online, policy full.
- OS: Ubuntu 22.04.5 LTS; kernel 5.10; архитектура x86_64.
- PID 1: `tini`; контейнерный/DSW runtime, не systemd.
- Supervisor: `supervisord` управляет платформенными PAI DSW plugins.
- CPU: 8 vCPU; память: около 30 GiB; последний мониторинговый sample — CPU 0.8%, память 5.3%, root disk 0.1%, load1 0.59, uptime около 24 минут.
- Termalin alerts: открытых предупреждений нет.
- За последние 60 минут в journal не найдено записей уровня error; в последние 2 часа у termalin-agent нет warning/error записей.
- `docker` CLI отсутствует; `systemctl` неприменим, так как PID 1 не systemd. Это ограничения среды, не подтверждение исправности Docker/systemd.

## Runtime-инвентаризация AutoMindAI

В списке процессов не обнаружены процессы AutoMindAI DevAgent, uvicorn/gunicorn, Whisper, Qwen-TTS, Qdrant, PostgreSQL, Speech Gateway, Memory Gateway, Nginx или Caddy.

Проверены слушающие TCP-порты. Порты:
- 8765 (Speech Gateway) — listener отсутствует; HTTP probe получил connection refused.
- 8766 (Memory Gateway) — listener отсутствует; HTTP probe получил connection refused.
- 5432 (PostgreSQL) — listener отсутствует.
- 6333 (Qdrant) — listener отсутствует.
- 8000/8080 — listener отсутствует.

Порты 8082, 8090, 8887, 8888, 8889, 9303, 9806, 9889 относятся к активным платформенным PAI DSW IDE/manager/agent/Jupyter/downloader/MCP-процессам; не считать их AutoMindAI API. Supervisor показывает активные DSW plugins, но не сервисы проекта.

Проверки `GET /health` на 8765 и 8766 завершились connection refused. Реальные HTTP/WebSocket API, auth и STT/TTS inference в текущей среде не запущены и не подтверждены.

## Конфигурации в GitHub

### Memory Gateway, PostgreSQL, Qdrant

Файл `server/memory_gateway/docker-compose.yml` задаёт:
- PostgreSQL 16 с `restart: unless-stopped` и healthcheck через `pg_isready`;
- Qdrant 1.13.2 с `restart: unless-stopped`;
- Memory API с `restart: unless-stopped`, зависимостью от healthy PostgreSQL и started Qdrant;
- API опубликован только на `127.0.0.1:8766`;
- данные PostgreSQL, Qdrant и кэш моделей размещаются в именованных Docker volumes;
- отдельная private bridge network; публичные порты PostgreSQL/Qdrant в compose не опубликованы.

Документация описывает bearer-token авторизацию, health/readiness endpoints и outbox/reconciliation для синхронизации PostgreSQL → Qdrant. Конфигурация не доказывает фактическое развёртывание.

### Speech Gateway, Whisper STT, Qwen3-TTS

Документация описывает:
- Faster-Whisper STT, CPU INT8 по умолчанию;
- Qwen3-TTS 1.7B CustomVoice;
- локальный bind на `127.0.0.1:8765`;
- bearer-token авторизацию;
- `GET /health` и аутентифицированный `GET /v1/status`.

В `.env.example` Qwen TTS настроен на `cuda:0`, `bfloat16`, а `ALLOW_CPU_TTS=false`. В рабочем checkout присутствуют только `.env.example`; реальные `.env` файлы для этих двух gateway не обнаружены. Секреты не читались и не выводились. Фактические веса Whisper/Qwen, GPU/CUDA и inference не проверены.

## DevAgent, API, WebSocket и авторизация

- DevAgent: исходный отдельный Git checkout найден, но запущенного процесса/сервиса DevAgent не обнаружено.
- Основной API и Device Gateway: процессов/ожидаемых listener-портов не обнаружено; runtime не подтверждён.
- WebSocket: отдельный AutoMindAI WebSocket listener не обнаружен; end-to-end соединение не проверено.
- Авторизация: runtime-проверка невозможна, поскольку соответствующие gateway не запущены. Наличие bearer-token реализации в исходниках не считается подтверждением работающей авторизации.

## Git workspaces — сохранность изменений

Найдены несколько независимых рабочих копий. Они имеют несинхронные состояния и незакоммиченные изменения; никаких checkout/reset/clean/merge/push операций не выполнялось.

- `/home/admin/workspace/AutoMindAI`: ветка `integration/android-mhr3d-bevy-on-main-20270101`, ahead 3 / behind 33 относительно origin/main; присутствуют untracked backup-файлы.
- `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`: ветка main, behind 61; имеются изменённые tracked-файлы и untracked файлы.
- `/home/admin/workspace/AutoMindAI-projects/AutoMindAI-DevAgent`: ветка main, ahead 3; рабочее дерево выглядит чистым.
- В `/home/admin/workspace/recovery-snapshots` найдены локальные Git bundles для canonical main, MHR integration и DevAgent, а также patch/tar snapshots. Sidecar SHA256 для этих файлов в каталоге не найден; целостность архивов в рамках данного аудита не подтверждалась.

Эти различающиеся checkout нельзя автоматически синхронизировать: перед переносом нужно сравнить commit graph, diff и незакоммиченные файлы. Существующие резервные копии не удалять.

## Резервное копирование

Termalin Backup показывает один job в статусе **DRAFT**, ожидающий подтверждения владельца. Он покрывает четыре каталога:
- `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`
- `/home/admin/workspace/AutoMindAI-projects/AutoMindAI-DevAgent`
- `/home/admin/workspace/AutoMindAI`
- `/home/admin/workspace/recovery-snapshots`

Успешных архивов Termalin пока нет. Для активации владелец должен подтвердить draft по ссылке:
https://termal.in/account#backup-draft=03a0c2db-3216-4c5b-81cc-871ed1cae924

До подтверждения job не запускается. Локальные recovery bundles найдены, но они не заменяют регулярную внешнюю зашифрованную резервную копию.

## Автоперезапуск и мониторинг

- На текущем контейнере PID 1 — tini; systemd отсутствует. Supervisor управляет только платформенными DSW plugins.
- Termalin metrics доступны; alerts сейчас пустые.
- cron daemon не обнаружен; systemd timers отсутствуют. В cron inventory видны системные e2fsprogs entries, но подтверждённого расписания резервирования AutoMindAI нет.
- Restart policies AutoMindAI сервисов в runtime проверить нельзя: Docker CLI/daemon недоступны, контейнеры проекта не обнаружены.

## Следующие безопасные шаги

1. Подтвердить Termalin backup draft и дождаться первого успешного архива.
2. Установить, является ли текущий PAI DSW workspace целевой средой для runtime AutoMindAI или только средой сборки/разработки. Не разворачивать сервисы в DSW без подтверждения архитектуры и постоянного хранилища.
3. Выбрать один канонический Git checkout после сравнения всех локальных веток и незакоммиченных изменений; сохранить bundles и patches.
4. Для целевого runtime-хоста выполнить отдельную инвентаризацию ОС, init system, container runtime, портов, дисков и GPU.
5. Только после этого безопасно развернуть/исправить сервисы, выполнить backup до изменений, проверить readiness/auth, реальные Whisper/Qwen inference, WebSocket и восстановление после перезапуска.

## Безопасность

- Значения токенов, паролей, ключей и содержимое секретных env-файлов не читались и не включались в отчёт.
- Не выполнялись установки, перезапуски, миграции, удаления или изменения конфигураций.
- Не выполнялись `git reset`, `git clean`, checkout поверх незакоммиченных изменений или удаление Docker volumes.
- В процессе проверки уже выполнялась отдельная команда apt-get для установки JDK 17, запущенная ранее другим рабочим процессом. Её не останавливали и не изменяли.
