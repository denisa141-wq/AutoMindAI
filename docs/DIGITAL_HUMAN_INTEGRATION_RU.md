# Интеграция готового цифрового человека — аудит доноров и порт UE 5.6

Дата проверки: 17.12.2026.

## Вывод

Полностью готовый переносимый MetaHuman-проект, который одновременно:
- поставляется с лицензированным фотореалистичным персонажем и его DNA;
- работает именно на Unreal Engine 5.6;
- имеет открытый исходный код;
- не требует платных закрытых плагинов или обязательного облачного сервиса;
- совместим с текущим MHR-126 и 72-коэффициентным лицевым трактом AutoMindAI,

в найденных источниках не подтверждён.

Поэтому в AutoMindAI переносится совместимая архитектура поведения, а не чужие бинарные персонажи, скелеты или лицевые риги.

## Проверенные проекты

### 1. Companion AI — основной донор поведения
Источник: https://github.com/12ziyad/companionai
Лицензия: Apache-2.0.
Проект содержит C++-системы контекстных жестов, состояния Idle/Listening/Thinking/Speaking/Recover, уровни интенсивности, каталог анимаций и MetaHuman-сцену.
Ограничение: companionai.uproject указывает EngineAssociation 5.7. Контентные .uasset и AnimBP нельзя считать совместимыми с UE 5.6 без отдельной миграции и проверки. В AutoMindAI портируется только совместимый C++-подход; чужие бинарные ассеты не копируются.

### 2. 3DHumanAvatar — донор локального conversational pipeline
Источник: https://github.com/k5s9fczcr7-wq/3DHumanAvatar
Лицензия репозитория: Apache-2.0.
Содержит локальный speech/LLM/TTS pipeline и Unreal C++ компоненты для gaze, gestures, эмоций и lip sync.
Ограничения: проект требует UE 5.7, двух платных Unreal-плагинов и отдельно получаемых моделей/ассетов. THIRD_PARTY.md указывает дополнительные лицензионные ограничения для некоторых моделей. Целиком в UE 5.6 переносить нельзя.

### 3. LLM MetaHuman — эталон Audio2Face-связки
Источник: https://github.com/vinjn/llm-metahuman
Лицензия: MIT.
Описывает связку NVIDIA Audio2Face, Live Link и Unreal MetaHuman.
Ограничение: репозиторий не является полным готовым UE-проектом; он не предоставляет переносимый MetaHuman персонаж или полноценный runtime-плагин.

### 4. Georgy Dev AI Conversational NPC
Источник: https://docs.georgy.dev/runtime-metahuman-lip-sync/demo-projects/
Заявлена готовая conversational avatar demo для UE 5.6+, включая STT, LLM, TTS, playback и lip sync.
Ограничение: стек основан на отдельных плагинах; доступность и стоимость каждого компонента, а также право на распространение ассетов должны проверяться отдельно. Не копируется в репозиторий.

## Что добавлено в AutoMindAI

Новый AvatarBehaviorDirectorComponent:
- состояния Idle, Listening, Thinking, Speaking, Recover;
- приоритет Listening — жесты речи ассистента прекращаются, когда говорит пользователь;
- плавные нормализованные параметры головы, корпуса, плеч и жестов;
- отдельные пулы монтажей для низкой, средней и высокой интенсивности;
- cooldown и запрет немедленного повтора последнего жеста;
- автоматически подписывается на `speech.started` / `speech.ended` через существующий CompanionClientSubsystem;
- сигналы пользовательской речи и размышления передаются через SetConversationSignals();
- выводы читаются через GetBodyPoseParameters() и подключаются к существующему Body AnimBP.

Компонент не изменяет скелет, skin weights, MHR DNA, MHR expression coefficients, AvatarFaceAnimationComponent или FaceCurveDriverComponent. Он не содержит чужих .uasset, DNA, mesh или MetaHuman данных.

## Подключение в UE 5.6

1. Добавить AvatarBehaviorDirectorComponent на актор цифрового человека.
2. Указать BodyMeshComponentName согласно имени SkeletalMeshComponent тела.
3. Подключить сигналы диалога через SetConversationSignals().
4. В Body AnimBP читать GetBodyPoseParameters() и смешивать значения с существующей базовой позой.
5. Назначить свои совместимые UAnimMontage в SpeakingGesturesLow/Mid/High.
6. Проверить на реальном MHR-126 персонаже, что жесты не конфликтуют с Control Rig, IK, мышцами и существующей анимацией.

## Статус проверки

- Источники и лицензии доноров просмотрены.
- Добавлен C++ порт поведенческого директора в UE 5.6 plugin.
- Нативная компиляция Unreal Engine не подтверждена в этой среде: для неё нужен установленный UE 5.6 toolchain или настроенный self-hosted runner.
- Совместимость конкретных MetaHuman AnimBP, montage assets и MHR-126 должна быть проверена в редакторе.
- В main ничего не слито; изменения изолированы в отдельной ветке для PR и CI.
