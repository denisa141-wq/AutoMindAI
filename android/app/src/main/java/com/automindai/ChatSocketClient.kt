package com.automindai

import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import okio.ByteString
import java.net.URI
import java.util.concurrent.TimeUnit

/**
 * Validates the original WebSocket URI before OkHttp normalizes wss:// to https://.
 * OkHttp's HttpUrl intentionally represents secure WebSocket URLs as HTTPS URLs,
 * so checking HttpUrl.scheme == "wss" rejects every valid secure endpoint.
 */
private const val MAX_WEBSOCKET_ENDPOINT_CHARS = 2048
private const val MAX_WEBSOCKET_MESSAGE_BYTES = 1024 * 1024
private const val MAX_WEBSOCKET_PENDING_BYTES = 1024 * 1024

internal fun validateWebSocketEndpoint(endpoint: String): String? {
    if (endpoint.length > MAX_WEBSOCKET_ENDPOINT_CHARS) {
        return "Некорректный WebSocket-адрес. Проверьте адрес сервера."
    }
    val uri = try {
        URI(endpoint.trim())
    } catch (_: Exception) {
        return "Некорректный WebSocket-адрес. Проверьте адрес сервера."
    }

    if (!uri.scheme.equals("wss", ignoreCase = true)) {
        return "Разрешены только защищённые WebSocket-адреса wss://."
    }
    if (uri.host.isNullOrBlank() || uri.rawUserInfo != null ||
        uri.rawFragment != null || uri.port > 65535) {
        return "Некорректный WebSocket-адрес. Проверьте адрес сервера."
    }
    return null
}

class ChatSocketClient(
    private val onState: (String) -> Unit,
    private val onText: (String) -> Unit,
    private val onError: (String) -> Unit
) {
    private val client = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(0, TimeUnit.MILLISECONDS)
        .pingInterval(25, TimeUnit.SECONDS)
        .build()

    @Volatile private var webSocket: WebSocket? = null

    @Synchronized
    fun connect(endpoint: String) {
        disconnect()
        val validationError = validateWebSocketEndpoint(endpoint)
        if (validationError != null) {
            val insecure = validationError.startsWith("Разрешены только")
            onState(if (insecure) "Небезопасный адрес" else "Некорректный адрес")
            onError(validationError)
            return
        }

        val request = try {
            Request.Builder().url(endpoint.trim()).build()
        } catch (_: IllegalArgumentException) {
            onState("Некорректный адрес")
            onError("Некорректный WebSocket-адрес. Проверьте адрес сервера.")
            return
        }
        // OkHttp normalizes wss:// to an HTTPS HttpUrl internally.
        if (!request.url.isHttps) {
            onState("Небезопасный адрес")
            onError("Разрешены только защищённые WebSocket-адреса wss://.")
            return
        }

        webSocket = client.newWebSocket(request, object : WebSocketListener() {
            override fun onOpen(webSocket: WebSocket, response: Response) {
                onState("Подключено к AutoMindAI")
            }

            override fun onMessage(webSocket: WebSocket, text: String) {
                if (text.toByteArray(Charsets.UTF_8).size > MAX_WEBSOCKET_MESSAGE_BYTES) {
                    onError("Ответ WebSocket превышает допустимый размер 1 МиБ.")
                    webSocket.close(1009, "Message too large")
                    return
                }
                onText(extractReply(text))
            }

            override fun onClosing(webSocket: WebSocket, code: Int, reason: String) {
                onState("Сервер закрывает соединение: $code")
            }

            override fun onClosed(webSocket: WebSocket, code: Int, reason: String) {
                onState("Отключено")
            }

            override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
                onState("Ошибка соединения")
                onError(t.message ?: "Не удалось подключиться к серверу.")
            }
        })
        onState("Подключение…")
    }

    fun send(message: String): Boolean {
        if (message.toByteArray(Charsets.UTF_8).size > MAX_WEBSOCKET_MESSAGE_BYTES) {
            onError("Сообщение WebSocket превышает допустимый размер 1 МиБ.")
            return false
        }
        return webSocket?.send(message) ?: false
    }

    /**
     * Send one raw PCM binary frame. The authenticated gateway assigns the
     * contiguous sequence number from frame arrival order, per protocol v1.
     * A bounded OkHttp queue prevents microphone capture from growing memory
     * without limit when the network is slower than the recorder.
     */
    fun sendAudioChunk(payload: ByteArray): Boolean {
        if (payload.isEmpty() || payload.size > AndroidPcmAudioRecorder.MAX_CHUNK_BYTES ||
            payload.size % 2 != 0) {
            onError("Некорректный PCM16LE аудиофрагмент.")
            return false
        }
        val socket = webSocket ?: return false
        if (socket.queueSize() > MAX_WEBSOCKET_PENDING_BYTES - payload.size) {
            onError("Сеть не успевает передавать аудио. Запись остановлена.")
            return false
        }
        return socket.send(ByteString.of(*payload))
    }

    @Synchronized
    fun disconnect() {
        webSocket?.close(1000, "Client disconnect")
        webSocket = null
        onState("Отключено")
    }

    private fun extractReply(raw: String): String {
        return try {
            val json = org.json.JSONObject(raw)
            json.optString("text").ifBlank {
                json.optString("content").ifBlank {
                    json.optString("message").ifBlank { raw }
                }
            }
        } catch (_: Exception) {
            raw
        }
    }
}
