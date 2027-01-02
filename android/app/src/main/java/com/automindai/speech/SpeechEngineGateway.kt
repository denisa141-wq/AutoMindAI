package com.automindai.speech

import okhttp3.Call
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.MultipartBody
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.Response
import org.json.JSONObject
import java.io.Closeable
import java.io.IOException
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Client for the AutoMindAI on-premises speech gateway.
 *
 * The gateway hosts Faster-Whisper (STT) and Qwen3-TTS (TTS). The Android app
 * sends bounded PCM/WAV data and receives text or encoded audio. No audio is
 * persisted by this client. HTTPS is mandatory; use a trusted certificate.
 */
class SpeechEngineGateway(
    private val baseUrl: String,
    private val bearerToken: String,
    private val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(10, TimeUnit.SECONDS)
        .readTimeout(120, TimeUnit.SECONDS)
        .writeTimeout(30, TimeUnit.SECONDS)
        .callTimeout(150, TimeUnit.SECONDS)
        .build()
) : Closeable {
    data class SpeechResult(val bytes: ByteArray, val contentType: String)

    private val activeCalls = ConcurrentHashMap.newKeySet<Call>()
    private val cancelled = AtomicBoolean(false)

    init {
        require(validateBaseUrl(baseUrl) == null) {
            validateBaseUrl(baseUrl) ?: "Invalid speech gateway URL"
        }
        require(bearerToken.isNotBlank()) { "Speech gateway token is required" }
    }

    /** Wrap the recorder's mono PCM16LE 16 kHz bytes as WAV and submit to Faster-Whisper. */
    fun transcribePcm16(pcmBytes: ByteArray): String {
        require(pcmBytes.isNotEmpty() && pcmBytes.size <= MAX_PCM_BYTES && pcmBytes.size % 2 == 0) {
            "PCM payload size is invalid"
        }
        return transcribe(pcm16ToWav(pcmBytes))
    }

    /** Submit a mono PCM16LE 16 kHz WAV file to Faster-Whisper. */
    fun transcribe(wavBytes: ByteArray): String {
        require(wavBytes.size in MIN_WAV_BYTES..MAX_AUDIO_BYTES) { "Audio payload size is invalid" }
        require(isPcmWav(wavBytes)) { "Expected a PCM WAV container" }
        val fileBody = wavBytes.toRequestBody("audio/wav".toMediaType())
        val multipart = MultipartBody.Builder()
            .setType(MultipartBody.FORM)
            .addFormDataPart("file", "capture.wav", fileBody)
            .addFormDataPart("language", "ru")
            .addFormDataPart("task", "transcribe")
            .build()
        val request = request("$baseUrl/v1/audio/transcriptions")
            .post(multipart)
            .build()
        return execute(request) { response ->
            val body = response.body?.string().orEmpty()
            check(response.isSuccessful) { safeError(response, body) }
            val json = JSONObject(body)
            json.optString("text").trim().also {
                check(it.isNotEmpty()) { "Speech gateway returned empty transcription" }
            }
        }
    }

    /** Request Qwen3-TTS audio. The service returns audio bytes, not base64 JSON. */
    fun synthesize(text: String, speaker: String = "Ryan", language: String = "Russian"): SpeechResult {
        require(text.isNotBlank() && text.length <= MAX_TEXT_CHARS) { "TTS text length is invalid" }
        require(speaker.matches(Regex("[A-Za-z0-9_.-]{1,64}"))) { "Invalid TTS speaker id" }
        val payload = JSONObject()
            .put("text", text)
            .put("speaker", speaker)
            .put("language", language)
            .put("stream", false)
            .toString()
            .toRequestBody(JSON)
        val request = request("$baseUrl/v1/audio/speech")
            .post(payload)
            .build()
        return execute(request) { response ->
            check(response.isSuccessful) {
                safeError(response, response.body?.string().orEmpty())
            }
            val type = response.header("Content-Type").orEmpty().substringBefore(';')
            check(type == "audio/wav" || type == "audio/mpeg" || type == "audio/ogg") {
                "Unsupported TTS content type"
            }
            val bytes = response.body?.bytes() ?: ByteArray(0)
            check(bytes.isNotEmpty() && bytes.size <= MAX_TTS_BYTES) { "TTS audio size is invalid" }
            SpeechResult(bytes, type)
        }
    }

    private fun request(url: String): Request.Builder = Request.Builder()
        .url(url)
        .header("Authorization", "Bearer $bearerToken")
        .header("Accept", "application/json, audio/wav, audio/mpeg, audio/ogg")

    /**
     * Cancel every request currently owned by this gateway. Safe to call from
     * the UI thread while execute() is blocked on network I/O.
     */
    internal fun cancelCurrentRequest() {
        // Mark cancellation before taking the snapshot so execute() also
        // rejects a call that is registered just after this method begins.
        cancelled.set(true)
        activeCalls.toList().forEach { call -> call.cancel() }
    }

    private inline fun <T> execute(request: Request, block: (Response) -> T): T {
        if (cancelled.get()) throw IOException("Speech gateway request cancelled")
        val call = client.newCall(request)
        activeCalls.add(call)
        if (cancelled.get()) call.cancel()
        try {
            return call.execute().use { response ->
                if (response.code == 401 || response.code == 403) {
                    error("Speech gateway authorization failed")
                }
                block(response)
            }
        } finally {
            activeCalls.remove(call)
        }
    }

    private fun safeError(response: Response, body: String): String {
        val detail = runCatching { JSONObject(body).optString("detail") }.getOrNull()
        return "Speech gateway HTTP ${response.code}" +
            if (!detail.isNullOrBlank()) ": ${detail.take(240)}" else ""
    }

    override fun close() {
        cancelCurrentRequest()
        client.connectionPool.evictAll()
    }

    companion object {
        const val MAX_PCM_BYTES = 960_000
        const val MAX_AUDIO_BYTES = MAX_PCM_BYTES + 44
        const val MAX_TTS_BYTES = 20 * 1024 * 1024
        const val MAX_TEXT_CHARS = 8_000
        private const val MIN_WAV_BYTES = 44
        private val JSON = "application/json; charset=utf-8".toMediaType()

        fun validateBaseUrl(value: String): String? {
            val trimmed = value.trim().trimEnd('/')
            if (trimmed.length !in 9..512) return "Gateway URL length is invalid"
            val uri = runCatching { java.net.URI(trimmed) }.getOrNull()
                ?: return "Gateway URL is invalid"
            if (!uri.scheme.equals("https", true)) return "Speech gateway requires HTTPS"
            if (uri.host.isNullOrBlank() || uri.rawUserInfo != null ||
                uri.rawQuery != null || uri.rawFragment != null || uri.port > 65535) {
                return "Speech gateway URL is invalid"
            }
            return null
        }

        internal fun pcm16ToWav(pcm: ByteArray): ByteArray {
            require(pcm.isNotEmpty() && pcm.size <= MAX_PCM_BYTES && pcm.size % 2 == 0)
            val out = java.nio.ByteBuffer.allocate(44 + pcm.size)
                .order(java.nio.ByteOrder.LITTLE_ENDIAN)
            out.put("RIFF".toByteArray(Charsets.US_ASCII))
            out.putInt(36 + pcm.size)
            out.put("WAVE".toByteArray(Charsets.US_ASCII))
            out.put("fmt ".toByteArray(Charsets.US_ASCII))
            out.putInt(16)
            out.putShort(1)
            out.putShort(1)
            out.putInt(16_000)
            out.putInt(32_000)
            out.putShort(2)
            out.putShort(16)
            out.put("data".toByteArray(Charsets.US_ASCII))
            out.putInt(pcm.size)
            out.put(pcm)
            return out.array()
        }

        private fun isPcmWav(data: ByteArray): Boolean =
            data.size >= 44 &&
                data[0] == 'R'.code.toByte() && data[1] == 'I'.code.toByte() &&
                data[2] == 'F'.code.toByte() && data[3] == 'F'.code.toByte() &&
                data[8] == 'W'.code.toByte() && data[9] == 'A'.code.toByte() &&
                data[10] == 'V'.code.toByte() && data[11] == 'E'.code.toByte()
    }
}
