package com.automindai

/** Deterministic timing and input validation for the local 2D portrait renderer. */
object AvatarPortraitMotion {
    const val IDLE = "idle"
    const val DEFAULT_FRAMES_PER_SECOND = 8
    const val REDUCED_FRAMES_PER_SECOND = 4

    @JvmStatic
    fun framesPerSecond(reducedAnimationRate: Boolean): Int =
        if (reducedAnimationRate) REDUCED_FRAMES_PER_SECOND else DEFAULT_FRAMES_PER_SECOND

    @JvmStatic
    fun frameIntervalMs(reducedAnimationRate: Boolean): Long =
        1000L / framesPerSecond(reducedAnimationRate)

    private val supportedActivities = setOf(
        "idle", "listening", "thinking", "speaking", "interrupted", "error"
    )

    @JvmStatic
    fun normalizeActivity(value: String?): String {
        val normalized = value?.trim()?.lowercase().orEmpty()
        return normalized.takeIf { it in supportedActivities } ?: IDLE
    }

    @JvmStatic
    fun frameIndex(elapsedMs: Long, frameCount: Int = 4, framesPerSecond: Int = 8): Int {
        if (frameCount <= 1 || framesPerSecond <= 0) return 0
        val frameDurationMs = (1000L / framesPerSecond).coerceAtLeast(1L)
        val elapsedFrames = elapsedMs.coerceAtLeast(0L) / frameDurationMs
        return (elapsedFrames % frameCount.toLong()).toInt()
    }
}
