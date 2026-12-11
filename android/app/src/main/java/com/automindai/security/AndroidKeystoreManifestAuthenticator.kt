package com.automindai.security

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.security.KeyStore
import java.security.KeyStoreException
import java.security.MessageDigest
import javax.crypto.KeyGenerator
import javax.crypto.Mac
import javax.crypto.SecretKey

/** HMAC-SHA256 manifest authentication backed by the Android Keystore. */
class AndroidKeystoreManifestAuthenticator : ManifestAuthenticator {
    override fun sign(data: ByteArray): ByteArray =
        Mac.getInstance(TRANSFORMATION).run {
            init(getOrCreateKey())
            doFinal(data)
        }

    override fun verify(data: ByteArray, signature: ByteArray): Boolean =
        Mac.getInstance(TRANSFORMATION).run {
            init(getExistingKey())
            MessageDigest.isEqual(doFinal(data), signature)
        }

    private fun getExistingKey(): SecretKey {
        val keyStore = KeyStore.getInstance(ANDROID_KEY_STORE).apply { load(null) }
        return keyStore.getKey(KEY_ALIAS, null) as? SecretKey
            ?: throw KeyStoreException("Android backup authentication key is missing; refusing verification")
    }

    private fun getOrCreateKey(): SecretKey = synchronized(KEY_LOCK) {
        val keyStore = KeyStore.getInstance(ANDROID_KEY_STORE).apply { load(null) }
        val existing = keyStore.getKey(KEY_ALIAS, null) as? SecretKey
        if (existing != null) return@synchronized existing

        val generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_HMAC_SHA256, ANDROID_KEY_STORE)
        generator.init(
            KeyGenParameterSpec.Builder(
                KEY_ALIAS,
                KeyProperties.PURPOSE_SIGN or KeyProperties.PURPOSE_VERIFY
            ).setDigests(KeyProperties.DIGEST_SHA256).build()
        )
        generator.generateKey()
    }

    private companion object {
        const val ANDROID_KEY_STORE = "AndroidKeyStore"
        const val KEY_ALIAS = "com.automindai.backup.manifest.hmac.v2"
        const val TRANSFORMATION = "HmacSHA256"
        val KEY_LOCK = Any()
    }
}
