package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Test

class AvatarPortraitMotionTest {
    @Test
    fun unknownActivityFallsBackToIdle() {
        assertEquals("idle", AvatarPortraitMotion.normalizeActivity(null))
        assertEquals("idle", AvatarPortraitMotion.normalizeActivity("unknown-state"))
        assertEquals("idle", AvatarPortraitMotion.normalizeActivity(" "))
    }

    @Test
    fun knownAvatarActivitiesArePreserved() {
        listOf("idle", "listening", "thinking", "speaking", "interrupted", "error").forEach {
            assertEquals(it, AvatarPortraitMotion.normalizeActivity(it))
        }
        assertEquals("speaking", AvatarPortraitMotion.normalizeActivity(" SPEAKING "))
    }

    @Test
    fun powerPolicyReducesSpeakingSpriteFromEightToFourFramesPerSecond() {
        assertEquals(125L, AvatarPortraitMotion.frameIntervalMs(reducedAnimationRate = false))
        assertEquals(250L, AvatarPortraitMotion.frameIntervalMs(reducedAnimationRate = true))
        assertEquals(1, AvatarPortraitMotion.frameIndex(250L, framesPerSecond = AvatarPortraitMotion.framesPerSecond(true)))
        assertEquals(0, AvatarPortraitMotion.frameIndex(1_000L, framesPerSecond = AvatarPortraitMotion.framesPerSecond(true)))
    }

    @Test
    fun speakingSpriteCyclesAtEightFramesPerSecond() {
        assertEquals(0, AvatarPortraitMotion.frameIndex(0L))
        assertEquals(1, AvatarPortraitMotion.frameIndex(125L))
        assertEquals(2, AvatarPortraitMotion.frameIndex(250L))
        assertEquals(3, AvatarPortraitMotion.frameIndex(375L))
        assertEquals(0, AvatarPortraitMotion.frameIndex(500L))
        assertEquals(3, AvatarPortraitMotion.frameIndex(499L))
    }

    @Test
    fun frameIndexRejectsInvalidAnimationParameters() {
        assertEquals(0, AvatarPortraitMotion.frameIndex(100L, frameCount = 0))
        assertEquals(0, AvatarPortraitMotion.frameIndex(100L, frameCount = 1))
        assertEquals(0, AvatarPortraitMotion.frameIndex(100L, framesPerSecond = 0))
        assertEquals(0, AvatarPortraitMotion.frameIndex(-50L))
    }
}
