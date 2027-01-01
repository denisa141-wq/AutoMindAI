package com.automindai

import android.content.Context
import android.os.Build
import android.speech.SpeechRecognizer

/** Strict on-device speech recognition. Never silently substitutes a network recognizer. */
internal object LocalSpeechRecognition {
    fun isAvailable(context: Context): Boolean =
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
            runCatching { SpeechRecognizer.isOnDeviceRecognitionAvailable(context) }.getOrDefault(false)

    fun create(context: Context): SpeechRecognizer? {
        if (!isAvailable(context)) return null
        return runCatching { SpeechRecognizer.createOnDeviceSpeechRecognizer(context.applicationContext) }
            .getOrNull()
    }
}
