package com.automindai

import org.json.JSONObject

/**
 * Android client-side contract for the authenticated Faster-Whisper audio ingress.
 *
 * This class validates and encodes the documented v1 control frames. It does not
 * open a socket, record microphone audio, or claim that a gateway is connected.
 */
internal object AndroidAudioIngressContract {
    const val PROTOCOL = "automindai.audio"
    const val VERSION = 1
    const val SAMPLE_RATE_HZ = 16_000
    const val CHANNELS = 1
    const val MAX_CONTROL_BYTES = 8 * 1024
    const val MAX_CHUNK_BYTES = 262_144
    const val MAX_AUDIO_BYTES = 960_000
    const val MAX_REQUEST_ID_CHARS = 64
    const val MAX_SESSION_ID_CHARS = 64

    data class StreamState(
        val sessionId: String,
        val requestId: String,
        val nextSequence: Long = 0,
        val totalBytes: Int = 0
    )

    fun start(sessionId: String, requestId: String): JSONObject {
        validId(sessionId, MAX_SESSION_ID_CHARS, "session_id")
        validId(requestId, MAX_REQUEST_ID_CHARS, "request_id")
        return JSONObject()
            .put("protocol", PROTOCOL)
            .put("version", VERSION)
            .put("type", "audio.start")
            .put("session_id", sessionId)
            .put("request_id", requestId)
            .put("encoding", "pcm_s16le")
            .put("sample_rate_hz", SAMPLE_RATE_HZ)
            .put("channels", CHANNELS)
    }

    /** Validate one raw PCM16LE binary frame and return the next immutable state. */
    fun acceptChunk(state: StreamState, pcm: ByteArray): StreamState {
        require(pcm.isNotEmpty() && pcm.size <= MAX_CHUNK_BYTES) {
            "Audio chunk must contain 1..262144 bytes"
        }
        require(pcm.size % 2 == 0) { "PCM16LE chunks must have an even byte count" }
        require(state.totalBytes <= MAX_AUDIO_BYTES - pcm.size) {
            "Audio request exceeds the 30-second limit"
        }
        require(state.nextSequence >= 0) { "Invalid audio sequence" }
        return state.copy(
            nextSequence = Math.addExact(state.nextSequence, 1L),
            totalBytes = state.totalBytes + pcm.size
        )
    }

    fun end(state: StreamState): JSONObject {
        require(state.totalBytes > 0 && state.nextSequence > 0) { "Empty audio streams are rejected" }
        return control("audio.end", state).put("last_sequence", state.nextSequence - 1)
    }

    fun cancel(state: StreamState): JSONObject = control("audio.cancel", state)

    private fun control(type: String, state: StreamState): JSONObject {
        validId(state.sessionId, MAX_SESSION_ID_CHARS, "session_id")
        validId(state.requestId, MAX_REQUEST_ID_CHARS, "request_id")
        return JSONObject()
            .put("protocol", PROTOCOL)
            .put("version", VERSION)
            .put("type", type)
            .put("session_id", state.sessionId)
            .put("request_id", state.requestId)
    }

    private fun validId(value: String, maximum: Int, field: String) {
        require(value.isNotEmpty() && value.length <= maximum &&
            value.all { it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' ||
                it == '.' || it == '_' || it == ':' || it == '-' }) {
            "$field must contain 1..$maximum permitted ASCII characters"
        }
    }
}
