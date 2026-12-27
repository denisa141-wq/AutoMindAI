package com.automindai

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AvatarRelayClientTest {
    @Test
    fun acceptsOnlyBoundedBearerTokens() {
        assertTrue(AvatarRelayClient.isValidBearerToken("a".repeat(32)))
        assertFalse(AvatarRelayClient.isValidBearerToken("short"))
        assertFalse(AvatarRelayClient.isValidBearerToken("x".repeat(8193)))
        assertFalse(AvatarRelayClient.isValidBearerToken("token\r\nInjected: yes"))
    }

    @Test
    fun validatesServerIssuedSessionIds() {
        assertTrue(AvatarRelayClient.isValidSessionId("session-1.mobile"))
        assertFalse(AvatarRelayClient.isValidSessionId(""))
        assertFalse(AvatarRelayClient.isValidSessionId("bad/session"))
        assertFalse(AvatarRelayClient.isValidSessionId("s".repeat(129)))
    }

    @Test
    fun requiresSecureWebSocketEndpoint() {
        assertTrue(validateWebSocketEndpoint("wss://avatar.example/mobile/avatar/ws") == null)
        assertTrue(validateWebSocketEndpoint("ws://avatar.example/mobile/avatar/ws") != null)
        assertTrue(validateWebSocketEndpoint("https://avatar.example/mobile/avatar/ws") != null)
    }
}
