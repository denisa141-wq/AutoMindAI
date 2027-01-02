package com.automindai

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class BackgroundVoiceProviderPolicyTest {
    @Test
    fun acceptsAndroidSpeechRecognizerWithoutGatewayConfiguration() {
        assertTrue(
            BackgroundVoiceProviderPolicy.hasSpeechInput(
                systemSpeechRecognizerAvailable = true,
                speechGatewayUrl = "",
                speechGatewayToken = ""
            )
        )
    }

    @Test
    fun acceptsHttpsFasterWhisperGatewayWhenAndroidRecognitionIsUnavailable() {
        assertTrue(
            BackgroundVoiceProviderPolicy.hasSpeechInput(
                systemSpeechRecognizerAvailable = false,
                speechGatewayUrl = "https://speech.example.com",
                speechGatewayToken = "test-token"
            )
        )
    }

    @Test
    fun rejectsMissingTokenAndInsecureGatewayWithoutAndroidRecognition() {
        assertFalse(
            BackgroundVoiceProviderPolicy.hasSpeechInput(
                systemSpeechRecognizerAvailable = false,
                speechGatewayUrl = "https://speech.example.com",
                speechGatewayToken = ""
            )
        )
        assertFalse(
            BackgroundVoiceProviderPolicy.hasSpeechInput(
                systemSpeechRecognizerAvailable = false,
                speechGatewayUrl = "http://speech.example.com",
                speechGatewayToken = "test-token"
            )
        )
    }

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
    fun acceptsEmbeddedLocalModelWithoutAnyRemoteProvider() {
        assertTrue(
            BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl = "",
                cloudModel = "",
                cloudApiKey = "",
                localUrl = "",
                localModel = "",
                embeddedLocalModelAvailable = true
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
