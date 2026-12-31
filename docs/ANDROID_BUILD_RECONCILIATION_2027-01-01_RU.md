# AutoMindAI Android 0.4.0 — итоговый интеграционный build gate

Проверка: 31 декабря 2026 года. Интеграционная ветка: integration/final-candidate-20270101.
Базовая версия main: dd5eb1d2be66b46693d65dd00df60ec841da8c38.

В candidate объединены:
- integration/final-reconcile-20270101 — Android warning cleanup и локальный 2D portrait;
- sandbox/android-build-gate-20270101 — исправления Gradle task wiring, post-build artifact registry, API compatibility и проверка Android 0.4.0;
- Stage46/DevAgent source changes, уже присутствовавшие в integration/sandbox-verified-20270101. Сверка всех файлов, изменённых Stage46-веткой относительно baseline, подтвердила совпадение содержимого 9 из 9 исходных/документных файлов; FILE_MANIFEST.txt пересоздан для итогового дерева. Дублирующие commits с теми же patch IDs повторно не накладывались.

Рабочие ветки и worktree других агентов не изменялись. Qt/UE 3D avatar eye/gaze work остаётся в отдельной активной ветке sandbox/avatar-audit-20270101 и не включён в этот candidate до завершения её собственных проверок.

## Исправленные причины сбоев

1. Gradle Kotlin DSL обращался к tasks.named("assembleDebug") до регистрации Android variant tasks. Регистрация перенесена на ленивое tasks.configureEach.
2. MainActivity.kt использовал QwenDownloadPresentation, но не импортировал класс из com.automindai.ai. Добавлен недостающий импорт.
3. AGP задачи assembleDebug, assembleRelease, bundleRelease являются агрегирующими и не имеют собственных outputs. Ticket dependency и финализация артефактов привязаны к реальным задачам packageDebug, packageRelease, packageReleaseBundle. Регрессионный тест и tools/ARTIFACT_REGISTRY.md обновлены.
4. PowerManager.removeThermalStatusListener требует API 29 при minSdk=26. Вызов защищён SDK_INT >= Q.
5. android:windowLightNavigationBar требует API 27. Атрибут вынесен из базовой темы в values-v27/styles.xml.
6. PhoneStorageActivity теперь передаёт takePersistableUriPermission только допустимые READ/WRITE combinations и отклоняет отсутствие persistable grant или обоих прав.
7. Stage46: DurableSyncQueue проверяет symlink в предках пути и не допускает перенаправление временного файла; DevAgent RuntimeControl отклоняет повторный goal ID без повторного выполнения задачи.
8. Android 2D avatar: подключён локальный AvatarPortraitView, CLASSIC/TECH style switch, idle/listening/thinking/speaking/error state normalization, ограниченный GIF/sprite frame timing и локальные portrait assets. Существующий Qwen UI import сохранён.

## Проверки итогового дерева

- Полная Python suite на candidate: 824 passed, 116 subtests passed, 2 предупреждения. Предупреждения: Starlette/httpx deprecation и намеренно дублированная ZIP entry в adversarial archive test.
- Android avatar presentation contract: 4 passed.
- tools/tests/test_artifact_registry.py: 26 passed.
- Android :app:verifyAndPublishDebugApkArtifact: BUILD SUCCESSFUL, 61 actionable tasks.
- Android JUnit: 144 tests, 30 suites, 0 failures, 0 errors, 0 skipped.
- Android Lint: 0 ошибок, 95 предупреждений. Оставшиеся предупреждения в основном связаны с локализацией текста, Gradle deprecations и dependency updates.
- Native CMake Release + DevAgent build: CTest 131/131 passed.
- FILE_MANIFEST.txt: проверка актуальности пройдена; 2633 пути.
- git diff --check: успешно.

## Проверенный APK

APK сформирован из исходного Android application/test tree ревизии
1b81a9cef8a2ea4bf8c8b918f96267442fdbe24e. В candidate отличается только
этот reconciliation report; Android/Kotlin/resources/native source files
совпадают с проверенной сборочной ревизией.

- package: com.automindai
- versionName: 0.4.0
- versionCode: 4
- minSdk: 26; targetSdk: 36; compileSdk: 37
- size: 12 876 318 bytes
- SHA-256: 4ecef83c743eb3a2c3fd35feb26a02e39deb63c734f00ce5b5b3b9a6c16c5627
- APK Signature Scheme v2: verified; ZIP integrity: passed; tools/qa/check_apk.py: passed.
- ABI: arm64-v8a, x86_64; содержит libautomindai_native.so, libllama.so, libggml*.so.
- Внутри пакета присутствуют локальные assistant_portrait.jpg,
  assistant_portrait_speaking.jpg, assistant_portrait_tech.gif.
- Build registry: validation=passed, publication=current,
  artifact ID android-debug-apk-0.4.0-4ecef83c743eb3a2-a9f979eb.

Для Android verify на малом сервере потребовался разовый параметр Gradle
-Xmx1536m -XX:MaxMetaspaceSize=768m: два параллельных Gradle процесса
исчерпывали проектный лимит Metaspace 256 MiB. Постоянные настройки проекта
не менялись.

## Непройденные release gates

- APK подписан Android Debug certificate и помечен debuggable; это проверенная
  debug-сборка, не production release.
- Release APK/AAB, production signing и публикация в store не проверялись.
- Установка/запуск на физическом Android, instrumentation tests, реальный Qwen
  inference, offline inference с модельными весами, RAM/temperature/load на
  устройстве не проверялись.
- Desktop Qt/UE runtime для продолжающейся 3D eye/gaze ветки не проверялся.
- DurableSyncInbox остаётся security-gated до production trust provider,
  pairing key и consent; защитные проверки не обходились.
