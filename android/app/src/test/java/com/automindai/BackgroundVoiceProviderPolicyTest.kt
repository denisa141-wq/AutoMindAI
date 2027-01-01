package com.automindai

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class BackgroundVoiceProviderPolicyTest {
    @Test
    fun acceptsSavedHttpsCloudProviderWithModelAndKey() {
        assertTrue(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "https://api.example.com/v1",
                cloudModel = "chat-model",
                cloudApiKey = "test-key",
                localUrl = "",
                localModel = ""
            )
        )
    }

    @Test
    fun rejectsCloudProviderWithoutCredentialOrSecureEndpoint() {
        assertFalse(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "https://api.example.com/v1",
                cloudModel = "chat-model",
                cloudApiKey = "",
                localUrl = "",
                localModel = ""
            )
        )
        assertFalse(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "http://api.example.com/v1",
                cloudModel = "chat-model",
                cloudApiKey = "test-key",
                localUrl = "",
                localModel = ""
            )
        )
    }

    @Test
    fun acceptsOnlyLoopbackOpenAiCompatibleLocalProvider() {
        assertTrue(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "",
                cloudModel = "",
                cloudApiKey = "",
                localUrl = "http://127.0.0.1:11434/v1",
                localModel = "qwen-local"
            )
        )
        assertFalse(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "",
                cloudModel = "",
                cloudApiKey = "",
                localUrl = "http://192.168.1.20:11434/v1",
                localModel = "qwen-local"
            )
        )
    }

    @Test
    fun rejectsConfigurationsWithoutAnyUsableProvider() {
        assertFalse(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "",
                cloudModel = "model",
                cloudApiKey = "key",
                localUrl = "",
                localModel = ""
            )
        )
    }
}
