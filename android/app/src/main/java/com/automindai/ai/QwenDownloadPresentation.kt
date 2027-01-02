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
                    "Загрузка завершена. Проверяю SHA-256 и устанавливаю модель во внутреннюю память. Не закрывайте приложение."
                QwenModelDownload.STATE_FAILED -> if (completedTransferAvailable) {
                    "Файл уже загружен и сохранён. Установка не завершена: $error. Можно повторить установку без повторной загрузки."
                } else {
                    "Ошибка загрузки/установки модели. Причина: $error"
                }
                QwenModelDownload.STATE_CANCELLED ->
                    "Загрузка отменена. Можно запустить повторно."
                else -> if (error.isNotBlank() && error != "неизвестна") {
                    "Автоматическая установка Qwen3 не завершена: $error"
                } else {
                    "Локальная модель Qwen3 0.6B не установлена. Нажмите «Загрузить Qwen3 вручную»; загрузка выполняется только по Wi-Fi. После установки чат и память работают офлайн."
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
