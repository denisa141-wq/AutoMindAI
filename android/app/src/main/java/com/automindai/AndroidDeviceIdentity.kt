package com.automindai

import android.annotation.SuppressLint
import android.content.Context
import java.util.UUID

/** Stable, non-secret installation identifier. Authentication keys remain in Android Keystore. */
internal class AndroidDeviceIdentity(context: Context) {
    private val preferences = context.getSharedPreferences("device_federation_identity", Context.MODE_PRIVATE)

    fun getOrCreate(): String = synchronized(LOCK) {
        preferences.getString(KEY_DEVICE_ID, null)?.takeIf(DeviceEnvelope::isDeviceId) ?: run {
            val generated = UUID.randomUUID().toString()
            // commit() result is checked; KTX edit() would discard it.
            @SuppressLint("UseKtx")
            check(preferences.edit().putString(KEY_DEVICE_ID, generated).commit()) {
                "Unable to persist AutoMindAI device identity"
            }
            generated
        }
    }

    private companion object {
        const val KEY_DEVICE_ID = "device_id_v1"
        val LOCK = Any()
    }
}
