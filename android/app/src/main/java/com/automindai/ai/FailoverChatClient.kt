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
    private val localModel: String,
    private val chatGatewayBaseUrl: String = "",
    private val chatGatewayToken: String = ""
) {
    fun reply(userText: String): ChatReply {
        require(userText.isNotBlank()) { "Введите сообщение." }
        val messages = JSONArray()
            .put(JSONObject().put("role", "system").put(
                "content",
                "Ты — AutoMindAI, русскоязычный универсальный ИИ-помощник с углублённой специализацией " +
                    "по автомобильной диагностике, ремонту двигателей, автоэлектрике и ECU. " +
                    "Помогай и по другим темам. Для автомобильных задач отделяй подтверждённые измерения, " +
                    "коды и факты от гипотез; предлагай безопасные пошаговые проверки и не утверждай, " +
                    "что проверка выполнена без результатов. Не выдумывай факты."
            ))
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

        if (chatGatewayBaseUrl.isNotBlank() && chatGatewayToken.isNotBlank()) {
            try {
                return ChatReply(
                    request(
                        chatGatewayBaseUrl,
                        CHAT_GATEWAY_MODEL_ID,
                        chatGatewayToken,
                        messages,
                        local = false,
                        gateway = true
                    ),
                    "Chat Gateway"
                )
            } catch (error: Exception) {
                errors += "Chat Gateway: ${describeBackendError(error, local = false)}"
            }
        } else if (chatGatewayBaseUrl.isNotBlank() || chatGatewayToken.isNotBlank()) {
            errors += "Chat Gateway: не заданы URL или bearer token"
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
        throw IllegalStateException(errors.joinToString("\n"))
    }

    private companion object {
        const val CHAT_GATEWAY_MODEL_ID = "automindai-gateway"
    }

    private fun describeBackendError(error: Exception, local: Boolean): String {
        val causes = generateSequence(error as Throwable?) { it.cause }.toList()
        if (local && causes.any { it is ConnectException }) {
            return "сервер по указанному адресу не запущен или недоступен. " +
                "Проверьте адрес и убедитесь, что настроенный OpenAI-совместимый сервер действительно запущен."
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

    internal fun extractTextContent(content: Any?): String = when (content) {
        is String -> content.trim()
        is JSONArray -> buildString {
            for (index in 0 until content.length()) {
                val part = content.optJSONObject(index) ?: continue
                if (part.optString("type") == "text") {
                    val text = part.optString("text")
                    if (text.isNotBlank()) {
                        if (isNotEmpty()) append('\n')
                        append(text)
                    }
                }
            }
        }.trim()
        else -> ""
    }

    private fun request(
        base: String,
        model: String,
        apiKey: String,
        messages: JSONArray,
        local: Boolean,
        gateway: Boolean = false
    ): String {
        val normalized = base.trim().trimEnd('/')
        val endpointError = when {
            local -> OpenAiChatEndpointPolicy.validateLocalBaseUrl(normalized)
            gateway -> OpenAiChatEndpointPolicy.validateGatewayBaseUrl(normalized)
            else -> OpenAiChatEndpointPolicy.validateCloudBaseUrl(normalized)
        }
        require(endpointError == null) { endpointError ?: "Некорректный URL backend." }
        val endpoint = if (normalized.endsWith("/chat/completions")) normalized
            else "$normalized/chat/completions"
        val connection = (URL(endpoint).openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            instanceFollowRedirects = false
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
            val message = JSONObject(response)
                .optJSONArray("choices")
                ?.optJSONObject(0)
                ?.optJSONObject("message")
            val content = extractTextContent(message?.opt("content"))
            require(content.isNotBlank()) {
                if (message?.optJSONArray("tool_calls")?.length()?.let { it > 0 } == true) {
                    "Модель вернула вызов инструмента, но этот клиент пока поддерживает только текстовый Chat Completions."
                } else {
                    "Сервер вернул пустой или неподдерживаемый ответ."
                }
            }
            return content
        } finally {
            connection.disconnect()
        }
    }
}
