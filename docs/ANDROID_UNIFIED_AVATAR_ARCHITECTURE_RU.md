# Единый контракт 2D / 3D аватара Android

Дата: 1 января 2027 г.

## Назначение

Свести состояние диалога и лица в один renderer-neutral пакет, который может принимать 2D-портрет, основной Filament MHR renderer и экспериментальный Bevy renderer. UI и голосовой слой не должны знать детали Canvas, Filament или Bevy.

## Общий пакет

`AvatarPresentationState` хранит:

- activity: idle, listening, thinking, speaking, interrupted, error;
- восемь нормализованных emotion channels (joy, sadness, surprise, empathy, interest, fatigue, motivation, curiosity);
- gazeX/gazeY и blink в нормализованном диапазоне;
- viseme из allowlist: rest, aa, ee, ih, oh, ou, mbp, fv, l, th;
- mouthOpen;
- speechEnvelopeAvailable — разрешает интерпретировать mouthOpen как измеренный PCM RMS signal для текущего проигрываемого аудио;
- 72 MHR expression coefficients.

Валидация приводит NaN/Inf к нулю, ограничивает emotion/blink/mouthOpen в [0,1], gaze и MHR coefficients — в [-1,1], а неизвестные activity/viseme заменяет безопасными значениями.

## Соответствие MHR и Bevy

Bevy source contract: coefficient i maps to GLB morph target shape_(45+i). Android Filament теперь использует тот же offset и тот же массив из 72 коэффициентов. coefficient 24 maps to shape_69 (jawDrop/jawOpen).

Обе реализации сохраняют исходный порядок MHR morph targets. Не менять skeleton, Skin Weights, GLB или source anatomy ради UI-анимации.

## Текущая интеграция

- MainActivity формирует общий face packet из activity и локально рассчитанных emotion channels.
- 2D portrait получает тот же пакет и использует общий mouthOpen: PCM RMS amplitude управляет speaking strip и Canvas mouth; typed viseme при наличии имеет приоритет.
- Filament получает тот же пакет и применяет 72 coefficient channels к morph targets shape_45..shape_116; для jaw channel shape_69 используется measured mouthOpen, когда speechEnvelopeAvailable=true, иначе typed viseme или fallback-анимация.
- Qwen3-TTS audio/wav разбирается как RIFF/WAVE PCM (PCM integer 8/16/24/32-bit и IEEE float32); RMS рассчитывается в 20-ms windows. MediaPlayer currentPosition связывает окно амплитуды с фактическим playback time.
- Аудио-amplitude callbacks обновляют только локальные renderers; они не генерируют сетевые avatar.state events на частоте 30 Hz.
- MHR emotion preset использует только reviewed semantic indices из `assets/mhr_expression_map_v1.json`: brow/cheek, eye blink, eye gaze, jaw, smile/frown и upper-lid channels. Индексы и offset сверяются с `assets/mhr_face_expression_catalog_v1.json`.
- MHR gazeX/gazeY преобразуются в пары left/right/up/down coefficients 14..21; blink управляет eyesClosed coefficients 12/13 и дополнен детерминированным blink envelope в Filament.
- Существующая политика Activity lifecycle, GPU throttling и 2D fallback сохраняется.
- Bevy preview уже использует тот же MHR offset/count контракт, но остаётся отдельным экспериментальным экраном. Live voice-to-Bevy packet transport пока не подключён.

## Что не следует объявлять готовым

- PCM RMS envelope для Qwen3-TTS WAV — это измерение энергии аудио, а не phoneme/viseme alignment. Оно управляет степенью открытия рта, но не определяет форму артикуляции.
- Для MP3/OGG и Android TextToSpeech сохраняется приближённая анимация: текущие playback APIs не передают надёжные PCM/phoneme timestamps в этот renderer path.
- Android SpeechRecognizer и Android TextToSpeech не дают надёжные фонемные временные метки. Viseme allowlist и поля пакета не означают, что phoneme alignment уже реализован.
- 2D photo mode не деформирует исходное фотографическое лицо. Дополнительно реализован отдельный Canvas vector face style: он рисует глаза/зрачки, веки, брови, щёки и рот и управляет ими через общий AvatarPresentationState; это стилизованный rig, а не landmark rig поверх фото.
- Filament получает reviewed MHR preset для основных emotion/gaze/blink channels, но это ограниченный authored mapping, а не полноценная expressive animation система. Дополнительные 72 coefficient combinations и rig-specific blending требуют дальнейшей калибровки.
- Bevy preview не заменяет Filament и не является production renderer Android.

## Проверки

Unit tests проверяют allowlist activity/viseme, finite/clamped values, MHR offset shape_45..shape_116, оба направления gaze по каталоговым индексам 14..21, blink, viseme presets, measured PCM mouthOpen mapping и bounded WAV RMS envelope (silence, voiced PCM, stereo, RIFF padding, malformed input). Python avatar-contract дополнительно сверяет все назначаемые индексы с assets/mhr_expression_map_v1.json и полным expression catalog. Android APK, unit tests и instrumentation должны пройти в GitHub Actions для текущего PR head.

## Следующие этапы

1. Продолжить rig calibration и проверить интенсивность/смешивание authored emotion и gaze presets на физических устройствах.
2. Передавать реальные viseme timestamps из TTS/alignment backend; не генерировать фиктивные phoneme events.
3. Калибровать стилизованный Canvas rig и решить, нужен ли landmark rig поверх фотографического портрета.
4. Подключить общий пакет к Bevy preview через ограниченный typed interface и проверить его lifecycle.
5. Проверить обе визуализации на физических Android устройствах разных классов.
