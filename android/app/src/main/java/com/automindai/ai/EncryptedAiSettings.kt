package com.automindai.ai

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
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
            preferences.edit().remove(KEY_CIPHERTEXT).remove(KEY_IV).apply()
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey())
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit()
            .putString(KEY_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            .putString(KEY_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
            .apply()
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
            preferences.edit().remove(AVATAR_TOKEN_CIPHERTEXT).remove(AVATAR_TOKEN_IV).apply()
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey())
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit()
            .putString(AVATAR_TOKEN_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            .putString(AVATAR_TOKEN_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
            .apply()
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
            preferences.edit().remove(GATEWAY_TOKEN_CIPHERTEXT).remove(GATEWAY_TOKEN_IV).apply()
            return
        }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKey(GATEWAY_ALIAS))
        val encrypted = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        preferences.edit()
            .putString(GATEWAY_TOKEN_IV, Base64.encodeToString(cipher.iv, Base64.NO_WRAP))
            .putString(GATEWAY_TOKEN_CIPHERTEXT, Base64.encodeToString(encrypted, Base64.NO_WRAP))
            .apply()
    }

    fun readDeviceGatewayToken(): String {
        val ivValue = preferences.getString(GATEWAY_TOKEN_IV, null) ?: return ""
        val encryptedValue = preferences.getString(GATEWAY_TOKEN_CIPHERTEXT, null) ?: return ""
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, getOrCreateKey(GATEWAY_ALIAS),
            GCMParameterSpec(128, Base64.decode(ivValue, Base64.NO_WRAP)))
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
        const val AVATAR_TOKEN_IV = "avatar_relay_token_iv"
        const val AVATAR_TOKEN_CIPHERTEXT = "avatar_relay_token_ciphertext"
        const val GATEWAY_TOKEN_IV = "device_gateway_token_iv"
        const val GATEWAY_TOKEN_CIPHERTEXT = "device_gateway_token_ciphertext"
        val LOCK = Any()
    }
}
