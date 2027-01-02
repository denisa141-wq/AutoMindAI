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


class ChatSocketSecurityPolicyTest {
    @Test
    fun bearerTokenValidationRejectsMissingShortAndUnsafeValues() {
        org.junit.Assert.assertFalse(ChatSocketClient.isValidBearerToken(""))
        org.junit.Assert.assertFalse(ChatSocketClient.isValidBearerToken("too-short"))
        org.junit.Assert.assertFalse(ChatSocketClient.isValidBearerToken("token with space 123456"))
        org.junit.Assert.assertFalse(ChatSocketClient.isValidBearerToken("token:with:colon:123456"))
        org.junit.Assert.assertTrue(ChatSocketClient.isValidBearerToken("a".repeat(32)))
        org.junit.Assert.assertTrue(ChatSocketClient.isValidBearerToken("a".repeat(8192)))
        org.junit.Assert.assertFalse(ChatSocketClient.isValidBearerToken("a".repeat(8193)))
    }

    @Test
    fun reconnectPolicyUsesBoundedExponentialBackoff() {
        org.junit.Assert.assertEquals(1_000L, ChatSocketReconnectPolicy.delayMs(1))
        org.junit.Assert.assertEquals(2_000L, ChatSocketReconnectPolicy.delayMs(2))
        org.junit.Assert.assertEquals(4_000L, ChatSocketReconnectPolicy.delayMs(3))
        org.junit.Assert.assertEquals(8_000L, ChatSocketReconnectPolicy.delayMs(4))
        org.junit.Assert.assertEquals(16_000L, ChatSocketReconnectPolicy.delayMs(5))
        org.junit.Assert.assertNull(ChatSocketReconnectPolicy.delayMs(0))
        org.junit.Assert.assertNull(ChatSocketReconnectPolicy.delayMs(6))
    }

    @Test
    fun authenticationFailuresAreNotRetried() {
        org.junit.Assert.assertTrue(ChatSocketReconnectPolicy.isAuthenticationFailure(401))
        org.junit.Assert.assertTrue(ChatSocketReconnectPolicy.isAuthenticationFailure(403))
        org.junit.Assert.assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(408))
        org.junit.Assert.assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(500))
        org.junit.Assert.assertFalse(ChatSocketReconnectPolicy.isAuthenticationFailure(null))
    }

    @Test
    fun onlyNormalClosureSuppressesReconnect() {
        listOf(1000, 1002, 1003, 1007, 1008, 1009, 1010).forEach { code ->
            org.junit.Assert.assertFalse(
                "Close code $code must not trigger reconnect",
                ChatSocketReconnectPolicy.shouldReconnectAfterClose(code)
            )
        }
        listOf(1001, 1011, 1012, 1013, 1006).forEach { code ->
            org.junit.Assert.assertTrue(
                "Transient close code $code should allow bounded reconnect",
                ChatSocketReconnectPolicy.shouldReconnectAfterClose(code)
            )
        }
    }
}
