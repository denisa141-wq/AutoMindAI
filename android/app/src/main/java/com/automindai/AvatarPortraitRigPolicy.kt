package com.automindai

import com.automindai.avatar.AvatarPresentationPolicy
import com.automindai.avatar.AvatarPresentationState
import kotlin.math.max

/** Pure, deterministic inputs for the optional Canvas-based expressive 2D face. */
object AvatarPortraitRigPolicy {
    @JvmStatic
    fun blinkWeight(state: AvatarPresentationState, elapsedMs: Long): Float {
        val safe = state.normalized()
        return max(safe.blink, AvatarPresentationPolicy.blinkAt(elapsedMs)).coerceIn(0f, 1f)
    }

    @JvmStatic
    fun eyeOffsetX(state: AvatarPresentationState): Float =
        state.normalized().gazeX * 3.2f

    @JvmStatic
    fun eyeOffsetY(state: AvatarPresentationState): Float =
        state.normalized().gazeY * 2.4f

    @JvmStatic
    fun mouthOpen(state: AvatarPresentationState, elapsedMs: Long): Float {
        val safe = state.normalized()
        val visemeOpening = when (safe.viseme) {
            "mbp" -> 0f
            "fv" -> 0.16f
            "aa" -> 0.88f
            "ee", "ih", "l", "th" -> 0.18f
            "oh" -> 0.58f
            "ou" -> 0.42f
            else -> when {
                safe.speechEnvelopeAvailable -> safe.mouthOpen
                safe.activity == "speaking" ->
                    AvatarPresentationPolicy.speechMouthOpen(elapsedMs, speaking = true)
                else -> safe.surprise * 0.20f
            }
        }
        // A typed viseme is an explicit articulation pose and must win over
        // the lower-level PCM energy envelope (for example, "mbp" closes the lips).
        return when {
            safe.viseme != "rest" -> visemeOpening.coerceIn(0f, 1f)
            safe.speechEnvelopeAvailable -> safe.mouthOpen
            safe.activity == "speaking" ->
                AvatarPresentationPolicy.speechMouthOpen(elapsedMs, speaking = true)
            else -> max(safe.mouthOpen, safe.surprise * 0.20f).coerceIn(0f, 1f)
        }
    }

    @JvmStatic
    fun smile(state: AvatarPresentationState): Float {
        val safe = state.normalized()
        return max(safe.joy, safe.empathy * 0.35f + safe.motivation * 0.10f).coerceIn(0f, 1f)
    }

    @JvmStatic
    fun frown(state: AvatarPresentationState): Float = state.normalized().sadness
}
