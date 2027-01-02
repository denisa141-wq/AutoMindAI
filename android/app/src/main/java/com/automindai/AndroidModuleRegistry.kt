package com.automindai

/**
 * Single source of truth for Android feature availability.
 *
 * A module is marked READY only when its user-facing workflow is implemented.
 * Planned/integration states must never be presented as working features.
 */
internal enum class AndroidModuleState {
    READY,
    PARTIAL,
    INTEGRATION_REQUIRED,
    PLANNED
}

internal data class AndroidModule(
    val id: String,
    val title: String,
    val description: String,
    val state: AndroidModuleState,
    val entryPoint: AndroidModuleEntryPoint
)

internal enum class AndroidModuleEntryPoint {
    HOME,
    DEVICE_DIAGNOSTICS,
    ECU_BINARY_INSPECTOR,
    CHAT,
    VOICE_INPUT,
    KNOWLEDGE_LIBRARY,
    AVATAR,
    DEVICE_NETWORK,
    PHONE_STORAGE,
    TRAINING_ENGINE,
    DEV_AGENT,
    SETTINGS,
    INFORMATION
}

internal object AndroidModuleRegistry {
    val modules: List<AndroidModule> = listOf(
        AndroidModule(
            id = "home",
            title = "Главная",
            description = "Сводка состояния Android и доступ к основным функциям.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.HOME
        ),
        AndroidModule(
            id = "diagnostics",
            title = "Диагностика устройства",
            description = "Сбор аппаратных, температурных и runtime-показателей Android.",
            state = AndroidModuleState.READY,
            entryPoint = AndroidModuleEntryPoint.DEVICE_DIAGNOSTICS
        ),
        AndroidModule(
            id = "ecu",
            title = "ECU / Flash / EEPROM",
            description = "Просмотр и анализ бинарных файлов ЭБУ через ECU Binary Inspector.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.ECU_BINARY_INSPECTOR
        ),
        AndroidModule(
            id = "chat",
            title = "ИИ-ассистент",
            description = "Контекстный диалог с локальной Qwen3, локальным HTTP backend и облачными AI-провайдерами.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.CHAT
        ),
        AndroidModule(
            id = "knowledge",
            title = "База знаний",
            description = "Локальные заметки с сохранением в приватной SQLite-базе и поиском по словам. Семантический поиск и синхронизация ещё не подключены.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.KNOWLEDGE_LIBRARY
        ),
        AndroidModule(
            id = "voice",
            title = "Голос",
            description = "Непрерывный голосовой диалог Android: русская речь автоматически отправляется в чат, ответ озвучивается системным TTS. Faster-Whisper и Qwen3-TTS — дополнительные gateway.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.VOICE_INPUT
        ),
        AndroidModule(
            id = "avatar",
            title = "3D-аватар",
            description = "Локальный 2D-портрет с анимацией речи и настоящая MHR GLB-модель через Filament. 3D включается при готовности модели и поддержке GPU; иначе сохраняется 2D fallback. Движение челюсти пока тестовое, без точного phoneme lip-sync.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.AVATAR
        ),
        AndroidModule(
            id = "phone_storage",
            title = "Хранилище телефона",
            description = "Выбор общей папки телефона, управление файлами, резервами и контроль SHA-256.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.PHONE_STORAGE
        ),
        AndroidModule(
            id = "sync",
            title = "Синхронизация",
            description = "Серверный Device Gateway relay, OAuth 2.0 token introspection и постоянная защита от повторной доставки реализованы; внешний pairing/identity issuer, TLS deployment и durable Android outbox ещё требуют интеграции.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.DEVICE_NETWORK
        ),
        AndroidModule(
            id = "settings",
            title = "Настройки и подключения",
            description = "Настройка AI backend, локальной модели и защищённого WebSocket.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.SETTINGS
        ),
        AndroidModule(
            id = "maps",
            title = "WinOLS / Карты",
            description = "Редактор карт калибровок и анализ осей требуют отдельной рабочей панели.",
            state = AndroidModuleState.PLANNED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        ),
        AndroidModule(
            id = "damos",
            title = "DAMOS / A2L",
            description = "Импорт, разбор и сопоставление описаний ECU пока не подключены к Android UI.",
            state = AndroidModuleState.PLANNED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        ),
        AndroidModule(
            id = "tuning",
            title = "Тюнинг",
            description = "Рабочие процессы калибровки и проверки изменений требуют реализации.",
            state = AndroidModuleState.PLANNED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        ),
        AndroidModule(
            id = "devagent",
            title = "DevAgent",
            description = "Мониторинг статуса, возможностей, предложений знаний и результатов проверки подключённых агентов. Команды и выполнение кода с телефона не разрешены.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.DEV_AGENT
        ),
        AndroidModule(
            id = "learning",
            title = "Обучение ИИ",
            description = "Выбор проверенных датасетов, запуск и мониторинг серверных SFT/DPO заданий, независимая holdout-проверка и owner-approved реестр адаптеров. On-device training и установка адаптеров на Android не реализованы.",
            state = AndroidModuleState.PARTIAL,
            entryPoint = AndroidModuleEntryPoint.TRAINING_ENGINE
        ),
        AndroidModule(
            id = "media",
            title = "Видео / аудио",
            description = "Медиаанализ и обработка пользовательских файлов ещё не подключены.",
            state = AndroidModuleState.PLANNED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        ),
        AndroidModule(
            id = "system",
            title = "Система / ПК",
            description = "Удалённое управление ПК и мониторинг сервера требуют авторизованного канала.",
            state = AndroidModuleState.INTEGRATION_REQUIRED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        ),
        AndroidModule(
            id = "backups",
            title = "Резервные копии",
            description = "Экспорт, восстановление и проверка резервных копий пока не реализованы в Android UI.",
            state = AndroidModuleState.PLANNED,
            entryPoint = AndroidModuleEntryPoint.INFORMATION
        )
    )

    private val byId = modules.associateBy(AndroidModule::id)

    fun find(id: String): AndroidModule? = byId[id]

    fun stateLabel(state: AndroidModuleState): String = when (state) {
        AndroidModuleState.READY -> "ДОСТУПНО"
        AndroidModuleState.PARTIAL -> "ЧАСТИЧНО"
        AndroidModuleState.INTEGRATION_REQUIRED -> "ТРЕБУЕТ ИНТЕГРАЦИИ"
        AndroidModuleState.PLANNED -> "В ПЛАНЕ"
    }
}

