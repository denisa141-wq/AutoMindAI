package com.automindai

import org.json.JSONArray
import org.json.JSONObject

/**
 * Android-side encoder for the versioned avatar presentation event contract.
 * Transport authentication and session assignment belong to AvatarRelayClient;
 * this codec only creates bounded presentation events for an authenticated relay.
 */
internal object AndroidSpeechPresentationContract {
    const val PROTOCOL_VERSION = 1
    const val MAX_TURN_ID_CHARS = 128
    const val MAX_SESSION_ID_CHARS = 128
    const val MAX_EVENTS_PER_BATCH = 64
    const val MAX_BATCH_COUNT = 8
    const val MAX_OFFSET_MS = 30_000
    const val MAX_EVENT_DURATION_MS = 2_000
    // JSON numbers are interoperable with the desktop C++ decoder only up to 2^53 - 1.
    const val MAX_SEQUENCE = 9_007_199_254_740_991L

    private val supportedVisemes = setOf(
        "sil", "PP", "FF", "TH", "DD", "kk", "CH", "SS",
        "nn", "RR", "aa", "E", "ih", "oh", "ou",
        "RU_DENTAL", "RU_PALATAL", "RU_SIBILANT", "RU_POSTALVEOLAR",
        "RU_VELAR", "RU_TRILL", "RU_LATERAL"
    )

    data class Viseme(
        val offsetMs: Int,
        val durationMs: Int,
        val viseme: String,
        val weight: Float
    )

    data class EmotionChannels(
        val joy: Float = 0f,
        val sadness: Float = 0f,
        val surprise: Float = 0f,
        val empathy: Float = 0f,
        val interest: Float = 0f,
        val fatigue: Float = 0f,
        val motivation: Float = 0f,
        val curiosity: Float = 0f
    )

    fun avatarState(
        sessionId: String,
        sequence: Long,
        activity: String,
        emotion: EmotionChannels
    ): JSONObject {
        require(activity in setOf("idle", "listening", "thinking", "speaking", "interrupted", "error")) {
            "Unsupported avatar activity"
        }
        val channels = linkedMapOf(
            "joy" to emotion.joy,
            "sadness" to emotion.sadness,
            "surprise" to emotion.surprise,
            "empathy" to emotion.empathy,
            "interest" to emotion.interest,
            "fatigue" to emotion.fatigue,
            "motivation" to emotion.motivation,
            "curiosity" to emotion.curiosity
        )
        channels.forEach { (name, value) ->
            require(value.isFinite() && value in 0f..1f) { "Emotion channel $name must be finite and in [0,1]" }
        }
        val encodedEmotion = JSONObject()
        channels.forEach { (name, value) -> encodedEmotion.put(name, value.toDouble()) }
        return envelope(
            "avatar.state", sessionId, sequence,
            JSONObject().put("activity", activity).put("emotion", encodedEmotion)
        )
    }

    fun speechStarted(
        sessionId: String,
        sequence: Long,
        turnId: String,
        playbackStartUnixMs: Long
    ): JSONObject {
        require(playbackStartUnixMs > 0) { "playback_start_unix_ms must be positive" }
        return envelope(
            "speech.started", sessionId, sequence,
            JSONObject()
                .put("turn_id", validTurnId(turnId))
                .put("playback_start_unix_ms", playbackStartUnixMs)
        )
    }

    fun speechVisemes(
        sessionId: String,
        sequence: Long,
        turnId: String,
        batchIndex: Int,
        batchCount: Int,
        events: List<Viseme>
    ): JSONObject {
        validTurnId(turnId)
        require(batchCount in 1..MAX_BATCH_COUNT) { "batch_count outside protocol bounds" }
        require(batchIndex in 0 until batchCount) { "batch_index outside batch_count" }
        require(events.size in 1..MAX_EVENTS_PER_BATCH) { "viseme batch must contain 1..64 events" }

        var previousEventEndMs = -1
        val encodedEvents = JSONArray()
        events.forEach { event ->
            require(event.offsetMs in 0..MAX_OFFSET_MS) { "viseme offset outside protocol bounds" }
            require(event.durationMs in 1..MAX_EVENT_DURATION_MS) { "viseme duration outside protocol bounds" }
            require(event.offsetMs >= previousEventEndMs) {
                "viseme events must be ordered and non-overlapping"
            }
            require(event.viseme in supportedVisemes) { "unsupported viseme: ${event.viseme}" }
            require(event.weight.isFinite() && event.weight in 0.0f..1.0f) {
                "viseme weight must be finite and in [0,1]"
            }
            previousEventEndMs = event.offsetMs + event.durationMs
            encodedEvents.put(
                JSONObject()
                    .put("offset_ms", event.offsetMs)
                    .put("duration_ms", event.durationMs)
                    .put("viseme", event.viseme)
                    .put("weight", event.weight.toDouble())
            )
        }

        return envelope(
            "speech.visemes", sessionId, sequence,
            JSONObject()
                .put("turn_id", turnId)
                .put("batch_index", batchIndex)
                .put("batch_count", batchCount)
                .put("events", encodedEvents)
        )
    }

    fun speechEnded(sessionId: String, sequence: Long, turnId: String): JSONObject =
        envelope(
            "speech.ended", sessionId, sequence,
            JSONObject().put("turn_id", validTurnId(turnId))
        )

    private fun validTurnId(value: String): String {
        require(value.isNotBlank() && value.length <= MAX_TURN_ID_CHARS) {
            "turn_id must contain 1..128 characters"
        }
        return value
    }

    private fun envelope(
        type: String,
        sessionId: String,
        sequence: Long,
        payload: JSONObject
    ): JSONObject {
        require(sessionId.isNotBlank() && sessionId.length <= MAX_SESSION_ID_CHARS) {
            "session_id must contain 1..128 characters"
        }
        require(sequence in 1..MAX_SEQUENCE) { "sequence outside the interoperable JSON integer range" }
        return JSONObject()
            .put("protocol", PROTOCOL_VERSION)
            .put("type", type)
            .put("session_id", sessionId)
            .put("sequence", sequence)
            .put("payload", payload)
    }
}
