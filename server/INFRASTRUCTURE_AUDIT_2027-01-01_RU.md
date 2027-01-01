# Аудит серверной инфраструктуры AutoMindAI — 2027-01-01

## Итог

**Runtime-аудит заблокирован недоступностью Termalin Connector.** Сервер зарегистрирован в Termalin, но на момент проверки имеет `online=false`. Последнее подключение: `2027-01-01T14:20:03Z`. Поэтому команды на сервере не выполнялись и состояние сервисов не подтверждено.

Это не означает, что сервисы остановлены или отсутствуют: их runtime-состояние **неизвестно**.

## Проверенная инфраструктура

- Termalin: запись сервера найдена; Connector offline; политика доступа указана как full.
- Сервер: Ubuntu 22.04, группа страны SG; имя `dsw-612728-5fdc9d59dd-s5zf2`.
- GitHub: репозиторий `denisa141-wq/AutoMindAI` доступен; default branch — `main`; репозиторий не архивирован; у текущего подключения есть push/admin permissions.
- В GitHub найдены исходные каталоги `server/memory_gateway` и `server/speech_gateway`.

## Что подтверждено только по конфигурациям/документации

### Memory Gateway, PostgreSQL, Qdrant

Файл `server/memory_gateway/docker-compose.yml` задаёт:
- PostgreSQL 16 с `restart: unless-stopped` и healthcheck через `pg_isready`;
- Qdrant 1.13.2 с `restart: unless-stopped`;
- Memory API с `restart: unless-stopped`, зависимостью от healthy PostgreSQL и started Qdrant;
- API опубликован только на `127.0.0.1:8766`;
- данные PostgreSQL, Qdrant и кэш моделей размещаются в именованных Docker volumes;
- отдельная private bridge network; публичные порты PostgreSQL/Qdrant в compose не опубликованы.

Документация описывает bearer-token авторизацию, health/readiness endpoints и outbox/reconciliation для синхронизации PostgreSQL → Qdrant. Наличие файлов и конфигураций не доказывает, что контейнеры созданы, запущены, здоровы или что данные резервируются.

### Speech Gateway, Whisper STT, Qwen3-TTS

Документация описывает:
- Faster-Whisper STT, CPU INT8 по умолчанию;
- Qwen3-TTS 1.7B CustomVoice;
- локальный bind на `127.0.0.1:8765`;
- bearer-token авторизацию;
- `GET /health` и аутентифицированный `GET /v1/status`.

В `.env.example` Qwen TTS настроен на `cuda:0`, `bfloat16`, а `ALLOW_CPU_TTS=false`. Документация отдельно предупреждает, что для ранее рассматривавшегося ARM64-сервера нельзя предполагать наличие совместимой NVIDIA CUDA. Фактическая модель, веса, GPU/CUDA и inference не проверены.

## Runtime-проверки, ожидающие восстановления Connector

После восстановления Termalin необходимо выполнить read-only аудит до любых изменений:
1. `systemctl status termalin-agent`, `journalctl -u termalin-agent`;
2. `uptime`, `free -h`, `df -h`, `df -i`, `docker info`;
3. `docker compose ps -a`, `docker ps -a --no-trunc`, `docker stats --no-stream`;
4. `ss -lntup` и проверка фактических слушающих портов;
5. статусы systemd/Docker restart policies и последние логи каждого контейнера;
6. HTTP health/ready/status endpoints и проверка авторизации без вывода секретов;
7. PostgreSQL readiness и безопасная проверка доступности Qdrant;
8. наличие, свежесть и возможность восстановления резервных копий;
9. конфигурация мониторинга, алертов и ротации логов.

Проверить DevAgent, Device Gateway, основной API, WebSocket и reverse proxy по реальным процессам, конфигурациям и сетевым портам. Если компоненты не обнаружатся на сервере, сравнить с GitHub и не создавать дубликаты до выяснения назначения.

## Безопасность

- Не выводить значения токенов, паролей, ключей и содержимое секретных env-файлов в отчёты.
- Не перезапускать сервисы, не менять конфигурации и не запускать миграции до read-only инвентаризации.
- Перед любым изменением сделать проверяемую резервную копию конфигураций и данных, затем проверить её целостность.
- Не удалять Docker volumes и не выполнять `docker compose down -v`.
- Не считать `restart: unless-stopped` доказательством успешного восстановления после reboot; проверить реальную политику и поведение.

## Восстановление доступа

На сервере Ubuntu запустить Connector:
```bash
sudo systemctl start termalin-agent
```

Затем повторно проверить сервер через Termalin. После восстановления выполнить runtime-аудит и только затем исправления, тесты и обновление документации состояния проекта.
