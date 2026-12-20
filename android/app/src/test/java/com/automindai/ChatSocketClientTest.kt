package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import okhttp3.Request
import org.junit.Test

class ChatSocketClientTest {
    @Test
    fun acceptsValidSecureWebSocketEndpoint() {
        assertNull(validateWebSocketEndpoint("wss://chat.example.com/ws"))
        assertNull(validateWebSocketEndpoint("WSS://chat.example.com:8443/automindai?client=android"))
    }

    @Test
    fun okhttpNormalizesWssToHttpsInternally() {
        val request = Request.Builder().url("wss://chat.example.com/ws").build()
        assertEquals("https", request.url.scheme)
        assertTrue(request.url.isHttps)
    }

    @Test
    fun rejectsNonTlsEndpointAtTransportBoundary() {
        assertEquals(
            "Разрешены только защищённые WebSocket-адреса wss://.",
            validateWebSocketEndpoint("http://example.invalid/ws")
        )
        assertEquals(
            "Разрешены только защищённые WebSocket-адреса wss://.",
            validateWebSocketEndpoint("ws://example.invalid/ws")
        )
    }

    @Test
    fun rejectsOversizedEndpointBeforeUriParsing() {
        assertEquals(
            "Некорректный WebSocket-адрес. Проверьте адрес сервера.",
            validateWebSocketEndpoint("wss://" + "a".repeat(2048))
        )
    }

    @Test
    fun rejectsMalformedSecureEndpoint() {
        assertEquals(
            "Некорректный WebSocket-адрес. Проверьте адрес сервера.",
            validateWebSocketEndpoint("wss://")
        )
        assertEquals(
            "Некорректный WebSocket-адрес. Проверьте адрес сервера.",
            validateWebSocketEndpoint("wss://user:password@example.com/ws")
        )
        assertEquals(
            "Некорректный WebSocket-адрес. Проверьте адрес сервера.",
            validateWebSocketEndpoint("wss://example.com/ws#fragment")
        )
    }
}
