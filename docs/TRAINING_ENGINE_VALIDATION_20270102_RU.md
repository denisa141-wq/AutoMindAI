# Training Engine — результат проверки 02.01.2027

## Код и тесты

- GitHub base после rebase: `8ccd73f9abdadad361d9582c4357240b27d60e3a`. Ветка перебазирована с сохранением новых WebSocket/reconnect и cold-start изменений main (`bbc0094`, `8ccd73f`).
- Runtime в изолированном окружении `.venv-ml`: PyTorch 2.9.1 CPU, Transformers 5.3.0, TRL 0.29.1, PEFT 0.18.1, Datasets 3.6.0.
- `python -m compileall -q training_engine` — успешно.
- `python -m pytest -q training_engine/tests tests/test_synthetic_trajectory_factory.py` — 103 passed, 5 subtests passed. Два warning приходят из SWIG test dependency.
- `docker-compose.yml` прошёл YAML parse; контейнер на этом сервере не собирался, Docker daemon отсутствует.

## Реальные локальные CPU smoke runs

Использованы локальные веса `/mnt/workspace/AutoMindAI-models/Qwen3-0.6B`, `HF_HUB_OFFLINE=1`, `TRANSFORMERS_OFFLINE=1`. Интернет-загрузка весов и передача пользовательских чатов не выполнялись.

| Путь | Train | Независимый holdout | Результат |
|---|---:|---:|---|
| SFT | 12 synthetic rows, 1 epoch | 4 synthetic rows | loss 2.73685 → 2.72258; accepted as candidate |
| DPO | 3 synthetic preference pairs, 1 epoch | 2 disjoint synthetic pairs | loss improved, but accuracy remained 0.0 → 0.0; correctly rejected by the new 0.5 minimum-accuracy gate |

Оба задания запускались через FastAPI `/train` и опрашивались через `/jobs/{id}`. SFT прошёл независимый holdout gate и зарегистрировал LoRA candidate, который остался неактивным до owner approval. DPO веса обучились, но candidate не зарегистрирован: holdout accuracy осталась 0.0, ниже минимального порога 0.5. Registry не активировал модель автоматически. Значения являются только техническим smoke-тестом; два preference-примера и четыре SFT holdout-строки не дают статистически значимой оценки качества модели.

## Исправленные ошибки и ограничения

- DPO теперь использует отдельный `eval_dpo.jsonl` с собственным provenance sidecar и сравнивает `prompt` с `prompt`, а не с отсутствующим SFT-полем `input`.
- DPO holdout вычисляет pairwise chosen/rejected log-probabilities, loss, accuracy и margin.
- Prompt/completion boundary стабилизирован newline до BPE tokenization; предупреждение TRL о потерянном prompt token устранено.
- CPU TrainingArguments отключают pinned memory; QLoRA зависимости вынесены в отдельный optional requirements file и Docker build arg.
- Checkpoint owner-approval sequence хранится независимо от `active.json`. Удаление активного pointer не сбрасывает счётчик: операции блокируются до ручного восстановления registry.
- DPO fixture train/holdout ranges различаются и переживают PII redaction без схлопывания prompt.
- Android panel умеет выбрать только gateway-валидированный train dataset, отправить SFT/DPO job, опрашивать его и запрашивать payload для offline owner signature. Private key не находится в Android.

На данном сервере нет CUDA/GPU, поэтому `qlora_enabled=false`; это ожидаемое поведение. Адаптеры не были установлены в Android-приложение. Для этого ещё нужен отдельный пакет с подписью, атомарной установкой и rollback на устройстве. Android Gradle/emulator build не проверен локально из-за отсутствия JDK/Android SDK; это должно подтвердиться GitHub Actions до merge.
