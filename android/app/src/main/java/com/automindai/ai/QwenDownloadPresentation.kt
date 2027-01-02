package com.automindai.ai

/**
 * Pure UI presentation mapping for the Qwen download state.
 * Keeps status wording and button policy out of Activity lifecycle code.
 */
internal data class QwenDownloadPresentation(
    val statusText: String,
    val buttonText: String,
    val downloadEnabled: Boolean
) {
    companion object {
        internal fun shouldPromptForModelSetup(
            state: String,
            promptAlreadyShown: Boolean,
            isDebugBuild: Boolean
        ): Boolean = state == QwenModelDownload.STATE_NOT_BUNDLED && !promptAlreadyShown && !isDebugBuild

        fun from(
            snapshot: QwenModelDownload.Snapshot,
            error: String,
            completedTransferAvailable: Boolean = false
        ): QwenDownloadPresentation {
            val statusText = when (snapshot.state) {
                QwenModelDownload.STATE_READY ->
                    "Файл модели установлен и прошёл SHA-256 проверку. Запуск inference на этом устройстве ещё не подтверждён."
                QwenModelDownload.STATE_QUEUED -> if (completedTransferAvailable) {
                    "Загрузка завершена (${snapshot.percent}%). Запускается проверка файла и установка модели."
                } else {
                    "Загрузка модели: ${snapshot.percent}% (${snapshot.downloadedBytes / (1024 * 1024)} / ${snapshot.totalBytes / (1024 * 1024)} МБ)."
                }
                QwenModelDownload.STATE_INSTALLING ->
                    "Проверяю SHA-256 и устанавливаю модель во внутреннюю память. Не закрывайте приложение."
                QwenModelDownload.STATE_NOT_BUNDLED ->
                    "Модель Qwen3 0.6B не включена в этот APK. Нажмите кнопку ниже для загрузки (около 610 МБ, только Wi-Fi; требуется около 1,4 ГБ свободного места). После установки инференс выполняется локально без сети."
                QwenModelDownload.STATE_FAILED -> if (completedTransferAvailable) {
                    "Файл уже загружен и сохранён. Установка не завершена: $error. Можно повторить установку без повторной загрузки."
                } else {
                    "Ошибка загрузки/установки модели. Причина: $error"
                }
                QwenModelDownload.STATE_CANCELLED ->
                    "Загрузка отменена. Можно запустить повторно."
                else -> if (error.isNotBlank() && error != "неизвестна") {
                    "Локальная модель Qwen3 не установлена. Причина: $error. Нажмите кнопку ниже, чтобы повторить установку или загрузку."
                } else {
                    "Локальная модель Qwen3 ещё не установлена. Нажмите кнопку ниже для загрузки по Wi-Fi (около 610 МБ; требуется около 1,4 ГБ свободного места). После установки чат работает без сети."
                }
            }
            val buttonText = when (snapshot.state) {
                QwenModelDownload.STATE_READY -> "Модель установлена"
                QwenModelDownload.STATE_QUEUED -> if (completedTransferAvailable) "Установить загруженную модель" else "Отменить загрузку"
                QwenModelDownload.STATE_INSTALLING -> "Установка модели…"
                QwenModelDownload.STATE_FAILED -> if (completedTransferAvailable) "Повторить установку" else "Повторить загрузку"
                QwenModelDownload.STATE_CANCELLED -> "Повторить загрузку"
                else -> "Загрузить Qwen3 вручную"
            }
            return QwenDownloadPresentation(
                statusText = statusText,
                buttonText = buttonText,
                downloadEnabled = snapshot.state != QwenModelDownload.STATE_READY &&
                    snapshot.state != QwenModelDownload.STATE_INSTALLING
            )
        }
    }
}
