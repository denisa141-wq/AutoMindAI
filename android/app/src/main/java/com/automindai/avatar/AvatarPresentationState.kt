package com.automindai.avatar

import kotlin.math.abs
import kotlin.math.sin

private fun Float.safeUnit(): Float = if (isFinite()) coerceIn(0f, 1f) else 0f
private fun Float.safeSigned(): Float = if (isFinite()) coerceIn(-1f, 1f) else 0f

/**
 * Renderer-neutral face packet shared by the Android 2D and MHR/Filament views.
 * MHR coefficient i maps to GLB shape_(45+i), matching the Bevy adapter.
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
    /** Distinguishes an intentional centre gaze (0, 0) from unspecified gaze. */
    val gazeExplicit: Boolean = false,
    val blink: Float = 0f,
    val viseme: String = "rest",
    val mouthOpen: Float = 0f,
    /** True only when mouthOpen is sampled from the PCM audio currently playing. */
    val speechEnvelopeAvailable: Boolean = false,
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
        gazeExplicit = gazeExplicit,
        blink = blink.safeUnit(),
        viseme = AvatarPresentationPolicy.normalizeViseme(viseme),
        mouthOpen = mouthOpen.safeUnit(),
        speechEnvelopeAvailable = speechEnvelopeAvailable,
        mhrCoefficients = FloatArray(MHR_EXPRESSION_COUNT) { index ->
            mhrCoefficients.getOrNull(index)?.takeIf { it.isFinite() }?.coerceIn(-1f, 1f) ?: 0f
        }
    )

    companion object {
        const val MHR_EXPRESSION_COUNT = 72
        const val MHR_TARGET_OFFSET = 45
        const val MHR_JAW_COEFFICIENT = 24

        /**
         * Conservative authored expression preset using only reviewed MHR v1
         * indices from assets/mhr_expression_map_v1.json. These are presentation
         * heuristics, not a claim that the source rig defines emotion semantics.
         */
        fun fromEmotion(
            activity: String,
            joy: Float,
            sadness: Float,
            surprise: Float,
            empathy: Float,
            interest: Float,
            fatigue: Float,
            motivation: Float,
            curiosity: Float,
            gazeX: Float = 0f,
            gazeY: Float = 0f,
            gazeExplicit: Boolean = false,
            blink: Float = 0f,
            viseme: String = "rest",
            mouthOpen: Float = 0f,
            speechEnvelopeAvailable: Boolean = false
        ): AvatarPresentationState {
            val j = joy.safeUnit()
            val s = sadness.safeUnit()
            val u = surprise.safeUnit()
            val e = empathy.safeUnit()
            val i = interest.safeUnit()
            val f = fatigue.safeUnit()
            val m = motivation.safeUnit()
            val c = curiosity.safeUnit()
            val gx = gazeX.safeSigned()
            val gy = gazeY.safeSigned()
            val b = blink.safeUnit()
            val safeViseme = AvatarPresentationPolicy.normalizeViseme(viseme)
            val coefficients = FloatArray(MHR_EXPRESSION_COUNT)

            // Gaze signs follow the MHR catalog: negative X = left, positive X = right;
            // negative Y = up, positive Y = down. Each direction is mirrored to both eyes.
            if (gx < 0f) {
                coefficients[16] = -gx
                coefficients[17] = -gx
            } else if (gx > 0f) {
                coefficients[18] = gx
                coefficients[19] = gx
            }
            if (gy > 0f) {
                coefficients[14] = gy
                coefficients[15] = gy
            } else if (gy < 0f) {
                coefficients[20] = -gy
                coefficients[21] = -gy
            }

            // Only MHR expression indices explicitly listed in
            // assets/mhr_expression_map_v1.json are applied.
            coefficients[0] = s * 0.25f
            coefficients[1] = s * 0.25f
            coefficients[4] = j * 0.40f + e * 0.10f
            coefficients[5] = coefficients[4]
            coefficients[12] = b
            coefficients[13] = b
            coefficients[22] = (u * 0.55f + c * 0.20f).coerceAtMost(1f)
            coefficients[23] = coefficients[22]
            coefficients[30] = s * 0.45f
            coefficients[31] = coefficients[30]
            coefficients[32] = (j * 0.65f + e * 0.15f + m * 0.15f).coerceAtMost(1f)
            coefficients[33] = coefficients[32]

            // Only visemes backed by the reviewed MHR map write morph weights.
            // Unmapped visemes remain metadata and do not guess target indices.
            when (safeViseme) {
                "aa" -> coefficients[24] = 0.55f
                "ee", "ih" -> {
                    coefficients[24] = 0.12f
                    coefficients[42] = 0.35f
                    coefficients[43] = 0.35f
                }
                "oh", "ou" -> {
                    coefficients[24] = 0.20f
                    coefficients[40] = 0.40f
                    coefficients[41] = 0.40f
                }
            }

            val safeMouthOpen = mouthOpen.safeUnit()
            // An available PCM envelope is a measured speech-energy signal.
            // It drives the jaw only while no explicit viseme pose is selected.
            if (speechEnvelopeAvailable && safeViseme == "rest") {
                coefficients[MHR_JAW_COEFFICIENT] = safeMouthOpen
            }

            return AvatarPresentationState(
                activity = activity,
                joy = j,
                sadness = s,
                surprise = u,
                empathy = e,
                interest = i,
                fatigue = f,
                motivation = m,
                curiosity = c,
                gazeX = gx,
                gazeY = gy,
                gazeExplicit = gazeExplicit,
                blink = b,
                viseme = safeViseme,
                mouthOpen = safeMouthOpen,
                speechEnvelopeAvailable = speechEnvelopeAvailable,
                mhrCoefficients = coefficients
            ).normalized()
        }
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

    /** Bounded shared speech envelope for renderers without real phoneme alignment. */
    @JvmStatic
    fun speechMouthOpen(elapsedMs: Long, speaking: Boolean): Float {
        if (!speaking) return 0f
        val phase = elapsedMs.coerceAtLeast(0L) / 1000.0
        return (0.08 + 0.42 * abs(sin(phase * 13.0))).toFloat().coerceIn(0f, 0.5f)
    }

    /** Deterministic occasional blink, shared by renderer update loops. */
    @JvmStatic
    fun blinkAt(elapsedMs: Long): Float {
        val phase = elapsedMs.coerceAtLeast(0L) % 4_200L
        return when {
            phase < 90L -> smoothStep(phase / 90f)
            phase < 130L -> 1f
            phase < 250L -> 1f - smoothStep((phase - 130L) / 120f)
            else -> 0f
        }
    }

    /** Smooth eyelid acceleration/deceleration avoids a linear, mechanical blink. */
    private fun smoothStep(value: Float): Float {
        val t = value.coerceIn(0f, 1f)
        return t * t * (3f - 2f * t)
    }

    /**
     * Small deterministic eye saccades make a neutral avatar feel attentive
     * without random motion, network input, or overriding an explicit gaze.
     * Values are normalized to the MHR eye-channel range [-1, 1].
     */
    @JvmStatic
    fun ambientGazeX(elapsedMs: Long, activity: String): Float =
        ambientSaccade(elapsedMs, periodMs = 5_200L, activeStartMs = 1_100L, activeDurationMs = 720L,
            amplitude = 0.13f, direction = 1f, activity = activity)

    @JvmStatic
    fun ambientGazeY(elapsedMs: Long, activity: String): Float =
        ambientSaccade(elapsedMs, periodMs = 6_400L, activeStartMs = 2_650L, activeDurationMs = 620L,
            amplitude = 0.07f, direction = -1f, activity = activity)

    /** Resolve an explicit horizontal gaze first, otherwise use subtle local motion. */
    @JvmStatic
    fun resolveGazeX(
        explicitGaze: Float,
        elapsedMs: Long,
        activity: String,
        gazeExplicit: Boolean = false
    ): Float = resolveExplicitGaze(explicitGaze, gazeExplicit) ?: ambientGazeX(elapsedMs, activity)

    /** Resolve an explicit vertical gaze first, otherwise use subtle local motion. */
    @JvmStatic
    fun resolveGazeY(
        explicitGaze: Float,
        elapsedMs: Long,
        activity: String,
        gazeExplicit: Boolean = false
    ): Float = resolveExplicitGaze(explicitGaze, gazeExplicit) ?: ambientGazeY(elapsedMs, activity)

    private fun resolveExplicitGaze(value: Float, gazeExplicit: Boolean): Float? {
        if (gazeExplicit) return value.takeIf { it.isFinite() }?.coerceIn(-1f, 1f) ?: 0f
        return value.takeIf { it.isFinite() && abs(it) > 0.001f }?.coerceIn(-1f, 1f)
    }

    private fun ambientSaccade(
        elapsedMs: Long,
        periodMs: Long,
        activeStartMs: Long,
        activeDurationMs: Long,
        amplitude: Float,
        direction: Float,
        activity: String
    ): Float {
        when (normalizeActivity(activity)) {
            "idle", "listening", "thinking" -> Unit
            else -> return 0f
        }
        val phase = elapsedMs.coerceAtLeast(0L) % periodMs
        val position = phase - activeStartMs
        if (position < 0L || position >= activeDurationMs) return 0f
        val normalized = position.toFloat() / activeDurationMs
        val ramp = when {
            normalized < 0.18f -> normalized / 0.18f
            normalized > 0.78f -> (1f - normalized) / 0.22f
            else -> 1f
        }.coerceIn(0f, 1f)
        // Smoothstep avoids a visible jump at the beginning and end of a saccade.
        val smooth = ramp * ramp * (3f - 2f * ramp)
        return amplitude * direction * smooth
    }

    @JvmStatic
    fun mhrTargetIndex(coefficientIndex: Int): Int =
        if (coefficientIndex in 0 until AvatarPresentationState.MHR_EXPRESSION_COUNT) {
            AvatarPresentationState.MHR_TARGET_OFFSET + coefficientIndex
        } else -1
}

