package com.automindai.ai

import org.json.JSONArray
import org.json.JSONObject
import java.net.ConnectException
import java.net.HttpURLConnection
import java.net.SocketTimeoutException
import java.net.URL

data class ChatReply(val text: String, val backend: String)

class FailoverChatClient(
    private val cloudBaseUrl: String,
    private val cloudModel: String,
    private val cloudApiKey: String,
    private val localBaseUrl: String,
    private val localModel: String
) {
    fun reply(userText: String): ChatReply {
        require(userText.isNotBlank()) { "Введите сообщение." }
        val messages = JSONArray()
            .put(JSONObject().put("role", "user").put("content", userText))
        val errors = mutableListOf<String>()

        // Local-first policy: keep prompts on-device whenever a local server is
        // available. Cloud is only a fallback when local inference is unavailable.
        if (localBaseUrl.isNotBlank() && localModel.isNotBlank()) {
            try {
                return ChatReply(
                    request(localBaseUrl, localModel, "", messages, local = true),
                    "Локальный сервер"
                )
            } catch (error: Exception) {
                errors += "Локальный ИИ: ${describeBackendError(error, local = true)}"
            }
        } else {
            errors += "Локальный ИИ: не заданы URL или модель"
        }

        if (cloudBaseUrl.isNotBlank() && cloudModel.isNotBlank() && cloudApiKey.isNotBlank()) {
            try {
                return ChatReply(
                    request(cloudBaseUrl, cloudModel, cloudApiKey, messages, local = false),
                    "Облако"
                )
            } catch (error: Exception) {
                errors += "Облако: ${describeBackendError(error, local = false)}"
            }
        } else {
            errors += "Облако: не заданы URL, модель или API-ключ"
        }
        throw IllegalStateException(errors.joinToString("\\n"))
    }

    private fun describeBackendError(error: Exception, local: Boolean): String {
        val causes = generateSequence(error as Throwable?) { it.cause }.toList()
        if (local && causes.any { it is ConnectException }) {
            return "сервер не запущен или недоступен. Запустите OpenAI-совместимый " +
                "llama-server/Ollama на этом телефоне и проверьте адрес и порт 11434."
        }
        if (causes.any { it is SocketTimeoutException }) {
            return if (local) {
                "локальный сервер не ответил вовремя. Проверьте загрузку модели и ресурсы телефона."
            } else {
                "облачный сервер не ответил вовремя."
            }
        }
        return error.message ?: "ошибка запроса"
    }

    private fun request(
        base: String,
        model: String,
        apiKey: String,
        messages: JSONArray,
        local: Boolean
    ): String {
        val normalized = base.trim().trimEnd('/')
        val parsed = runCatching { java.net.URI(normalized) }.getOrElse {
            throw IllegalArgumentException("Некорректный URL backend.")
        }
        require(parsed.userInfo == null && parsed.fragment == null && !parsed.host.isNullOrBlank()) {
            "URL backend содержит недопустимые компоненты."
        }
        val isLoopback = parsed.scheme.equals("http", ignoreCase = true) &&
            (parsed.host.equals("127.0.0.1", ignoreCase = true) ||
                parsed.host.equals("localhost", ignoreCase = true))
        val isSecureCloud = parsed.scheme.equals("https", ignoreCase = true)
        require(if (local) isLoopback else isSecureCloud) {
            if (local) "Локальный адрес должен использовать HTTP и точный loopback host (127.0.0.1/localhost)."
            else "Облачный адрес должен использовать HTTPS."
        }
        val endpoint = if (normalized.endsWith("/chat/completions")) normalized
            else "$normalized/chat/completions"
        val connection = (URL(endpoint).openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = 8_000
            readTimeout = 45_000
            doOutput = true
            setRequestProperty("Content-Type", "application/json")
            setRequestProperty("Accept", "application/json")
            if (apiKey.isNotBlank()) setRequestProperty("Authorization", "Bearer $apiKey")
        }
        try {
            val body = JSONObject()
                .put("model", model)
                .put("messages", messages)
                .put("temperature", 0.7)
                .put("max_tokens", 1024)
                .toString()
            connection.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            val status = connection.responseCode
            val stream = if (status in 200..299) connection.inputStream else connection.errorStream
            val response = stream?.use { input ->
                val output = java.io.ByteArrayOutputStream()
                val buffer = ByteArray(8192)
                var total = 0
                while (true) {
                    val count = input.read(buffer)
                    if (count < 0) break
                    total += count
                    require(total <= 4 * 1024 * 1024) { "Ответ превышает лимит 4 МиБ." }
                    output.write(buffer, 0, count)
                }
                output.toString("UTF-8")
            }.orEmpty()
            if (status !in 200..299) {
                val detail = runCatching {
                    JSONObject(response).optJSONObject("error")?.optString("message")
                }.getOrNull().orEmpty()
                throw IllegalStateException("HTTP $status ${detail.ifBlank { "ошибка сервера" }}")
            }
            val content = JSONObject(response)
                .optJSONArray("choices")
                ?.optJSONObject(0)
                ?.optJSONObject("message")
                ?.optString("content")
                .orEmpty()
            require(content.isNotBlank()) { "Сервер вернул пустой или неподдерживаемый ответ." }
            return content
        } finally {
            connection.disconnect()
        }
    }
}
