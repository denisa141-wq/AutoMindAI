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
    fun voiceActivityThresholdRejectsSilenceAndAcceptsSpeech() {
        assertTrue(!AndroidPcmAudioRecorder.isSpeechLevel(0, 500))
        assertTrue(!AndroidPcmAudioRecorder.isSpeechLevel(499, 500))
        assertTrue(AndroidPcmAudioRecorder.isSpeechLevel(500, 500))
        assertTrue(AndroidPcmAudioRecorder.isSpeechLevel(2_000, 500))
        assertTrue(!AndroidPcmAudioRecorder.isSpeechLevel(32_767, 0))
    }

    @Test
    fun silenceEndpointingRequiresDetectedSpeechAndElapsedTimeout() {
        assertTrue(!AndroidPcmAudioRecorder.shouldEndAfterSilence(false, 2_000, 0, 1_100))
        assertTrue(!AndroidPcmAudioRecorder.shouldEndAfterSilence(true, 1_099, 0, 1_100))
        assertTrue(AndroidPcmAudioRecorder.shouldEndAfterSilence(true, 1_100, 0, 1_100))
        assertTrue(!AndroidPcmAudioRecorder.shouldEndAfterSilence(true, 2_000, 0, 0))
        assertTrue(!AndroidPcmAudioRecorder.shouldEndAfterSilence(true, 999, 1_000, 1_100))
    }

    @Test
    fun thirtySecondPcm16MonoLimitIsEvenAndChunkBounded() {
        val maximum = AndroidPcmAudioRecorder.MAX_AUDIO_BYTES
        assertEquals(0, maximum % 2)
        assertTrue(maximum / AndroidPcmAudioRecorder.MAX_CHUNK_BYTES >= 3)
        assertEquals(30, maximum / (16_000 * 2))
    }
}
