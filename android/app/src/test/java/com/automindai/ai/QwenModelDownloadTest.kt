package com.automindai.ai

import org.junit.Assert.assertEquals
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
        assertEquals(1_117_320_736L, QwenModelDownload.EXPECTED_BYTES)
    }
}
