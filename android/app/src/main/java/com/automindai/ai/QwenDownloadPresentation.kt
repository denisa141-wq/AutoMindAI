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
        fun from(snapshot: QwenModelDownload.Snapshot, error: String): QwenDownloadPresentation {
            val statusText = when (snapshot.state) {
                QwenModelDownload.STATE_READY ->
                    "Файл модели установлен и прошёл SHA-256 проверку. Запуск inference на этом устройстве ещё не подтверждён."
                QwenModelDownload.STATE_QUEUED ->
                    "Загрузка модели: ${snapshot.percent}% (${snapshot.downloadedBytes / (1024 * 1024)} / ${snapshot.totalBytes / (1024 * 1024)} МБ)."
                QwenModelDownload.STATE_FAILED ->
                    "Ошибка загрузки/установки модели. Причина: $error"
                QwenModelDownload.STATE_CANCELLED ->
                    "Загрузка отменена. Можно запустить повторно."
                else -> if (error.isNotBlank() && error != "неизвестна") {
                    "Автоматическая загрузка Qwen3 не запущена: $error"
                } else {
                    "Qwen3 0.6B автоматически загружается по Wi-Fi при первом запуске. После установки модель работает без интернета."
                }
            }
            val buttonText = when (snapshot.state) {
                QwenModelDownload.STATE_READY -> "Модель установлена"
                QwenModelDownload.STATE_QUEUED -> "Отменить загрузку"
                QwenModelDownload.STATE_FAILED, QwenModelDownload.STATE_CANCELLED ->
                    "Повторить загрузку"
                else -> "Загрузить Qwen3 вручную"
            }
            return QwenDownloadPresentation(
                statusText = statusText,
                buttonText = buttonText,
                downloadEnabled = snapshot.state != QwenModelDownload.STATE_READY
            )
        }
    }
}
