package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class QwenDownloadPresentationTest {
    @Test
    fun readyStateDisablesDownloadAndDoesNotClaimInferenceWasTested() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_READY), ""
        )
        assertFalse(result.downloadEnabled)
        assertEquals("Модель установлена", result.buttonText)
        assertTrue(result.statusText.contains("Запуск inference"))
        assertTrue(result.statusText.contains("ещё не подтверждён"))
    }

    @Test
    fun queuedStateShowsProgressAndCancelAction() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(
                QwenModelDownload.STATE_QUEUED,
                downloadedBytes = 50L * 1024 * 1024,
                totalBytes = 100L * 1024 * 1024
            ), ""
        )
        assertTrue(result.downloadEnabled)
        assertEquals("Отменить загрузку", result.buttonText)
        assertTrue(result.statusText.contains("50%"))
    }

    @Test
    fun failedAndCancelledStatesAllowRetry() {
        val failed = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_FAILED), "checksum mismatch"
        )
        assertTrue(failed.downloadEnabled)
        assertEquals("Повторить загрузку", failed.buttonText)
        assertTrue(failed.statusText.contains("checksum mismatch"))

        val cancelled = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_CANCELLED), ""
        )
        assertTrue(cancelled.downloadEnabled)
        assertEquals("Повторить загрузку", cancelled.buttonText)
    }

    @Test
    fun unknownStateOffersInstallAction() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot("unknown"), ""
        )
        assertTrue(result.downloadEnabled)
        assertEquals("Установить Qwen3 0.6B (около 610 МБ)", result.buttonText)
        assertEquals("Локальная модель не установлена.", result.statusText)
    }
}
