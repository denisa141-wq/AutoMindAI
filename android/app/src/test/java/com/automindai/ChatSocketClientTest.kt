package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertFalse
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

    @Test
    fun bearerTokenValidationRejectsMissingShortAndUnsafeValues() {
        assertFalse(ChatSocketClient.isValidBearerToken(""))
        assertFalse(ChatSocketClient.isValidBearerToken("too-short"))
        assertFalse(ChatSocketClient.isValidBearerToken("token with space 123456"))
        assertFalse(ChatSocketClient.isValidBearerToken("token:with:colon:123456"))
        assertTrue(ChatSocketClient.isValidBearerToken("a".repeat(32)))
        assertTrue(ChatSocketClient.isValidBearerToken("a".repeat(8192)))
        assertFalse(ChatSocketClient.isValidBearerToken("a".repeat(8193)))
    }

    @Test
    fun reconnectPolicyUsesBoundedExponentialBackoff() {
        assertEquals(1_000L, ChatSocketReconnectPolicy.delayMs(1))
        assertEquals(2_000L, ChatSocketReconnectPolicy.delayMs(2))
        assertEquals(4_000L, ChatSocketReconnectPolicy.delayMs(3))
        assertEquals(8_000L, ChatSocketReconnectPolicy.delayMs(4))
        assertEquals(16_000L, ChatSocketReconnectPolicy.delayMs(5))
        assertNull(ChatSocketReconnectPolicy.delayMs(0))
        assertNull(ChatSocketReconnectPolicy.delayMs(6))
    }

    @Test
    fun authenticationFailuresAreNotRetried() {
        assertTrue(ChatSocketReconnectPolicy.isAuthenticationFailure(401))
        assertTrue(ChatSocketReconnectPolicy.isAuthenticationFailure(403))
        assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(408))
        assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(500))
        assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(null))
    }

    @Test
    fun onlyNormalClosureSuppressesReconnect() {
        assertFalse(ChatSocketReconnectPolicy.shouldReconnectAfterClose(1000))
        assertTrue(ChatSocketReconnectPolicy.shouldReconnectAfterClose(1001))
        assertTrue(ChatSocketReconnectPolicy.shouldReconnectAfterClose(1012))
        assertTrue(ChatSocketReconnectPolicy.shouldReconnectAfterClose(1006))
    }
}
