package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.net.InetAddress
import java.net.ServerSocket
import java.nio.charset.StandardCharsets

class FailoverChatClientTest {
    @Test
    fun cloudSystemPromptIsGeneralPurposeAndNotAutomotiveSpecialized() {
        val prompt = AutoMindAiSystemPrompt.GENERAL.lowercase()
        assertTrue(prompt.contains("универсальный"))
        assertFalse(prompt.contains("автомобиль"))
        assertFalse(prompt.contains("двигател"))
        assertFalse(prompt.contains("ecu"))
    }

    @Test
    fun prefersLoopbackServerBeforeCloudEndpoint() {
        val responseBody = """{"choices":[{"message":{"content":"локальный ответ"}}]}"""
        ServerSocket(0, 1, InetAddress.getByName("127.0.0.1")).use { server ->
            server.soTimeout = 5_000
            val serverThread = Thread {
                server.accept().use { socket ->
                    socket.soTimeout = 5_000
                    val reader = socket.getInputStream().bufferedReader(StandardCharsets.UTF_8)
                    var line = reader.readLine()
                    while (line != null && line.isNotEmpty()) {
                        line = reader.readLine()
                    }
                    val body = responseBody.toByteArray(StandardCharsets.UTF_8)
                    val headers = (
                        "HTTP/1.1 200 OK\r\n" +
                            "Content-Type: application/json; charset=utf-8\r\n" +
                            "Content-Length: ${body.size}\r\n" +
                            "Connection: close\r\n\r\n"
                        ).toByteArray(StandardCharsets.ISO_8859_1)
                    socket.getOutputStream().apply {
                        write(headers)
                        write(body)
                        flush()
                    }
                }
            }.apply {
                isDaemon = true
                start()
            }

            val result = FailoverChatClient(
                cloudBaseUrl = "http://cloud.invalid/v1",
                cloudModel = "cloud-model",
                cloudApiKey = "test-key",
                localBaseUrl = "http://127.0.0.1:${server.localPort}/v1",
                localModel = "qwen-local"
            ).reply("Проверь давление наддува")

            assertEquals("Локальный сервер", result.backend)
            assertEquals("локальный ответ", result.text)
            serverThread.join(5_000)
            assertFalse("Loopback test server did not finish", serverThread.isAlive)
        }
    }

    @Test
    fun reportsActionableMessageWhenLocalServerIsNotRunning() {
        val port = ServerSocket(0, 1, InetAddress.getByName("127.0.0.1")).use {
            it.localPort
        }
        val error = org.junit.Assert.assertThrows(IllegalStateException::class.java) {
            FailoverChatClient(
                cloudBaseUrl = "",
                cloudModel = "",
                cloudApiKey = "",
                localBaseUrl = "http://127.0.0.1:$port/v1",
                localModel = "qwen-local"
            ).reply("test")
        }
        assertTrue(error.message.orEmpty().contains("по указанному адресу"))
        assertTrue(error.message.orEmpty().contains("действительно запущен"))
    }

    @Test
    fun rejectsNonLoopbackCleartextLocalEndpoint() {
        val error = org.junit.Assert.assertThrows(IllegalStateException::class.java) {
            FailoverChatClient(
                cloudBaseUrl = "",
                cloudModel = "",
                cloudApiKey = "",
                localBaseUrl = "http://example.com/v1",
                localModel = "qwen-local"
            ).reply("test")
        }
        assertTrue(error.message.orEmpty().contains("точный loopback host"))
    }

    @Test
    fun extractsTextFromOpenAiCompatibleMultimodalContentParts() {
        val content = org.json.JSONArray()
            .put(org.json.JSONObject().put("type", "text").put("text", "Qwen4 ответ"))
            .put(org.json.JSONObject().put("type", "image_url").put("image_url", "ignored"))
            .put(org.json.JSONObject().put("type", "text").put("text", "вторая строка"))
        val client = FailoverChatClient("", "", "", "", "")

        assertEquals("Qwen4 ответ\nвторая строка", client.extractTextContent(content))
    }

    @Test
    fun doesNotExposeNonTextResponsePartsAsAssistantText() {
        val content = org.json.JSONArray()
            .put(org.json.JSONObject().put("type", "image_url").put("image_url", "ignored"))
        val client = FailoverChatClient("", "", "", "", "")

        assertEquals("", client.extractTextContent(content))
    }
}
