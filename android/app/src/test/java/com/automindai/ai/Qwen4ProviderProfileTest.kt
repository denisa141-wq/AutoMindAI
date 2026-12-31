package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class Qwen4ProviderProfileTest {
    @Test
    fun selectsQwen4MaxByDefaultAndRetainsOpenWeightAlternative() {
        assertEquals("qwen4-max", Qwen4ProviderProfile.MODEL_ID)
        assertEquals("qwen4-35b-a3b", Qwen4ProviderProfile.OPEN_MODEL_ID)
    }

    @Test
    fun buildsSingaporeWorkspaceSpecificEndpoint() {
        assertEquals(
            "https://ws-auto-123.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1",
            Qwen4ProviderProfile.singaporeBaseUrl("ws-auto-123")
        )
    }

    @Test
    fun rejectsInvalidWorkspaceIds() {
        assertEquals(null, Qwen4ProviderProfile.singaporeBaseUrl(""))
        assertEquals(null, Qwen4ProviderProfile.singaporeBaseUrl("bad_workspace"))
        assertEquals(null, Qwen4ProviderProfile.singaporeBaseUrl("https://example.com"))
        assertEquals(null, Qwen4ProviderProfile.singaporeBaseUrl("workspace-12345678"))
        assertEquals(
            "https://llm-abcdefghijklmnop.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1",
            Qwen4ProviderProfile.singaporeBaseUrl("llm-abcdefghijklmnop")
        )
    }

    @Test
    fun placeholderExplainsTheMissingWorkspaceId() {
        val error = OpenAiChatEndpointPolicy.validateCloudBaseUrl(Qwen4ProviderProfile.DEFAULT_BASE_URL)
        assertTrue(error.orEmpty().contains("Workspace ID"))
    }

    @Test
    fun acceptsSecureQwenAndGenericOpenAiCompatibleEndpoints() {
        assertNull(OpenAiChatEndpointPolicy.validateCloudBaseUrl(
            "https://ws-auto-123.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1"
        ))
        assertNull(OpenAiChatEndpointPolicy.validateCloudBaseUrl("https://llm.example.net/v1"))
    }

    @Test
    fun rejectsCleartextAndCredentialBearingCloudUrls() {
        assertTrue(OpenAiChatEndpointPolicy.validateCloudBaseUrl("http://llm.example.net/v1") != null)
        assertTrue(OpenAiChatEndpointPolicy.validateCloudBaseUrl("https://user:pass@llm.example.net/v1") != null)
    }
}
