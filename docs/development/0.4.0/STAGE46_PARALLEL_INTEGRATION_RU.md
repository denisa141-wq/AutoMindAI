# Stage46 — объединение серверных исправлений из параллельных песочниц

Дата: 2027-01-01 (серверное время, UTC+08:00)
Базовый main: dd5eb1d2be66b46693d65dd00df60ec841da8c38
Каноническая integration-ветка: integration/stage46-parallel-devagent-20270101
Песочница: /tmp/automindai-stage46-parallel-integration-20270101
Tree SHA-1: cbb66b7a591786611484a7a4735cfa7527893aab

## Объединённые изменения

Stage46 sync queue security:
- Защита durable sync queue раньше проверяла только конечную директорию; symlink в промежуточном компоненте мог перенаправить запись.
- Теперь каждый компонент абсолютного пути проверяется отдельно; ".." и symlink отклоняются.
- Проверка выполняется до create_directories(), а после создания вложенного каталога повторяется.
- Регрессионные тесты охватывают существующий подкаталог и отсутствующий хвост пути за symlink ancestor.
- Изменения сериализации, подписи, sequence, retry и атомарного файла не менялись.

Параллельное исправление DevAgent runtime-control:
- Повторная постановка задачи с тем же id/payload/priority теперь подтверждается как уже принятая.
- Повторное использование id с другим payload или priority отклоняется.
- Тест проверяет, что после потерянного ответа retry не исполняет задачу второй раз и что конфликтующее содержимое не принимается.

## Сверка параллельных песочниц

Исправления пришли из двух независимых рабочих копий, обе основаны на том же main commit dd5eb1d2:
- Stage46: 502d20e52a2dbc9fe3ea9f3febdf764239b5bdfe.
- DevAgent: 4eb4729e8f6627becd111cd64ac109cbcbd03b66.

Найдена ещё одна параллельная integration-копия с теми же двумя изменениями. Её tree hash совпадает с канонической integration-веткой: cbb66b7a591786611484a7a4735cfa7527893aab. Дублирующий код повторно не переносился.

## Проверки объединённого дерева

- CMake Release configure: успешно.
- Полная CMake Release сборка с AUTOMINDAI_BUILD_DEVAGENT=ON: 337/337 build steps.
- CTest после полного relink: 131/131 passed.
- Python suite: 820 passed, 116 subtests passed; 2 предупреждения (Starlette/httpx deprecation и намеренно дублирующаяся ZIP-запись в security test).
- Манифест FILE_MANIFEST.txt актуален.
- git diff --check проходит.
- Qt 6.2+ отсутствует, поэтому desktop GUI target не собирался; core/CLI и DevAgent собраны.
- На текущем ядре Linux 5.10.134 Landlock недоступен; executor сохраняет fail-closed. Профильные тесты проверили безопасный отказ.

## Параллельный Android build gate

Отдельная песочница /tmp/automindai-android-build-gate-20270101 не изменялась этим слиянием. В ней остались незакоммиченные правки android/app/build.gradle.kts и MainActivity.kt.

Проверено:
- :app:testDebugUnitTest — BUILD SUCCESSFUL.
- :app:assembleDebug — BUILD SUCCESSFUL; native targets arm64-v8a и x86_64 собраны.
- tools/qa/check_apk.py — ПРОВЕРКА ПРОЙДЕНА.
- APK: 12,142,044 bytes, SHA-256 c92092af3142bef361c4e3fa053a2977b310503afe87fba584e15aca3c93dc97.
- Package com.automindai, version 0.4.0, minSdk 26, targetSdk 36, 8 DEX, подпись v2+, debuggable=true.

Это debug APK, не release build. Физический запуск на телефоне не выполнялся.

Важное замечание по происхождению артефакта: build gate передал в реестр source_revision=dd5eb1d2, но рабочее дерево Android-песочницы во время сборки было изменено и не закоммичено. APK технически собран и проверен, но поле source_revision пока не позволяет воспроизвести его точный исходник. Реестр сначала содержал validation=pending и publication=pending; публикацию нельзя считать завершённой до фиксации Android-изменений и повторной проверки provenance. Не переводить этот debug APK в релизный current pointer до устранения расхождения.

## Правила интеграции

- GitHub и Desktop Commander не использовались.
- Изменения main не перезаписывались; текущая integration-ветка отделена.
- Параллельная Android-песочница и её незакоммиченные правки сохранены отдельно.
- Следующий безопасный шаг — принять коммит Android build gate, проверить его provenance и после этого выполнить финальное слияние всех проверенных веток в main.
