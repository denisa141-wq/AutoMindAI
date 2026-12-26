# Android navigation rollback snapshot — 2026-12-26

File: android/app/src/main/java/com/automindai/MainActivity.kt

Before the navigation refactor, the navigation section in buildInterface() used a hard-coded list:
Главная, Диагностика, ECU / Flash / EEPROM, WinOLS / Карты, DAMOS / A2L,
Тюнинг, База знаний, Обучение ИИ, Видео / аудио, Система / ПК,
Резервные копии, Синхронизация, Настройки.

Clicking ECU / Flash / EEPROM opened EcuBinaryInspectorActivity.
Every other item wrote a placeholder message to the assistant output:
"Раздел: <item>\nМодуль будет открыт после подключения соответствующей рабочей панели."

The refactor replaces only this navigation block with AndroidModuleRegistry-backed entries.
All other MainActivity code remains unchanged. To roll back, restore the original hard-coded list
and click listener described above. No ECU/chat/runtime implementation is removed.
