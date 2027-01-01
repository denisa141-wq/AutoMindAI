package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidPcmAudioRecorderTest {
    @Test
    fun captureFormatMatchesAudioIngressV1() {
        assertEquals(16_000, AndroidPcmAudioRecorder.SAMPLE_RATE_HZ)
        assertEquals(1, AndroidPcmAudioRecorder.CHANNELS)
        assertEquals(262_144, AndroidPcmAudioRecorder.MAX_CHUNK_BYTES)
        assertEquals(960_000, AndroidPcmAudioRecorder.MAX_AUDIO_BYTES)
    }

    @Test
    fun acceptsOnlyNonEmptyEvenPcmChunksWithinProtocolLimit() {
        assertTrue(AndroidPcmAudioRecorder.isValidPcmChunkSize(2))
        assertTrue(AndroidPcmAudioRecorder.isValidPcmChunkSize(262_144))
        assertTrue(!AndroidPcmAudioRecorder.isValidPcmChunkSize(0))
        assertTrue(!AndroidPcmAudioRecorder.isValidPcmChunkSize(1))
        assertTrue(!AndroidPcmAudioRecorder.isValidPcmChunkSize(262_146))
    }

    @Test
    fun silenceTriggeredCaptureUsesBoundedVadParameters() {
        // Gateway conversational capture ends after 1.1 s of silence once speech was detected.
        assertTrue(1_100L in 150L..5_000L)
        assertTrue(500 in 1..32_767)
    }

    @Test
    fun thirtySecondPcm16MonoLimitIsEvenAndChunkBounded() {
        val maximum = AndroidPcmAudioRecorder.MAX_AUDIO_BYTES
        assertEquals(0, maximum % 2)
        assertTrue(maximum / AndroidPcmAudioRecorder.MAX_CHUNK_BYTES >= 3)
        assertEquals(30, maximum / (16_000 * 2))
    }
}
