# Android 0.4.0 — отчёт сборочного gate

Дата проверки: 1 января 2027 года. Рабочая ветка: sandbox/android-build-gate-20270101.
Базовый коммит: dd5eb1d2be66b46693d65dd00df60ec841da8c38. Изменения проверялись
в отдельном worktree; до интеграции общая main не изменялась.

## Исправленные причины сбоев

1. Gradle Kotlin DSL обращался к tasks.named("assembleDebug") при конфигурации
   проекта до регистрации Android variant tasks. Gradle завершал конфигурацию
   с Task with name assembleDebug not found. Регистрация перенесена на
   ленивое tasks.configureEach, с сохранением ticket dependency и finalizer.
2. MainActivity.kt использовал QwenDownloadPresentation, но не импортировал
   класс из com.automindai.ai. Добавлен недостающий импорт без изменения логики UI.
3. assembleDebug/assembleRelease/bundleRelease являются агрегирующими задачами
   без собственных outputs. Проверка их TaskState могла пометить созданный APK
   как cancelled. Ticket и post-build registration привязаны к реальным задачам
   упаковки packageDebug, packageRelease, packageReleaseBundle. Регрессионный
   тест и tools/ARTIFACT_REGISTRY.md обновлены вместе с реализацией.

## Проверки

- JDK 17, Gradle wrapper 9.9.4, Android API 37.0, Build Tools 37.0.0,
  NDK 27.2.12479018 и CMake 3.22.1.
- :app:testDebugUnitTest: успешно; JUnit XML — 140 tests, 0 failures,
  0 errors, 0 skipped.
- :app:assembleDebug: успешно; CMake/NDK JNI и llama.cpp собраны для
  arm64-v8a и x86_64.
- APK: com.automindai, versionName 0.4.0, versionCode 4,
  размер 12 142 044 байта.
- apksigner verify: успешно (APK v2 signature).
- tools/qa/check_apk.py: успешно; ZIP/DEX integrity, manifest, permissions,
  ABI и signature verified.
- SHA-256:
  c92092af3142bef361c4e3fa053a2977b310503afe87fba584e15aca3c93dc97.
- Повторная сборка после привязки к packageDebug выполнила
  reserveDebugApkBuildTicket, packageDebug, registerDebugApkArtifact;
  реестр сохранил артефакт с тем же SHA-256 как pending.

## Границы проверки

Debug APK собран и проверен статическими/пакетными проверками. Проверка установки
на физическом Android-устройстве, instrumentation tests, запуск локального Qwen
моделя и нагрузка/температурные измерения на реальном устройстве здесь не выполнялись.
Release APK/AAB и production signing также не подтверждены данным gate.
