# Готовые решения для AutoMindAI — план безопасного объединения

Дата: 2026-12-17
Статус: подготовка интеграции; production-код и MHR assets не изменялись.

## Решение

Не переносить целиком сторонний MetaHuman-проект и не заменять текущую архитектуру. AutoMindAI уже содержит UE 5.6 companion plugin, аутентифицированный loopback WebSocket, события речи, PCM-аудио, gaze и 72-коэффициентные MHR expression frames. Сторонние решения использовать как доноры отдельных независимых функций после проверки API, лицензии и версии UE.

## Кандидаты

1. `k5s9fczcr7-wq/3DHumanAvatar` — Apache-2.0 исходный проект разговорного MetaHuman; UE 5.7, Python 3.11, llama.cpp, Faster-Whisper, voice cloning, gaze/gestures. Не переносить целиком: два платных UE-плагина, ограничения некоторых моделей/весов, и несовпадение UE 5.7 с целевым UE 5.6.
2. `isundahl/LLM_Plugin` — Apache-2.0 UE plugin для локальных LLM/STT/TTS и character memory; опубликованный starter package ориентирован на UE 5.8. Рассматривать только после UE 5.6 compile/API compatibility audit и проверки third-party notices.
3. `Charleeh/ecorche` — 634 анатомических mesh-объекта, 198 костей и 362 мышечных объекта; CC BY-SA 4.0. Только отдельный reference asset/staging. Не использовать как MHR skeleton, не переносить веса и учитывать ShareAlike перед распространением производных.
4. `companionintelligence/CI-MetaHuman` — архитектурный ориентир C++ subsystem/phoneme timing, но PolyForm Noncommercial 1.0.0 и UE 5.8; код не переносить в коммерчески пригодную ветку без отдельного разрешения.

## Сохранить без изменений

- Официальный Meta MHR v1.0.1 LOD0, 126 костей, hierarchy, bind pose, morph targets и Skin Weights.
- `AvatarFaceAnimationComponent`, `FaceCurveDriverComponent`, `MhrExpressionRuntimeComponent` и текущий 72-coefficient transport.
- Qt/C++ host как управляющий и диагностический контур; Unreal остаётся presentation/runtime companion.
- Текущий протокол аутентификации loopback и fail-closed поведение.

## Порядок интеграции

1. Сверить сторонние интерфейсы с текущим CompanionClientSubsystem и voice contracts; исключить дублирование транспорта.
2. Сравнить STT/TTS backend contracts. Подключать только через provider adapters; не менять существующий протокол сообщений.
3. Добавлять phoneme/viseme timing только как дополнительный источник событий в существующий face driver; один владелец записи face curves на кадр.
4. Вынести gaze/gesture logic в отдельные компоненты только после сравнения с текущими контроллерами.
5. Импортировать Écorché только в изолированную Blender reference collection с provenance, hash, axes/units и CC BY-SA attribution; никаких привязок к MHR до калибровки.
6. UE 5.6 build и tests обязательны. UE 5.7/5.8 plugins не считать совместимыми без реальной компиляции.

## Запреты

- Не копировать код/модели с несовместимыми или неясными лицензиями.
- Не включать платные Fab plugins как обязательные зависимости.
- Не заменять Faster-Whisper, голос, память или MHR без сравнительных тестов качества/задержки.
- Не создавать или изменять production weights, skeleton, bind pose, morph targets либо анатомические attachment coordinates на основании догадок.

## Критерий готовности

Каждый перенос — отдельный небольшой PR с attribution/license notice, UE 5.6 compile, unit/automation tests и regression checks, подтверждающими неизменность MHR-126 и существующего facial pipeline.
