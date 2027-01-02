package com.automindai.ai

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import androidx.core.content.edit
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/** Stores the cloud API key encrypted with a non-exportable Android Keystore AES key. */
class EncryptedAiSettings(context: Context) {
    private val preferences = context.getSharedPreferences("ai_connection_settings", Context.MODE_PRIVATE)

    fun saveApiKey(value: String) {
        if (value.isBlank()) {
            preferences.edit {
                remove(KEY_CIPHERTEXT)
                remove(KEY_IV)
            }
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey())
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit {
            putString(KEY_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            putString(KEY_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
        }
    }

    fun saveChatBaseUrl(value: String) =
        preferences.edit { putString(CHAT_BASE_URL, value.trim().trimEnd('/')) }

    fun readChatBaseUrl(): String {
        preferences.getString(CHAT_BASE_URL, null)?.let { return it }
        // Preserve the legacy cloud endpoint for existing installs with a key.
        // New installs remain local/offline until a Workspace ID is configured.
        return if (preferences.contains(KEY_CIPHERTEXT)) LEGACY_CLOUD_BASE_URL else ""
    }

    fun saveChatModel(value: String) =
        preferences.edit { putString(CHAT_MODEL, value.trim()) }

    fun readChatModel(): String {
        preferences.getString(CHAT_MODEL, null)?.let { return it }
        return if (preferences.contains(KEY_CIPHERTEXT)) LEGACY_CLOUD_MODEL
            else Qwen4ProviderProfile.MODEL_ID
    }

    fun saveLocalChatBaseUrl(value: String) =
        preferences.edit { putString(LOCAL_CHAT_BASE_URL, value.trim().trimEnd('/')) }

    fun readLocalChatBaseUrl(): String =
        LocalChatEndpointMigration.normalize(preferences.getString(LOCAL_CHAT_BASE_URL, ""))

    fun saveLocalChatModel(value: String) =
        preferences.edit { putString(LOCAL_CHAT_MODEL, value.trim()) }

    fun readLocalChatModel(): String =
        preferences.getString(LOCAL_CHAT_MODEL, "qwen3:0.6b") ?: "qwen3:0.6b"

    fun saveQwenWorkspaceId(value: String) =
        preferences.edit { putString(QWEN_WORKSPACE_ID, value.trim()) }

    fun readQwenWorkspaceId(): String = preferences.getString(QWEN_WORKSPACE_ID, "") ?: ""

    /** Persist only the bounded recent chat context under its own Android Keystore alias. */
    fun saveConversationHistory(turns: List<ConversationTurn>) {
        val serialized = ConversationHistoryCodec.encode(turns)
        if (serialized == "[]") {
            clearConversationHistory()
            return
        }
        saveEncryptedSecret(
            CHAT_HISTORY_CIPHERTEXT,
            CHAT_HISTORY_IV,
            CHAT_HISTORY_ALIAS,
            serialized
        )
    }

    /** Corrupt or unavailable Keystore data is treated as an empty context, never as a crash. */
    fun readConversationHistory(): List<ConversationTurn> {
        val serialized = runCatching {
            readEncryptedSecret(CHAT_HISTORY_CIPHERTEXT, CHAT_HISTORY_IV, CHAT_HISTORY_ALIAS)
        }.getOrDefault("")
        return ConversationHistoryCodec.decode(serialized)
    }

    fun clearConversationHistory() {
        preferences.edit {
            remove(CHAT_HISTORY_CIPHERTEXT)
            remove(CHAT_HISTORY_IV)
        }
    }

    fun readApiKey(): String {
        val ivValue = preferences.getString(KEY_IV, null) ?: return ""
        val encryptedValue = preferences.getString(KEY_CIPHERTEXT, null) ?: return ""
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(
            Cipher.DECRYPT_MODE,
            getOrCreateKey(),
            GCMParameterSpec(128, Base64.decode(ivValue, Base64.NO_WRAP))
        )
        return String(cipher.doFinal(Base64.decode(encryptedValue, Base64.NO_WRAP)), Charsets.UTF_8)
    }

    /** Store the mobile avatar relay bearer token separately from the model API key. */
    fun saveAvatarRelayToken(value: String) {
        if (value.isBlank()) {
            preferences.edit {
                remove(AVATAR_TOKEN_CIPHERTEXT)
                remove(AVATAR_TOKEN_IV)
            }
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey())
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit {
            putString(AVATAR_TOKEN_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            putString(AVATAR_TOKEN_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
        }
    }

    fun readAvatarRelayToken(): String {
        val ivValue = preferences.getString(AVATAR_TOKEN_IV, null) ?: return ""
        val encryptedValue = preferences.getString(AVATAR_TOKEN_CIPHERTEXT, null) ?: return ""
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(
            Cipher.DECRYPT_MODE,
            getOrCreateKey(),
            GCMParameterSpec(128, Base64.decode(ivValue, Base64.NO_WRAP))
        )
        return String(cipher.doFinal(Base64.decode(encryptedValue, Base64.NO_WRAP)), Charsets.UTF_8)
    }

    /** Store the federated-device pairing token separately from AI and avatar credentials. */
    fun saveDeviceGatewayToken(value: String) {
        if (value.isBlank()) {
            preferences.edit {
                remove(GATEWAY_TOKEN_CIPHERTEXT)
                remove(GATEWAY_TOKEN_IV)
            }
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey(GATEWAY_ALIAS))
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit {
            putString(GATEWAY_TOKEN_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            putString(GATEWAY_TOKEN_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
        }
    }

    fun readDeviceGatewayToken(): String {
        val ivValue = preferences.getString(GATEWAY_TOKEN_IV, null) ?: return ""
        val encryptedValue = preferences.getString(GATEWAY_TOKEN_CIPHERTEXT, null) ?: return ""
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, getOrCreateKey(GATEWAY_ALIAS),
            GCMParameterSpec(128, Base64.decode(ivValue, Base64.NO_WRAP)))
        return String(cipher.doFinal(Base64.decode(encryptedValue, Base64.NO_WRAP)), Charsets.UTF_8)
    }

    fun saveChatGatewayUrl(value: String) =
        preferences.edit { putString(CHAT_GATEWAY_URL, value.trim().trimEnd('/')) }

    fun readChatGatewayUrl(): String = preferences.getString(CHAT_GATEWAY_URL, "") ?: ""

    /** The Chat Gateway token is independent of provider API keys and stored under its own Keystore alias. */
    fun saveChatGatewayToken(value: String) =
        saveEncryptedSecret(CHAT_GATEWAY_TOKEN_CIPHERTEXT, CHAT_GATEWAY_TOKEN_IV, CHAT_GATEWAY_ALIAS, value)

    fun readChatGatewayToken(): String =
        readEncryptedSecret(CHAT_GATEWAY_TOKEN_CIPHERTEXT, CHAT_GATEWAY_TOKEN_IV, CHAT_GATEWAY_ALIAS)

    /** Store the standalone WebSocket bearer token under its own Android Keystore alias. */
    fun saveChatWebSocketToken(value: String) =
        saveEncryptedSecret(CHAT_WS_TOKEN_CIPHERTEXT, CHAT_WS_TOKEN_IV, CHAT_WS_ALIAS, value)

    fun readChatWebSocketToken(): String =
        readEncryptedSecret(CHAT_WS_TOKEN_CIPHERTEXT, CHAT_WS_TOKEN_IV, CHAT_WS_ALIAS)

    fun saveSpeechGatewayUrl(value: String) = preferences.edit { putString(SPEECH_GATEWAY_URL, value.trim()) }

    fun readSpeechGatewayUrl(): String = preferences.getString(SPEECH_GATEWAY_URL, "") ?: ""

    /** Store the speech gateway bearer token under its own Keystore key alias. */
    fun saveSpeechGatewayToken(value: String) =
        saveEncryptedSecret(SPEECH_TOKEN_CIPHERTEXT, SPEECH_TOKEN_IV, SPEECH_ALIAS, value)

    fun readSpeechGatewayToken(): String =
        readEncryptedSecret(SPEECH_TOKEN_CIPHERTEXT, SPEECH_TOKEN_IV, SPEECH_ALIAS)

    /** Store the semantic-memory gateway bearer token separately from speech and model keys. */
    fun saveMemoryGatewayToken(value: String) =
        saveEncryptedSecret(MEMORY_TOKEN_CIPHERTEXT, MEMORY_TOKEN_IV, MEMORY_ALIAS, value)

    fun readMemoryGatewayToken(): String =
        readEncryptedSecret(MEMORY_TOKEN_CIPHERTEXT, MEMORY_TOKEN_IV, MEMORY_ALIAS)

    fun saveMemoryGatewayUrl(value: String) =
        preferences.edit { putString(MEMORY_GATEWAY_URL, value.trim().trimEnd('/')) }

    fun readMemoryGatewayUrl(): String = preferences.getString(MEMORY_GATEWAY_URL, "") ?: ""

    /** Training gateway credentials are isolated from chat, speech and memory keys. */
    fun saveTrainingGatewayUrl(value: String) =
        preferences.edit { putString(TRAINING_GATEWAY_URL, value.trim().trimEnd('/')) }

    fun readTrainingGatewayUrl(): String =
        preferences.getString(TRAINING_GATEWAY_URL, "") ?: ""

    fun saveTrainingGatewayToken(value: String) =
        saveEncryptedSecret(TRAINING_TOKEN_CIPHERTEXT, TRAINING_TOKEN_IV, TRAINING_ALIAS, value)

    fun readTrainingGatewayToken(): String =
        readEncryptedSecret(TRAINING_TOKEN_CIPHERTEXT, TRAINING_TOKEN_IV, TRAINING_ALIAS)

    fun clearTrainingGatewayToken() = saveTrainingGatewayToken("")

    private fun saveEncryptedSecret(ciphertextKey: String, ivKey: String, alias: String, value: String) {
        if (value.isBlank()) {
            preferences.edit {
                remove(ciphertextKey)
                remove(ivKey)
            }
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey(alias))
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit {
            putString(ivKey, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            putString(ciphertextKey, Base64.encodeToString(encrypted, Base64.NO_WRAP))
        }
    }

    private fun readEncryptedSecret(ciphertextKey: String, ivKey: String, alias: String): String {
        val ivValue = preferences.getString(ivKey, null) ?: return ""
        val encryptedValue = preferences.getString(ciphertextKey, null) ?: return ""
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(
            Cipher.DECRYPT_MODE,
            getOrCreateKey(alias),
            GCMParameterSpec(128, Base64.decode(ivValue, Base64.NO_WRAP))
        )
        return String(cipher.doFinal(Base64.decode(encryptedValue, Base64.NO_WRAP)), Charsets.UTF_8)
    }

    private fun getOrCreateKey(keyAlias: String = ALIAS): SecretKey = synchronized(LOCK) {
        val store = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (store.getKey(keyAlias, null) as? SecretKey) ?: run {
            val generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
            generator.init(
                KeyGenParameterSpec.Builder(
                    keyAlias,
                    KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT
                ).setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                    .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                    .setRandomizedEncryptionRequired(true)
                    .build()
            )
            generator.generateKey()
        }
    }

    private companion object {
        const val ALIAS = "com.automindai.ai.settings.aes.v1"
        const val GATEWAY_ALIAS = "com.automindai.device.gateway.aes.v1"
        const val TRANSFORMATION = "AES/GCM/NoPadding"
        const val KEY_IV = "api_key_iv"
        const val KEY_CIPHERTEXT = "api_key_ciphertext"
        const val LEGACY_CLOUD_BASE_URL = "https://api.openai.com/v1"
        const val LEGACY_CLOUD_MODEL = "gpt-4o-mini"
        const val CHAT_BASE_URL = "chat_base_url"
        const val CHAT_MODEL = "chat_model"
        const val LOCAL_CHAT_BASE_URL = "local_chat_base_url"
        const val LOCAL_CHAT_MODEL = "local_chat_model"
        const val QWEN_WORKSPACE_ID = "qwen_workspace_id"
        const val AVATAR_TOKEN_IV = "avatar_relay_token_iv"
        const val AVATAR_TOKEN_CIPHERTEXT = "avatar_relay_token_ciphertext"
        const val GATEWAY_TOKEN_IV = "device_gateway_token_iv"
        const val GATEWAY_TOKEN_CIPHERTEXT = "device_gateway_token_ciphertext"
        const val CHAT_GATEWAY_ALIAS = "com.automindai.chat.gateway.aes.v1"
        const val CHAT_GATEWAY_URL = "chat_gateway_url"
        const val CHAT_GATEWAY_TOKEN_IV = "chat_gateway_token_iv"
        const val CHAT_GATEWAY_TOKEN_CIPHERTEXT = "chat_gateway_token_ciphertext"
        const val CHAT_WS_ALIAS = "com.automindai.chat.websocket.aes.v1"
        const val CHAT_WS_TOKEN_IV = "chat_websocket_token_iv"
        const val CHAT_WS_TOKEN_CIPHERTEXT = "chat_websocket_token_ciphertext"
        const val SPEECH_ALIAS = "com.automindai.speech.gateway.aes.v1"
        const val SPEECH_GATEWAY_URL = "speech_gateway_url"
        const val SPEECH_TOKEN_IV = "speech_gateway_token_iv"
        const val SPEECH_TOKEN_CIPHERTEXT = "speech_gateway_token_ciphertext"
        const val MEMORY_ALIAS = "com.automindai.memory.gateway.aes.v1"
        const val MEMORY_GATEWAY_URL = "memory_gateway_url"
        const val MEMORY_TOKEN_IV = "memory_gateway_token_iv"
        const val MEMORY_TOKEN_CIPHERTEXT = "memory_gateway_token_ciphertext"
        const val TRAINING_ALIAS = "com.automindai.training.gateway.aes.v1"
        const val TRAINING_GATEWAY_URL = "training_gateway_url"
        const val TRAINING_TOKEN_IV = "training_gateway_token_iv"
        const val TRAINING_TOKEN_CIPHERTEXT = "training_gateway_token_ciphertext"
        const val CHAT_HISTORY_ALIAS = "com.automindai.chat.history.aes.v1"
        const val CHAT_HISTORY_IV = "chat_history_iv"
        const val CHAT_HISTORY_CIPHERTEXT = "chat_history_ciphertext"
        val LOCK = Any()
    }
}

/** Removes the old placeholder HTTP endpoint; embedded llama.cpp does not need it. */
internal object LocalChatEndpointMigration {
    const val LEGACY_DEFAULT_LOCAL_CHAT_BASE_URL = "http://127.0.0.1:11434/v1"

    fun normalize(savedEndpoint: String?): String {
        val value = savedEndpoint.orEmpty().trim().trimEnd('/')
        return if (value == LEGACY_DEFAULT_LOCAL_CHAT_BASE_URL) "" else value
    }
}

