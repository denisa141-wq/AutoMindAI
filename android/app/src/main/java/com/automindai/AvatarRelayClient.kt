package com.automindai

import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import org.json.JSONObject
import java.util.concurrent.TimeUnit

/**
 * Authenticated mobile-to-backend avatar presentation channel.
 *
 * This connects only to a WSS relay. It must not connect directly to the
 * desktop UE companion, whose listener is deliberately loopback-only.
 */
internal class AvatarRelayClient(
    private val onState: (String) -> Unit,
    private val onSessionReady: () -> Unit,
    private val onError: (String) -> Unit
) {
    private val client = OkHttpClient.Builder()
        .connectTimeout(12, TimeUnit.SECONDS)
        .readTimeout(0, TimeUnit.MILLISECONDS)
        .pingInterval(20, TimeUnit.SECONDS)
        .build()

    private val lock = Any()
    @Volatile private var socket: WebSocket? = null
    @Volatile private var sessionId: String? = null
    private var sequence = 0L

    fun connect(endpoint: String, bearerToken: String) {
        disconnect()
        val endpointError = validateWebSocketEndpoint(endpoint)
        if (endpointError != null) {
            onState("Адрес relay не принят")
            onError(endpointError)
            return
        }
        if (!isValidBearerToken(bearerToken)) {
            onState("Требуется токен relay")
            onError("Токен relay должен содержать 20–8192 допустимых ASCII-символов.")
            return
        }

        val request = try {
            Request.Builder()
                .url(endpoint.trim())
                .header("Authorization", "Bearer $bearerToken")
                .header("X-AutoMindAI-Protocol", "1")
                .build()
        } catch (_: IllegalArgumentException) {
            onState("Некорректный адрес relay")
            onError("Некорректный адрес WSS relay.")
            return
        }

        if (!request.url.isHttps) {
            onState("Небезопасное соединение")
            onError("Для аватара разрешён только WSS/TLS.")
            return
        }

        synchronized(lock) {
            sequence = 0L
            sessionId = null
            socket = client.newWebSocket(request, object : WebSocketListener() {
            override fun onOpen(webSocket: WebSocket, response: Response) {
                if (isCurrentSocket(webSocket)) {
                    onState("TLS-соединение установлено; проверка сессии аватара…")
                }
            }

            override fun onMessage(webSocket: WebSocket, text: String) {
                // A late callback from a replaced socket must not mutate the new session.
                if (!isCurrentSocket(webSocket)) return
                if (text.toByteArray(Charsets.UTF_8).size > MAX_MESSAGE_BYTES) {
                    fail(webSocket, "Ответ avatar relay превышает 64 КиБ.")
                    return
                }
                val message = runCatching { JSONObject(text) }.getOrNull()
                if (message == null) {
                    fail(webSocket, "Relay вернул некорректный JSON.")
                    return
                }
                when (message.optString("type")) {
                    "avatar.session.ready" -> {
                        val protocol = message.optInt("protocol", -1)
                        val id = message.optString("session_id")
                        if (protocol != PROTOCOL_VERSION || !isValidSessionId(id)) {
                            fail(webSocket, "Relay вернул неподдерживаемую версию или неверную сессию.")
                            return
                        }
                        synchronized(lock) {
                            if (socket !== webSocket) return
                            sessionId = id
                            sequence = 0L
                        }
                        if (isCurrentSocket(webSocket)) {
                            onState("Аватар: relay авторизовал сессию")
                            onSessionReady()
                        }
                    }
                    "avatar.error" -> {
                        if (isCurrentSocket(webSocket)) {
                            onError(message.optString("message").take(MAX_ERROR_CHARS))
                            onState("Ошибка avatar relay")
                        }
                    }
                    "avatar.session.closed" -> {
                        val current = synchronized(lock) {
                            if (socket === webSocket) {
                                sessionId = null
                                true
                            } else false
                        }
                        if (current) onState("Сессия аватара закрыта")
                    }
                    "avatar.pong" -> Unit
                    else -> fail(webSocket, "Relay прислал неизвестное событие.")
                }
            }

            override fun onClosed(webSocket: WebSocket, code: Int, reason: String) {
                val current = synchronized(lock) {
                    if (socket === webSocket) {
                        socket = null
                        sessionId = null
                        true
                    } else false
                }
                if (current) onState("Аватар отключён")
            }

            override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
                val current = synchronized(lock) {
                    if (socket === webSocket) {
                        socket = null
                        sessionId = null
                        true
                    } else false
                }
                if (current) {
                    onState("Нет соединения с avatar relay")
                    onError(t.message ?: "Не удалось подключиться к avatar relay.")
                }
            }
            })
        }
        onState("Подключение к avatar relay…")
    }

    fun sendState(activity: String, emotion: ConversationMoodAnalyzer.State): Boolean =
        sendSequenced { id, nextSequence ->
            AndroidSpeechPresentationContract.avatarState(
                id,
                nextSequence,
                activity,
                AndroidSpeechPresentationContract.EmotionChannels(
                    joy = emotion.joy,
                    sadness = emotion.sadness,
                    surprise = emotion.surprise,
                    empathy = emotion.empathy,
                    interest = emotion.interest,
                    fatigue = emotion.fatigue,
                    motivation = emotion.motivation,
                    curiosity = emotion.curiosity
                )
            )
        }

    fun sendSpeechStarted(turnId: String, playbackStartUnixMs: Long): Boolean =
        sendSequenced { id, nextSequence ->
            AndroidSpeechPresentationContract.speechStarted(id, nextSequence, turnId, playbackStartUnixMs)
        }

    fun sendSpeechEnded(turnId: String): Boolean =
        sendSequenced { id, nextSequence ->
            AndroidSpeechPresentationContract.speechEnded(id, nextSequence, turnId)
        }

    /**
     * Sequence allocation and WebSocket enqueue must be one atomic operation.
     * Otherwise concurrent avatar-state and speech callbacks can enqueue packets
     * in the reverse order from their monotonically increasing sequence numbers.
     */
    private inline fun sendSequenced(
        build: (sessionId: String, sequence: Long) -> JSONObject
    ): Boolean = synchronized(lock) {
        val id = sessionId ?: return@synchronized false
        if (sequence >= AndroidSpeechPresentationContract.MAX_SEQUENCE) return@synchronized false
        val nextSequence = sequence + 1L
        val envelope = try {
            build(id, nextSequence)
        } catch (_: IllegalArgumentException) {
            return@synchronized false
        }
        // Never reuse a sequence after an enqueue attempt: a false result must
        // not cause a potentially ambiguous packet number to be replayed.
        sequence = nextSequence
        sendEnvelope(envelope)
    }

    fun disconnect() {
        val old = synchronized(lock) {
            sessionId = null
            sequence = 0L
            val current = socket
            socket = null
            current
        }
        old?.close(1000, "Mobile client disconnect")
        onState("Аватар отключён")
    }

    private fun sendEnvelope(envelope: JSONObject): Boolean {
        val payload = envelope.toString()
        if (payload.toByteArray(Charsets.UTF_8).size > MAX_MESSAGE_BYTES) return false
        return socket?.send(payload) ?: false
    }

    private fun fail(webSocket: WebSocket, reason: String) {
        val current = synchronized(lock) {
            if (socket === webSocket) {
                socket = null
                sessionId = null
                true
            } else false
        }
        if (!current) return
        onError(reason)
        onState("Протокол avatar relay отклонён")
        webSocket.close(1008, "Invalid avatar relay response")
    }

    private fun isCurrentSocket(webSocket: WebSocket): Boolean =
        synchronized(lock) { socket === webSocket }

    companion object {
        const val PROTOCOL_VERSION = 1
        const val MAX_MESSAGE_BYTES = 64 * 1024
        const val MAX_ERROR_CHARS = 256

        fun isValidBearerToken(value: String): Boolean =
            value.length in 20..8192 &&
                value.all { it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' ||
                    it == '.' || it == '_' || it == '~' || it == '+' ||
                    it == '/' || it == '-' || it == '=' }

        fun isValidSessionId(value: String): Boolean =
            value.isNotBlank() && value.length <= 128 &&
                value.all { it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' ||
                    it == '.' || it == '_' || it == ':' || it == '-' }
    }
}
