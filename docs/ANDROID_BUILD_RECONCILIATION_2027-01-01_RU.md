# Android 0.4.0 — отчёт сборочного gate

Дата проверки: 31 декабря 2026 года. Рабочая ветка: `sandbox/android-build-gate-20270101`.
Базовый коммит: `dd5eb1d2be66b46693d65dd00df60ec841da8c38`. Все изменения проверялись
в отдельном worktree. Общая `main` во время этой работы не изменялась.

## Исправленные причины сбоев

1. Gradle Kotlin DSL обращался к `tasks.named("assembleDebug")` при конфигурации
   проекта до регистрации Android variant tasks. Gradle завершал конфигурацию
   с `Task with name assembleDebug not found`. Регистрация перенесена на ленивое
   `tasks.configureEach`.
2. `MainActivity.kt` использовал `QwenDownloadPresentation`, но не импортировал
   класс из `com.automindai.ai`. Добавлен недостающий импорт без изменения логики UI.
3. `assembleDebug` / `assembleRelease` / `bundleRelease` являются агрегирующими
   задачами без собственных outputs. Проверка их `TaskState` могла пометить APK
   как `cancelled`, хотя `packageDebug` уже создал файл. Ticket и post-build
   registration перенесены на реальные задачи упаковки `packageDebug`,
   `packageRelease`, `packageReleaseBundle`. Регрессионный тест и
   `tools/ARTIFACT_REGISTRY.md` обновлены вместе с реализацией.
4. `PowerManager.removeThermalStatusListener` требует API 29, тогда как
   `minSdk=26`. Вызов защищён `SDK_INT >= Q`.
5. `android:windowLightNavigationBar` требует API 27. Атрибут вынесен в
   `values-v27/styles.xml`, базовая тема для API 26 не обращается к нему.
6. `PhoneStorageActivity` передавал в `takePersistableUriPermission` маску,
   включавшую неразрешённые типы флагов. Теперь разрешения READ/WRITE передаются
   отдельными допустимыми комбинациями; отсутствие persistable grant или обоих
   прав чтения/записи явно отклоняется.

## Проверки и результат

- JDK 17, Gradle wrapper 9.9.4, Android API 37.0, Build Tools 37.0.0,
  NDK 27.2.12479018 и CMake 3.22.1.
- `:app:testDebugUnitTest`: успешно; 29 JUnit suites, 140 tests,
  0 failures, 0 errors, 0 skipped.
- `:app:lintDebug`: успешно; 0 ошибок, 95 предупреждений. Оставшиеся
  предупреждения в основном связаны с локализацией текста, устаревающими
  Gradle features и версиями зависимостей. Они не блокируют lint gate.
- `:app:verifyAndPublishDebugApkArtifact`: `BUILD SUCCESSFUL`; свежий APK
  прошёл unit tests и lint и стал `current` с `validation=passed` в изолированном
  реестре.
- Native CMake/NDK JNI и llama.cpp собраны для `arm64-v8a` и `x86_64`.
- APK: `com.automindai`, `versionName=0.4.0`, `versionCode=4`, `minSdk=26`,
  `targetSdk=36`, `compileSdk=37`; размер 12 215 189 байт.
- `apksigner verify`: успешно, APK Signature Scheme v2.
- `tools/qa/check_apk.py`: успешно; ZIP/DEX integrity, manifest, permissions,
  ABI и signature verified.
- SHA-256:
  `3ed78925304fce367c8dbdf57dc7b5e174be7906157ee518e1cb1970d1f9a773`.
- Build registry current ID:
  `android-debug-apk-0.4.0-3ed78925304fce36-b0870ad9`.
- `tools/tests/test_artifact_registry.py`: 26 passed.
- `git diff --check`: успешно.

Для полного verify запуска на этой машине потребовался разовый параметр Gradle
`-Xmx1536m -XX:MaxMetaspaceSize=768m`: два параллельных Gradle процесса с
проектным ограничением `MaxMetaspaceSize=256m` исчерпали Metaspace. Постоянные
настройки Gradle проекта не менялись.

## Границы проверки

Debug APK собран и проверен статическими/пакетными проверками. Проверка установки
на физическом Android-устройстве, instrumentation tests, запуск локального Qwen
моделя и нагрузка/температурные измерения на реальном устройстве не выполнялись.
Release APK/AAB и production signing также не подтверждены этим gate. APK
подписан Android Debug certificate и не является production release.
