# AutoMindAI — итоговая интеграция и проверка сборок

Дата проверки: 1 января 2027 года.
Интеграционная ветка: integration/final-candidate-20270101.
Исходная локальная main: dd5eb1d2be66b46693d65dd00df60ec841da8c38.
Параллельная интеграционная ревизия: cd6f3e548edf4891f1cf675daa1e06fef11c2b27.
main на момент сборки candidate не изменялась.

## Что объединено в candidate

- Android 0.4.0: исправлены регистрация Gradle variant tasks, обработка APK build tickets, Qwen download status UI, удаление заметок, thermal API guard, Android resource qualifiers, SAF persistable permissions и импорт presentation-класса.
- Локальный Android 2D portrait: Classic portrait, анимация рта при речи, Tech GIF, переключение стиля и связь с состояниями listening/thinking/speaking/error. Существующий WSS/UE5 relay для 3D-состояний сохранён.
- Desktop Qt/QML avatar: bridge экспортирует pupil dilation и gaze yaw/pitch; основной и компактный 3D-виджеты получают eye, face и tongue channels. Исправлен знак вертикального gaze.
- UE5 companion test avatar: подключён UMhrExpressionRuntimeComponent к существующему AvatarFaceAnimationComponent, input CompanionMhr72, output MhrNativeShapeKeys. Старые avatar-state/speech subscriptions сохранены; face mesh остаётся назначаемым в Blueprint.
- Stage46 durable sync: защита путей очереди от symlink-ancestor traversal; retry/reconciliation контракты сохранены.
- DevAgent: повторный Enqueue с одинаковыми ID/payload/priority идемпотентен; конфликтующие данные отклоняются.
- Обновлены регрессионные контракты, журнал интеграции и FILE_MANIFEST.txt.

## Исправленные причины сбоев

1. Gradle Kotlin DSL обращался к tasks.named("assembleDebug") до регистрации Android variant tasks. Регистрация перенесена на ленивое tasks.configureEach.
2. MainActivity.kt использовал QwenDownloadPresentation, но не импортировал класс из com.automindai.ai. Добавлен недостающий импорт.
3. AGP assembleDebug, assembleRelease, bundleRelease — агрегирующие задачи без собственных outputs. Ticket dependency и финализация артефактов привязаны к реальным задачам packageDebug, packageRelease, packageReleaseBundle. Регрессионный тест и tools/ARTIFACT_REGISTRY.md обновлены.
4. PowerManager.removeThermalStatusListener требует API 29 при minSdk=26; вызов защищён SDK_INT >= Q.
5. android:windowLightNavigationBar требует API 27; атрибут вынесен из базовой темы в values-v27/styles.xml.
6. PhoneStorageActivity передаёт takePersistableUriPermission только допустимые READ/WRITE комбинации и отклоняет отсутствие persistable grant или обоих прав.
7. Stage46: DurableSyncQueue проверяет symlink в предках пути и не допускает перенаправление временного файла; DevAgent RuntimeControl отклоняет повторный goal ID без повторного выполнения задачи.
8. Android portrait использует локальные portrait assets и ограничивает frame timing; UI state mapping сохранён без замены WSS/UE5 связки.

## Проверки итогового дерева

- Полная Python suite на параллельной интеграционной ревизии: 828 passed, 2 warnings, 116 subtests passed. Предупреждения: Starlette/httpx deprecation и намеренно дублированная ZIP entry в adversarial archive test.
- Android avatar presentation contract и MHR component contract: проверки пройдены; MHR contract — 2 passed.
- tools/tests/test_artifact_registry.py: 26 passed.
- Native CMake Release/Ninja: 337/337 build steps.
- CTest: 131/131 PASS, 0 failures.
- Android :app:verifyAndPublishDebugApkArtifact: BUILD SUCCESSFUL.
- Android JUnit: 144 tests, 0 failures, 0 errors, 0 skipped.
- Android lint: 0 errors, 95 warnings. Среди оставшихся предупреждений — SetTextI18n, устаревающие Gradle features и Android API; lint gate проходит.
- tools/qa/check_apk.py: PASS; APK ZIP/DEX integrity, manifest, permissions и ABI проверены.
- apksigner verify: PASS, APK Signature Scheme v2 (debug signature).
- python3 tools/update_file_manifest.py --check: PASS; git diff --check: PASS.

