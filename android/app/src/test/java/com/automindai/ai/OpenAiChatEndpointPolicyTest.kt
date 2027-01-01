package com.automindai.ai

import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class OpenAiChatEndpointPolicyTest {
    @Test
    fun localBackendRequiresExactLoopbackHttp() {
        assertNull(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://127.0.0.1:11434/v1"))
        assertNull(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://localhost:11434/v1"))
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://192.168.1.5:11434/v1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("https://127.0.0.1:11434/v1") != null)
    }

    @Test
    fun chatGatewayRequiresHttpsExceptForExactLoopback() {
        assertNull(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/v1"))
        assertNull(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("http://127.0.0.1:8767/v1"))
        assertNull(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("http://localhost:8767/v1"))
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("http://192.168.1.5:8767/v1") != null)
    }

    @Test
    fun chatGatewayRequiresVersionedApiPath() {
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/api") != null)
        assertNull(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/api/v1"))
        assertNull(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/v1/chat/completions"))
    }

    @Test
    fun chatGatewayRejectsUserInfoQueryAndFragment() {
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://user:pass@chat.example/v1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/v1?x=1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateGatewayBaseUrl("https://chat.example/v1#fragment") != null)
    }

    @Test
    fun rejectsMissingHostsWithoutThrowing() {
        assertTrue(OpenAiChatEndpointPolicy.validateCloudBaseUrl("https:///v1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http:///v1") != null)
    }

    @Test
    fun rejectsUrlsWithUserInfoQueryOrFragment() {
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://user:pass@127.0.0.1/v1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://127.0.0.1/v1?x=1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateLocalBaseUrl("http://127.0.0.1/v1#fragment") != null)
    }
}
