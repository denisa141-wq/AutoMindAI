package com.automindai

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class MicrophoneReleaseBarrierTest {
    @Test
    fun waitsForBothActiveMicrophonePaths() {
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = true,
            expectsAudioRecord = true
        )

        barrier.markAudioRecordReleased()
        assertFalse(barrier.isReady())
        assertFalse(barrier.isReleaseConfirmed())

        barrier.markSpeechRecognizerReleased()
        assertTrue(barrier.isReady())
        assertTrue(barrier.isReleaseConfirmed())
    }

    @Test
    fun speechRecognizerTimeoutFailsClosed() {
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = true,
            expectsAudioRecord = false
        )

        barrier.markSpeechRecognizerReleaseUnconfirmed()

        assertTrue(barrier.isReady())
        assertFalse(barrier.isReleaseConfirmed())
    }

    @Test
    fun audioRecordOnlyPathWaitsForRelease() {
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = false,
            expectsAudioRecord = true
        )

        assertFalse(barrier.isReady())
        barrier.markAudioRecordReleased()
        assertTrue(barrier.isReady())
        assertTrue(barrier.isReleaseConfirmed())
    }

    @Test
    fun idleMicrophonePathsAreImmediatelyReady() {
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = false,
            expectsAudioRecord = false
        )

        assertTrue(barrier.isReady())
        assertTrue(barrier.isReleaseConfirmed())
    }
}
