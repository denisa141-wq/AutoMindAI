package com.automindai

import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import okio.ByteString
import java.net.URI
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/**
 * Authenticated WSS chat transport with bounded reconnect after transient failures.
 * Authentication failures are terminal: the client never retries a rejected token.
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

internal object ChatSocketReconnectPolicy {
    const val MAX_RETRIES = 5
    private val delaysMs = longArrayOf(1_000L, 2_000L, 4_000L, 8_000L, 16_000L)

    fun delayMs(retryNumber: Int): Long? =
        if (retryNumber in 1..MAX_RETRIES) delaysMs[retryNumber - 1] else null

    fun isAuthenticationFailure(httpCode: Int?): Boolean = httpCode == 401 || httpCode == 403

    // Protocol, payload, and policy violations are terminal. Reconnecting with
    // the same configuration cannot repair them and only creates noisy retries.
    fun shouldReconnectAfterClose(webSocketCode: Int): Boolean =
        webSocketCode !in setOf(1000, 1002, 1003, 1007, 1008, 1009, 1010)
}

class ChatSocketClient(
    private val onState: (String) -> Unit,
    private val onText: (String) -> Unit,
    private val onError: (String) -> Unit
) : AutoCloseable {
    private val client = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(0, TimeUnit.MILLISECONDS)
        .pingInterval(25, TimeUnit.SECONDS)
        .build()
    private val lock = Any()
    private val retryExecutor: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { task ->
        Thread(task, "AutoMindAI-ChatWebSocketRetry").apply { isDaemon = true }
    }
    @Volatile private var webSocket: WebSocket? = null
    private var endpoint = ""
    private var bearerToken = ""
    private var generation = 0L
    private var retryCount = 0
    private var explicitlyDisconnected = true
    private var retryTask: ScheduledFuture<*>? = null
    private var stableConnectionTask: ScheduledFuture<*>? = null

    fun connect(endpoint: String, bearerToken: String) {
        disconnect()
        val validationError = validateWebSocketEndpoint(endpoint)
        if (validationError != null) {
            onState(if (validationError.startsWith("Разрешены только")) "Небезопасный адрес" else "Некорректный адрес")
            onError(validationError)
            return
        }
        if (!isValidBearerToken(bearerToken)) {
            onState("Требуется токен WebSocket")
            onError("Введите действующий bearer-токен WebSocket (20–8192 допустимых ASCII-символов).")
            return
        }
        val currentGeneration = synchronized(lock) {
            this.endpoint = endpoint.trim()
            this.bearerToken = bearerToken
            retryCount = 0
            explicitlyDisconnected = false
            ++generation
        }
        openSocket(currentGeneration)
    }

    private fun openSocket(expectedGeneration: Long) {
        val request = try {
            Request.Builder()
                .url(synchronized(lock) { endpoint })
                .header("Authorization", "Bearer ${synchronized(lock) { bearerToken }}")
                .header("X-AutoMindAI-Protocol", "1")
                .build()
        } catch (_: IllegalArgumentException) {
            stopAfterFailure(expectedGeneration, "Некорректный адрес WebSocket.")
            return
        }
        if (!request.url.isHttps) {
            stopAfterFailure(expectedGeneration, "Разрешены только защищённые WebSocket-адреса wss://.")
            return
        }
        synchronized(lock) {
            if (expectedGeneration != generation || explicitlyDisconnected) return
            retryTask?.cancel(false)
            retryTask = null
            webSocket = client.newWebSocket(request, object : WebSocketListener() {
                override fun onOpen(webSocket: WebSocket, response: Response) {
                    if (!isCurrent(expectedGeneration, webSocket)) return
                    synchronized(lock) {
                        if (expectedGeneration == generation && this@ChatSocketClient.webSocket === webSocket) {
                            stableConnectionTask?.cancel(false)
                            stableConnectionTask = retryExecutor.schedule({
                                synchronized(lock) {
                                    if (expectedGeneration == generation && this@ChatSocketClient.webSocket === webSocket) {
                                        retryCount = 0
                                    }
                                }
                            }, STABLE_CONNECTION_RESET_MS, TimeUnit.MILLISECONDS)
                        }
                    }
                    onState("Подключено к AutoMindAI")
                }

                override fun onMessage(webSocket: WebSocket, text: String) {
                    if (!isCurrent(expectedGeneration, webSocket)) return
                    if (text.toByteArray(Charsets.UTF_8).size > MAX_WEBSOCKET_MESSAGE_BYTES) {
                        onError("Ответ WebSocket превышает допустимый размер 1 МиБ.")
                        webSocket.close(1009, "Message too large")
                        return
                    }
                    onText(extractReply(text))
                }

                override fun onClosing(webSocket: WebSocket, code: Int, reason: String) {
                    if (isCurrent(expectedGeneration, webSocket)) onState("Сервер закрывает соединение: $code")
                }

                override fun onClosed(webSocket: WebSocket, code: Int, reason: String) {
                    if (!removeCurrent(expectedGeneration, webSocket)) return
                    if (!ChatSocketReconnectPolicy.shouldReconnectAfterClose(code)) {
                        synchronized(lock) {
                            if (expectedGeneration != generation) return
                            explicitlyDisconnected = true
                            bearerToken = ""
                        }
                        onState("Отключено сервером")
                    } else {
                        scheduleReconnect(expectedGeneration, "Соединение закрыто сервером ($code).")
                    }
                }

                override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
                    if (!removeCurrent(expectedGeneration, webSocket)) return
                    val code = response?.code
                    if (ChatSocketReconnectPolicy.isAuthenticationFailure(code)) {
                        synchronized(lock) {
                            if (expectedGeneration != generation) return
                            explicitlyDisconnected = true
                            bearerToken = ""
                            retryTask?.cancel(false)
                        }
                        onState("Авторизация WebSocket отклонена")
                        onError("Сервер отклонил bearer-токен (HTTP $code). Проверьте токен или получите новый.")
                    } else {
                        scheduleReconnect(expectedGeneration, t.message ?: "Соединение WebSocket потеряно.")
                    }
                }
            })
        }
        onState("Подключение с проверкой bearer-токена…")
    }

    private fun scheduleReconnect(expectedGeneration: Long, reason: String) {
        val retryNumber: Int
        val delay: Long
        synchronized(lock) {
            if (expectedGeneration != generation || explicitlyDisconnected) return
            retryNumber = retryCount + 1
            delay = ChatSocketReconnectPolicy.delayMs(retryNumber) ?: run {
                explicitlyDisconnected = true
                bearerToken = ""
                onState("Переподключение остановлено")
                onError("$reason Лимит повторных подключений исчерпан; подключитесь вручную.")
                return
            }
            retryCount = retryNumber
            retryTask?.cancel(false)
            retryTask = retryExecutor.schedule({ openSocket(expectedGeneration) }, delay, TimeUnit.MILLISECONDS)
        }
        onState("Связь потеряна. Повтор ${retryNumber}/${ChatSocketReconnectPolicy.MAX_RETRIES} через ${delay / 1000} с…")
    }

    private fun stopAfterFailure(expectedGeneration: Long, reason: String) {
        synchronized(lock) {
            if (expectedGeneration != generation) return
            explicitlyDisconnected = true
            bearerToken = ""
        }
        onState("Ошибка конфигурации WebSocket")
        onError(reason)
    }

    private fun isCurrent(expectedGeneration: Long, socket: WebSocket): Boolean = synchronized(lock) {
        expectedGeneration == generation && webSocket === socket && !explicitlyDisconnected
    }

    private fun removeCurrent(expectedGeneration: Long, socket: WebSocket): Boolean = synchronized(lock) {
        if (expectedGeneration != generation || webSocket !== socket) false else {
            webSocket = null
            stableConnectionTask?.cancel(false)
            stableConnectionTask = null
            true
        }
    }

    fun send(message: String): Boolean {
        if (message.toByteArray(Charsets.UTF_8).size > MAX_WEBSOCKET_MESSAGE_BYTES) {
            onError("Сообщение WebSocket превышает допустимый размер 1 МиБ.")
            return false
        }
        return webSocket?.send(message) ?: false
    }

    fun sendAudioChunk(payload: ByteArray): Boolean {
        if (payload.isEmpty() || payload.size > AndroidPcmAudioRecorder.MAX_CHUNK_BYTES || payload.size % 2 != 0) {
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

    fun disconnect() {
        val old = synchronized(lock) {
            generation++
            explicitlyDisconnected = true
            bearerToken = ""
            retryCount = 0
            retryTask?.cancel(false)
            retryTask = null
            stableConnectionTask?.cancel(false)
            stableConnectionTask = null
            val current = webSocket
            webSocket = null
            current
        }
        old?.close(1000, "Client disconnect")
        onState("Отключено")
    }

    override fun close() {
        disconnect()
        retryExecutor.shutdownNow()
        client.dispatcher.executorService.shutdown()
        client.connectionPool.evictAll()
    }

    private fun extractReply(raw: String): String = try {
        val json = org.json.JSONObject(raw)
        json.optString("text").ifBlank {
            json.optString("content").ifBlank { json.optString("message").ifBlank { raw } }
        }
    } catch (_: Exception) { raw }

    companion object {
        private const val STABLE_CONNECTION_RESET_MS = 60_000L

        fun isValidBearerToken(value: String): Boolean =
            value.length in 20..8192 && value.all { it in 'A'..'Z' || it in 'a'..'z' ||
                it in '0'..'9' || it == '.' || it == '_' || it == '~' || it == '+' ||
                it == '/' || it == '-' || it == '=' }
    }
}
