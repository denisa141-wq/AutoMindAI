package com.automindai

import com.google.androidgamesdk.GameActivity

/**
 * Experimental Bevy MHR preview screen.
 *
 * Kept separate from MainActivity so the current Kotlin/Filament avatar and
 * the AI/chat/voice interface remain available as a stable fallback.
 */
class BevyAvatarActivity : GameActivity() {
    companion object {
        init {
            System.loadLibrary("automindai_bevy_mhr_preview")
        }
    }
}
