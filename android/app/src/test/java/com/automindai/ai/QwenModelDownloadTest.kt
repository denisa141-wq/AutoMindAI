package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import java.io.File
import java.nio.file.Files
import org.junit.Test

class QwenModelDownloadTest {
    @Test
    fun progressIsZeroWhenTotalIsUnknown() {
        assertEquals(0, QwenModelDownload.Snapshot(QwenModelDownload.STATE_QUEUED, 10L, 0L).percent)
    }

    @Test
    fun progressIsCalculatedAndClamped() {
        assertEquals(50, QwenModelDownload.Snapshot(QwenModelDownload.STATE_QUEUED, 50L, 100L).percent)
        assertEquals(100, QwenModelDownload.Snapshot(QwenModelDownload.STATE_QUEUED, 150L, 100L).percent)
        assertEquals(0, QwenModelDownload.Snapshot(QwenModelDownload.STATE_QUEUED, -10L, 100L).percent)
    }

    @Test
    fun modelIntegrityPinHasExpectedFormat() {
        assertEquals(64, QwenModelDownload.EXPECTED_SHA256.length)
        assertTrue(QwenModelDownload.EXPECTED_SHA256.all { it in "0123456789abcdef" })
        assertEquals(639_446_688L, QwenModelDownload.EXPECTED_BYTES)
    }

    @Test
    fun sha256HashesActualFileContents() {
        val file = File.createTempFile("qwen-hash-test", ".bin")
        try {
            file.writeText("abc")
            assertEquals(
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                QwenModelDownload.sha256(file)
            )
        } finally {
            file.delete()
        }
    }

    @Test
    fun recoversModelWhenIdentityBackupWasNotYetCreated() {
        val dir = Files.createTempDirectory("qwen-recovery-").toFile()
        try {
            File(dir, "${QwenModelDownload.MODEL_FILE}.previous").writeText("old-model")
            File(dir, "${QwenModelDownload.MODEL_FILE}.sha256").writeText("old-identity")
            QwenModelDownload.recoverInstallState(dir)
            assertEquals("old-model", File(dir, QwenModelDownload.MODEL_FILE).readText())
            assertEquals("old-identity", File(dir, "${QwenModelDownload.MODEL_FILE}.sha256").readText())
        } finally { dir.deleteRecursively() }
    }

    @Test
    fun recoversModelAndIdentityAfterBothBackupMoves() {
        val dir = Files.createTempDirectory("qwen-recovery-").toFile()
        try {
            File(dir, "${QwenModelDownload.MODEL_FILE}.previous").writeText("old-model")
            File(dir, "${QwenModelDownload.MODEL_FILE}.sha256.previous").writeText("old-identity")
            File(dir, QwenModelDownload.MODEL_FILE).writeText("partial-model")
            QwenModelDownload.recoverInstallState(dir)
            assertEquals("old-model", File(dir, QwenModelDownload.MODEL_FILE).readText())
            assertEquals("old-identity", File(dir, "${QwenModelDownload.MODEL_FILE}.sha256").readText())
        } finally { dir.deleteRecursively() }
    }

    @Test
    fun completedDownloadDoesNotKeepReadyStateAfterModelVerificationFailure() {
        // The transfer may remain STATUS_SUCCESSFUL after the installed file
        // is removed or fails integrity verification. The UI must not reuse READY.
        assertEquals(QwenModelDownload.STATE_FAILED,
            QwenModelDownload.stateAfterSuccessfulTransfer(QwenModelDownload.STATE_READY, false))
        assertEquals(QwenModelDownload.STATE_QUEUED,
            QwenModelDownload.stateAfterSuccessfulTransfer(QwenModelDownload.STATE_QUEUED, false))
        assertEquals(QwenModelDownload.STATE_READY,
            QwenModelDownload.stateAfterSuccessfulTransfer(QwenModelDownload.STATE_READY, true))
    }