## MHR rig — результат и ограничения аудита

Blender 3.0.1 импортировал все 7 MHR LOD FBX. В каждом LOD обнаружены один mesh и одна armature; 126 костей, имена и иерархия костей согласованы между LOD, hierarchy validation прошёл, vertex groups ссылаются на существующие bones.

При этом формальный compatibility report имеет статус REVIEW_REQUIRED, а не approved. Проверка имён костей и весов не доказывает эквивалентность bind pose, анатомических трансформаций и joint axes; визуальная проверка деформаций и runtime-проверка expression coefficients остаются обязательными. MHR FBX/mesh не объявляется готовым runtime-ассетом в этом candidate. UE5 Editor/UBT/UHT в серверной среде отсутствует, поэтому реальная компиляция плагина, Blueprint assignment mesh и визуальный UE runtime не подтверждены.

## Android Debug APK 0.4.0

APK сформирован из исходной ревизии 1b81a9cef8a2ea4bf8c8b918f96267442fdbe24e.
Полный Git diff по каталогу android/ между этой ревизией и итоговым candidate пустой: Android application, tests, resources, Gradle и native source файлы совпадают с проверенным исходным деревом APK.

- Package: com.automindai
- versionName=0.4.0, versionCode=4
- minSdk=26, targetSdk=36, compileSdk=37
- DEX: 8; ABI: arm64-v8a, x86_64
- Размер: 12 876 318 bytes
- SHA-256: 4ecef83c743eb3a2c3fd35feb26a02e39deb63c734f00ce5b5b3b9a6c16c5627
- Подпись v2 и ZIP integrity: verified
- Внутри пакета присутствуют assistant_portrait.jpg, assistant_portrait_speaking.jpg, assistant_portrait_tech.gif
- Build registry: validation=passed, publication=current
- Artifact ID: android-debug-apk-0.4.0-4ecef83c743eb3a2-a9f979eb
- Файл исходной проверенной сборки: android/app/build/outputs/apk/debug/app-debug.apk

Для Android verify на малом сервере потребовался разовый параметр Gradle -Xmx1536m -XX:MaxMetaspaceSize=768m: два параллельных Gradle процесса исчерпывали проектный лимит Metaspace 256 MiB. Постоянные настройки проекта не менялись.

## Непройденные release gates

- APK подписан Android Debug certificate и помечен debuggable; это проверенная debug-сборка, не production release.
- Release APK/AAB, production signing и публикация в store не проверялись.
- APK не устанавливался и не запускался на физическом Android; instrumentation tests не выполнялись.
- Локальный Qwen3 inference, offline inference с фактическими модельными весами, RAM/temperature/latency и длительный soak не измерялись на телефоне.
- Qt GUI/Qt Quick target отключён: в среде нет Qt 6.2+ с Qt Network. Для bridge/QML выполнены статические контрактные проверки и C++ tests, но полноценная компиляция/запуск desktop GUI не подтверждены.
- UE5 Editor/toolchain отсутствует; MHR runtime component подключён и статически проверен, но UBT/UHT build и визуальный runtime не подтверждены.
- DurableSyncInbox остаётся security-gated до production trust provider, pairing key и consent; защитные проверки не обходились.

Эта проверка подтверждает серверную сборку доступных targets и прохождение перечисленных тестов, но не объявляет Android 0.4.0 production-ready. До production release нужны физическое Android testing, Qt/UE5 builds в соответствующих SDK-средах и production signing.
