# AutoMindAI — локальная интеграционная подготовка Stage30

Дата подготовки: 30 декабря 2026 года.
Репозиторий: `denisa141-wq/AutoMindAI`.
Целевая ветка: `docs/android-qwen3-migration-gate`.
Проверенная основа PR #513: `d54e8129c12361fee0062f9aac163c4d454cbb0c`.
Снимок `main`, использованный для сравнения файлов: `c5998c46def33c18d51a2504e5a254b4308e21a2`.

## Результат

Подготовлен локальный overlay-патч Stage29 на ветку PR #513. Изменения не отправлялись на GitHub. Не создавались и не обновлялись branches, commits или pull requests; merge не выполнялся.

Патч содержит 63 изменённых/добавленных пути, около 5 531 добавленной и 21 удалённой строки. Полный список — в `PATCH_FILES.txt`.

Патч намеренно исключает все 13 файлов, изменённых PR #513, в частности Qwen3 JNI, `MainActivity.kt`, `EmbeddedLlamaRuntime.kt`, `QwenModelDownload.kt`, ChatML formatter/tests и `FILE_MANIFEST.txt`. Он также не включает полную замену `android/app/build.gradle.kts`.

## Защита от конфликтов

- `apply_stage29_mainactivity.py` вносит ограниченные вставки в Qwen3-версию MainActivity, валидирует branch/head и anchors, создаёт резервную копию.
- `apply_stage29_gradle_overlay.py` валидирует версию приложения, добавляет WorkManager 2.12.0 и сохраняет текущую DocumentFile 1.0.1 или 1.1.0. Создаёт отдельную резервную копию.
- `FILE_MANIFEST.txt` намеренно не входит в patch; после применения он регенерируется поверх итоговой ветки, чтобы сохранить манифест PR #513.
- Stage29 файлы были добавлены выборочно. Qt, UE5, DevAgent, JNI/Qwen3 и third_party не заменялись.

## Проверки

| Проверка | Результат |
|---|---:|
| Speech Gateway + Memory Gateway | 43/43 |
| Gradle overlay helper tests | 5/5 |
| Stage28/29 validation tests на отдельной интеграционной копии с patched MainActivity fixture | 29/29 |
| Python compileall / py_compile | PASS |
| AndroidManifest XML parse | PASS |
| `sh -n android/gradlew` | PASS |
| `git diff --cached --check` | PASS |
| Patch apply на чистый снимок main | PASS |
| Patch apply с симуляцией DocumentFile 1.1.0 из PR #515 | PASS |
| Пересечение путей патча с 13 путями PR #513 | 0 |
| Прямое изменение FILE_MANIFEST / app build.gradle в patch | отсутствует |

## Ограничения и блокирующие пункты

1. Полный checkout ветки PR #513 не удалось получить в контейнер из-за недоступного DNS GitHub; поэтому patch test выполнен на точном снимке `main` плюс отдельной симуляции зависимости PR #515. Источники PR #513 и его changed-file list проверены через GitHub read-only API. Полный `git apply` непосредственно на реальном checkout PR #513 ещё должен быть выполнен.
2. Android SDK/NDK и Gradle distribution отсутствуют; APK, NDK compilation и Android instrumentation для объединённого кандидата не проверены.
3. Нужно выполнить полную CI-матрицу Android, emulator instrumentation, Linux/Windows CMake/Qt и реальные PostgreSQL/Qdrant интеграционные тесты.
4. Нужно провести физическое ARM64 устройство: локальный режим без сети, сетевую синхронизацию, WorkManager после перезапуска, разрешения аудио и Qwen3 runtime.
5. PR #515 остаётся нетронутым. На момент read-only проверки его Android jobs проходили, четыре Qt/Windows jobs были красными; состояние требует повторной проверки перед merge.

## Применение в локальном checkout

```bash
git checkout docs/android-qwen3-migration-gate
git status --short
# Убедиться, что HEAD — d54e8129... или его потомок.
git apply --3way patches/AutoMindAI-Stage30-PR513-Overlay.patch
python tools/integration/apply_stage29_gradle_overlay.py --repo-root .
python tools/integration/apply_stage29_mainactivity.py --repo-root .
git add -A
python tools/update_file_manifest.py
git add FILE_MANIFEST.txt
python tools/update_file_manifest.py --check
git diff --check
python server/run_tests.py
python -S -m compileall -q server
```

Не открывать или обновлять PR и не сливать в main до успешного полного набора CI и runtime gates.

## SHA-256

Patch: `8d23e3b6447b3263375a853684f2832c18ca477a01546ebe031e19f871fff9be`


## Повторный аудит 30.12.2026

- В Stage30 patch и рабочем `android/gradle.properties` исправлен ресурсный профиль: Gradle heap 512 МБ, metaspace 256 МБ, один worker, parallel=false. Предыдущий профиль 2 ГБ/два worker был непригоден для целевого сервера с примерно 1 ГБ RAM.
- Повторные локальные тесты: 855 PASS, 2 SKIP; Blender-only тесты исключены из-за отсутствия `bpy`.
- CMake Release configure прошёл; полная native-компиляция не завершилась из-за лимита времени (остановка на 18%). CTest для C++ не запускался.
- Android Gradle/APK/NDK, emulator/device, живые PostgreSQL/Qdrant и полный apply на checkout PR #513 остаются незакрытыми gates.
