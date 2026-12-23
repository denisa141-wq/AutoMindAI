package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class AndroidSpeechPresentationContractTest {
    @Test
    fun encodesStartedAndEndedWithSharedEnvelope() {
        val started = AndroidSpeechPresentationContract.speechStarted(
            "session-1", 7, "turn-42", 1_800_000_000_000
        )
        assertEquals(1, started.getInt("protocol"))
        assertEquals("speech.started", started.getString("type"))
        assertEquals("session-1", started.getString("session_id"))
        assertEquals(7L, started.getLong("sequence"))
        assertEquals("turn-42", started.getJSONObject("payload").getString("turn_id"))
        assertEquals(
            1_800_000_000_000L,
            started.getJSONObject("payload").getLong("playback_start_unix_ms")
        )

        val ended = AndroidSpeechPresentationContract.speechEnded("session-1", 9, "turn-42")
        assertEquals("speech.ended", ended.getString("type"))
        assertEquals("turn-42", ended.getJSONObject("payload").getString("turn_id"))
    }

    @Test
    fun encodesOrderedVisemeBatchUsingDesktopFieldNames() {
        val message = AndroidSpeechPresentationContract.speechVisemes(
            "session-1", 8, "turn-42", 0, 1,
            listOf(
                AndroidSpeechPresentationContract.Viseme(0, 90, "PP", 1.0f),
                AndroidSpeechPresentationContract.Viseme(90, 120, "aa", 0.85f)
            )
        )
        val payload = message.getJSONObject("payload")
        assertEquals("speech.visemes", message.getString("type"))
        assertEquals(0, payload.getInt("batch_index"))
        assertEquals(1, payload.getInt("batch_count"))
        assertEquals(2, payload.getJSONArray("events").length())
        assertEquals("aa", payload.getJSONArray("events").getJSONObject(1).getString("viseme"))
    }

    @Test
    fun rejectsInvalidSessionTurnAndSequence() {
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechEnded("", 1, "turn")
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechEnded("session", 0, "turn")
        }
        val maximumSequence = AndroidSpeechPresentationContract.speechEnded(
            "session", AndroidSpeechPresentationContract.MAX_SEQUENCE, "turn"
        )
        assertEquals(
            AndroidSpeechPresentationContract.MAX_SEQUENCE,
            maximumSequence.getLong("sequence")
        )
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechEnded(
                "session", AndroidSpeechPresentationContract.MAX_SEQUENCE + 1, "turn"
            )
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechEnded("session", 1, " ")
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechStarted("session", 1, "turn", 0)
        }
    }

    @Test
    fun rejectsInvalidVisemeBoundsOrderingAndWeights() {
        val invalidBatches = listOf(
            listOf(AndroidSpeechPresentationContract.Viseme(0, 0, "aa", 1f)),
            listOf(AndroidSpeechPresentationContract.Viseme(0, 2001, "aa", 1f)),
            listOf(AndroidSpeechPresentationContract.Viseme(0, 50, "not-a-viseme", 1f)),
            listOf(AndroidSpeechPresentationContract.Viseme(0, 50, "aa", Float.NaN)),
            listOf(
                AndroidSpeechPresentationContract.Viseme(90, 50, "aa", 1f),
                AndroidSpeechPresentationContract.Viseme(0, 50, "PP", 1f)
            )
        )
        invalidBatches.forEach { events ->
            assertThrows(IllegalArgumentException::class.java) {
                AndroidSpeechPresentationContract.speechVisemes(
                    "session", 2, "turn", 0, 1, events
                )
            }
        }
    }

    @Test
    fun rejectsBatchMetadataOutsideDesktopLimits() {
        val event = listOf(AndroidSpeechPresentationContract.Viseme(0, 50, "aa", 1f))
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechVisemes("session", 1, "turn", 1, 1, event)
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechVisemes("session", 1, "turn", 0, 9, event)
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidSpeechPresentationContract.speechVisemes(
                "session", 1, "turn", 0, 1,
                (0..64).map { AndroidSpeechPresentationContract.Viseme(it, 20, "aa", 1f) }
            )
        }
    }
}
