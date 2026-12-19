package com.automindai

import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import java.util.concurrent.TimeUnit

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
        val request = try {
            Request.Builder().url(endpoint).build()
        } catch (_: IllegalArgumentException) {
            onState("Некорректный адрес")
            onError("Некорректный WebSocket-адрес. Проверьте адрес сервера.")
            return
        }
        if (request.url.scheme != "wss") {
            onState("Небезопасный адрес")
            onError("Разрешены только защищённые WebSocket-адреса wss://.")
            return
        }
        webSocket = client.newWebSocket(request, object : WebSocketListener() {
            override fun onOpen(webSocket: WebSocket, response: Response) {
                onState("Подключено к AutoMindAI")
            }

            override fun onMessage(webSocket: WebSocket, text: String) {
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

    fun send(message: String): Boolean = webSocket?.send(message) ?: false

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