    @Test
    fun integrityVerifierRejectsSameLengthContentReplacement() {
        val file = File.createTempFile("qwen-integrity-test", ".bin")
        try {
            file.writeText("abc")
            assertTrue(QwenModelDownload.matchesIntegrity(
                file, 3L,
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
            ))
            file.writeText("abd")
            assertTrue(!QwenModelDownload.matchesIntegrity(
                file, 3L,
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
            ))
        } finally { file.delete() }
    }

    @Test
    fun missingBundledAssetOnlyResetsItsOwnFalseFailure() {
        assertTrue(QwenModelDownload.shouldMarkBundledAssetMissing(QwenModelDownload.STATE_IDLE, null, false))
        assertTrue(QwenModelDownload.shouldMarkBundledAssetMissing(QwenModelDownload.STATE_INSTALLING, null, false))
        assertTrue(!QwenModelDownload.shouldMarkBundledAssetMissing(QwenModelDownload.STATE_INSTALLING, null, true))
        assertTrue(QwenModelDownload.shouldMarkBundledAssetMissing(
            QwenModelDownload.STATE_FAILED, "Bundled model installation failed: missing asset", false
        ))
        assertTrue(!QwenModelDownload.shouldMarkBundledAssetMissing(
            QwenModelDownload.STATE_FAILED, "DownloadManager error 1008", false
        ))
        assertTrue(!QwenModelDownload.shouldMarkBundledAssetMissing(
            QwenModelDownload.STATE_QUEUED, null, true
        ))
    }

    @Test
    fun missingInstalledModelCannotKeepStaleReadyState() {
        assertEquals(QwenModelDownload.STATE_FAILED,
            QwenModelDownload.stateAfterMissingInstalledModel(QwenModelDownload.STATE_READY, false))
        assertEquals(QwenModelDownload.STATE_READY,
            QwenModelDownload.stateAfterMissingInstalledModel(QwenModelDownload.STATE_READY, true))
        assertEquals(QwenModelDownload.STATE_NOT_BUNDLED,
            QwenModelDownload.stateAfterMissingInstalledModel(QwenModelDownload.STATE_NOT_BUNDLED, false))
    }

    @Test
    fun bundledAssetIsInstalledOnlyWhenPresentAndModelIsMissing() {
        assertTrue(QwenModelDownload.shouldInstallBundledAsset(installed = false, bundledAssetAvailable = true))
        assertTrue(!QwenModelDownload.shouldInstallBundledAsset(installed = false, bundledAssetAvailable = false))
        assertTrue(!QwenModelDownload.shouldInstallBundledAsset(installed = true, bundledAssetAvailable = true))
        assertTrue(!QwenModelDownload.shouldInstallBundledAsset(installed = true, bundledAssetAvailable = false))
    }

    @Test
    fun wifiDownloadReservesDownloadAndInstallCopiesPlusHeadroom() {
        val required = QwenModelDownload.MIN_FREE_BYTES_FOR_DOWNLOAD
        assertTrue(required > QwenModelDownload.EXPECTED_BYTES * 2L)
        assertTrue(QwenModelDownload.hasEnoughFreeBytesToDownload(required))
        assertTrue(!QwenModelDownload.hasEnoughFreeBytesToDownload(required - 1L))
        assertEquals(1_413_111_104L, required)
    }

    @Test
    fun completedTransferRecoveryRetriesQueuedAndInterruptedInstallButNotFailedInstallByDefault() {
        assertTrue(
            QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_QUEUED, installed = false, transferCompleted = true
            )
        )
        assertTrue(
            QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_INSTALLING, installed = false, transferCompleted = true
            )
        )
        assertTrue(
            QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_FAILED, installed = false,
                transferCompleted = true, retryFailed = true
            )
        )
        assertTrue(
            !QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_FAILED, installed = false,
                transferCompleted = true, retryFailed = false
            )
        )
        assertTrue(
            !QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_QUEUED, installed = true, transferCompleted = true
            )
        )
        assertTrue(
            !QwenModelDownload.shouldResumeCompletedTransfer(
                QwenModelDownload.STATE_QUEUED, installed = false, transferCompleted = false
            )
        )
    }

}
