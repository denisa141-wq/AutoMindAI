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
    fun idleStateExplainsManualWifiProvisioningAndStorageFailure() {
        val notBundled = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_NOT_BUNDLED), "неизвестна"
        )
        assertTrue(notBundled.statusText.contains("не включена в этот APK"))
        assertTrue(notBundled.statusText.contains("только Wi-Fi"))
        assertEquals("Загрузить Qwen3 вручную", notBundled.buttonText)

        val noSpace = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_IDLE), "Освободите 1,4 ГБ"
        )
        assertTrue(noSpace.statusText.contains("Освободите 1,4 ГБ"))
    }

    @Test
    fun firstRunPromptIsOnlyShownForMissingModelAndReleaseBuild() {
        assertTrue(QwenDownloadPresentation.shouldPromptForModelSetup(
            QwenModelDownload.STATE_NOT_BUNDLED, false, isDebugBuild = false
        ))
        assertFalse(QwenDownloadPresentation.shouldPromptForModelSetup(
            QwenModelDownload.STATE_NOT_BUNDLED, true, isDebugBuild = false
        ))
        assertFalse(QwenDownloadPresentation.shouldPromptForModelSetup(
            QwenModelDownload.STATE_READY, false, isDebugBuild = false
        ))
        assertFalse(QwenDownloadPresentation.shouldPromptForModelSetup(
            QwenModelDownload.STATE_NOT_BUNDLED, false, isDebugBuild = true
        ))
    }

    @Test
    fun unknownStateOffersInstallAction() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot("unknown"), ""
        )
        assertTrue(result.downloadEnabled)
        assertEquals("Загрузить Qwen3 вручную", result.buttonText)
        assertTrue(result.statusText.contains("не установлена"))
    }
    @Test
    fun completedDownloadOffersInstallationInsteadOfCancellation() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(
                QwenModelDownload.STATE_QUEUED,
                downloadedBytes = QwenModelDownload.EXPECTED_BYTES,
                totalBytes = QwenModelDownload.EXPECTED_BYTES
            ),
            error = "",
            completedTransferAvailable = true
        )
        assertEquals("Установить загруженную модель", result.buttonText)
        assertTrue(result.statusText.contains("Загрузка завершена"))
    }

    @Test
    fun interruptedInstallShowsInstallingAndDisablesDuplicateAction() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_INSTALLING), ""
        )
        assertEquals("Установка модели…", result.buttonText)
        assertFalse(result.downloadEnabled)
        assertTrue(result.statusText.contains("SHA-256"))
    }

    @Test
    fun failedInstallCanRetryWithoutRedownloadingWhenTransferIsRetained() {
        val result = QwenDownloadPresentation.from(
            QwenModelDownload.Snapshot(QwenModelDownload.STATE_FAILED),
            "Недостаточно места",
            completedTransferAvailable = true
        )
        assertEquals("Повторить установку", result.buttonText)
        assertTrue(result.statusText.contains("без повторной загрузки"))
    }

}
