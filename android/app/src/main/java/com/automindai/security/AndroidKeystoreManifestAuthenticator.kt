package com.automindai.security

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.security.KeyStore
import javax.crypto.KeyGenerator
import javax.crypto.Mac
import javax.crypto.SecretKey
import java.security.MessageDigest

/** HMAC-SHA256 manifest authentication backed by the Android Keystore. */
internal class AndroidKeystoreManifestAuthenticator : ManifestAuthenticator {
    override fun sign(data: ByteArray): ByteArray = mac().doFinal(data)

    override fun verify(data: ByteArray, signature: ByteArray): Boolean {
        val expected = mac().doFinal(data)
        return MessageDigest.isEqual(expected, signature)
    }

    private fun mac(): Mac {
        val key = getOrCreateKey()
        return Mac.getInstance(TRANSFORMATION).apply { init(key) }
    }

    @Synchronized
    private fun getOrCreateKey(): SecretKey {
        val keyStore = KeyStore.getInstance(ANDROID_KEY_STORE).apply { load(null) }
        val existing = keyStore.getKey(KEY_ALIAS, null) as? SecretKey
        if (existing != null) return existing

        val generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_HMAC_SHA256, ANDROID_KEY_STORE)
        generator.init(
            KeyGenParameterSpec.Builder(
                KEY_ALIAS,
                KeyProperties.PURPOSE_SIGN or KeyProperties.PURPOSE_VERIFY
            ).setDigests(KeyProperties.DIGEST_SHA256).build()
        )
        return generator.generateKey()
    }

    private companion object {
        const val ANDROID_KEY_STORE = "AndroidKeyStore"
        const val KEY_ALIAS = "com.automindai.backup.manifest.hmac.v2"
        const val TRANSFORMATION = "HmacSHA256"
    }
}
