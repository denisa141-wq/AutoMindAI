package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class AndroidAudioIngressContractTest {
    @Test
    fun encodesVersionedPcm16MonoStartFrame() {
        val frame = AndroidAudioIngressContract.start("session-1", "request-1")
        assertEquals("automindai.audio", frame.getString("protocol"))
        assertEquals(1, frame.getInt("version"))
        assertEquals("audio.start", frame.getString("type"))
        assertEquals("pcm_s16le", frame.getString("encoding"))
        assertEquals(16_000, frame.getInt("sample_rate_hz"))
        assertEquals(1, frame.getInt("channels"))
    }

    @Test
    fun acceptsBoundedContiguousChunksAndEncodesFinalSequence() {
        val initial = AndroidAudioIngressContract.StreamState("s", "r")
        val afterFirst = AndroidAudioIngressContract.acceptChunk(initial, ByteArray(320))
        val afterSecond = AndroidAudioIngressContract.acceptChunk(afterFirst, ByteArray(640))
        assertEquals(2L, afterSecond.nextSequence)
        assertEquals(960, afterSecond.totalBytes)
        val end = AndroidAudioIngressContract.end(afterSecond)
        assertEquals("audio.end", end.getString("type"))
        assertEquals(1L, end.getLong("last_sequence"))
    }

    @Test
    fun rejectsEmptyOddOversizedAndOverDurationChunks() {
        val state = AndroidAudioIngressContract.StreamState("s", "r")
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.acceptChunk(state, byteArrayOf())
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.acceptChunk(state, ByteArray(3))
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.acceptChunk(state, ByteArray(262_146))
        }
        val atLimit = state.copy(totalBytes = AndroidAudioIngressContract.MAX_AUDIO_BYTES)
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.acceptChunk(atLimit, ByteArray(2))
        }
    }

    @Test
    fun rejectsEmptyEndAndMalformedIdentifiers() {
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.end(AndroidAudioIngressContract.StreamState("s", "r"))
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.start("bad/session", "request")
        }
        assertThrows(IllegalArgumentException::class.java) {
            AndroidAudioIngressContract.start("session", "")
        }
    }

    @Test
    fun emitsCancellationForActiveRequest() {
        val state = AndroidAudioIngressContract.StreamState("session", "request", 1, 320)
        val cancel = AndroidAudioIngressContract.cancel(state)
        assertEquals("audio.cancel", cancel.getString("type"))
        assertEquals("session", cancel.getString("session_id"))
        assertEquals("request", cancel.getString("request_id"))
    }
}
