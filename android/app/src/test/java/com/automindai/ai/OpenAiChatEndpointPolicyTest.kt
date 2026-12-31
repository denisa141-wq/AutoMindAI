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
