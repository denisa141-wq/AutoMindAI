package com.automindai.avatar

import kotlin.math.abs
import kotlin.math.sin

/**
 * Renderer-neutral face packet shared by the Android 2D and MHR/Filament views.
 *
 * Emotion and gaze values are normalized presentation hints. The 72 MHR
 * coefficients follow the Bevy contract: coefficient i -> GLB shape_(45+i).
 * Speech envelope is deterministic and deliberately distinct from phoneme timing.
 */
data class AvatarPresentationState(
    val activity: String = "idle",
    val joy: Float = 0f,
    val sadness: Float = 0f,
    val surprise: Float = 0f,
    val empathy: Float = 0f,
    val interest: Float = 0f,
    val fatigue: Float = 0f,
    val motivation: Float = 0f,
    val curiosity: Float = 0f,
    val gazeX: Float = 0f,
    val gazeY: Float = 0f,
    val blink: Float = 0f,
    val viseme: String = "rest",
    val mouthOpen: Float = 0f,
    val mhrCoefficients: FloatArray = FloatArray(MHR_EXPRESSION_COUNT)
) {
    fun normalized(): AvatarPresentationState = copy(
        activity = AvatarPresentationPolicy.normalizeActivity(activity),
        joy = joy.safeUnit(),
        sadness = sadness.safeUnit(),
        surprise = surprise.safeUnit(),
        empathy = empathy.safeUnit(),
        interest = interest.safeUnit(),
        fatigue = fatigue.safeUnit(),
        motivation = motivation.safeUnit(),
        curiosity = curiosity.safeUnit(),
        gazeX = gazeX.safeSigned(),
        gazeY = gazeY.safeSigned(),
        blink = blink.safeUnit(),
        viseme = AvatarPresentationPolicy.normalizeViseme(viseme),
        mouthOpen = mouthOpen.safeUnit(),
        mhrCoefficients = FloatArray(MHR_EXPRESSION_COUNT) { index ->
            mhrCoefficients.getOrNull(index)?.takeIf { it.isFinite() }?.coerceIn(-1f, 1f) ?: 0f
        }
    )

    companion object {
        const val MHR_EXPRESSION_COUNT = 72
        const val MHR_TARGET_OFFSET = 45
        const val MHR_JAW_COEFFICIENT = 24

        fun fromEmotion(
            activity: String,
            joy: Float,
            sadness: Float,
            surprise: Float,
            empathy: Float,
            interest: Float,
            fatigue: Float,
            motivation: Float,
            curiosity: Float
        ): AvatarPresentationState = AvatarPresentationState(
            activity = activity,
            joy = joy,
            sadness = sadness,
            surprise = surprise,
            empathy = empathy,
            interest = interest,
            fatigue = fatigue,
            motivation = motivation,
            curiosity = curiosity
        ).normalized()
    }
}

object AvatarPresentationPolicy {
    private val activities = setOf("idle", "listening", "thinking", "speaking", "interrupted", "error")
    private val visemes = setOf("rest", "aa", "ee", "ih", "oh", "ou", "mbp", "fv", "l", "th")

    @JvmStatic
    fun normalizeActivity(value: String?): String =
        value?.trim()?.lowercase()?.takeIf { it in activities } ?: "idle"

    @JvmStatic
    fun normalizeViseme(value: String?): String =
        value?.trim()?.lowercase()?.takeIf { it in visemes } ?: "rest"

    /** A bounded shared speech envelope for renderers without real phoneme alignment. */
    @JvmStatic
    fun speechMouthOpen(elapsedMs: Long, speaking: Boolean): Float {
        if (!speaking) return 0f
        val phase = elapsedMs.coerceAtLeast(0L) / 1000.0
        return (0.08 + 0.42 * abs(sin(phase * 13.0))).toFloat().coerceIn(0f, 0.5f)
    }

    /** MHR coefficient packet -> native GLB morph target index, or -1 if invalid. */
    @JvmStatic
    fun mhrTargetIndex(coefficientIndex: Int): Int =
        if (coefficientIndex in 0 until AvatarPresentationState.MHR_EXPRESSION_COUNT) {
            AvatarPresentationState.MHR_TARGET_OFFSET + coefficientIndex
        } else -1

    private fun Float.safeUnit(): Float = if (isFinite()) coerceIn(0f, 1f) else 0f
    private fun Float.safeSigned(): Float = if (isFinite()) coerceIn(-1f, 1f) else 0f
}
