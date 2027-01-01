package com.automindai.avatar

import org.junit.Assert.assertEquals
import org.junit.Assert.assertArrayEquals
import org.junit.Test

class AvatarPresentationPolicyTest {
    @Test
    fun activityAndVisemeAreAllowlisted() {
        assertEquals("speaking", AvatarPresentationPolicy.normalizeActivity(" SPEAKING "))
        assertEquals("idle", AvatarPresentationPolicy.normalizeActivity("unknown"))
        assertEquals("aa", AvatarPresentationPolicy.normalizeViseme("AA"))
        assertEquals("rest", AvatarPresentationPolicy.normalizeViseme("not-a-viseme"))
    }

    @Test
    fun emotionGazeBlinkAndMorphValuesAreClampedAndFinite() {
        val normalized = AvatarPresentationState(
            joy = 1.5f,
            sadness = Float.NaN,
            gazeX = -2f,
            gazeY = 0.25f,
            blink = 2f,
            mhrCoefficients = floatArrayOf(2f, Float.NaN, -2f)
        ).normalized()
        assertEquals(1f, normalized.joy)
        assertEquals(0f, normalized.sadness)
        assertEquals(-1f, normalized.gazeX)
        assertEquals(0.25f, normalized.gazeY)
        assertEquals(1f, normalized.blink)
        assertEquals(1f, normalized.mhrCoefficients[0])
        assertEquals(0f, normalized.mhrCoefficients[1])
        assertEquals(-1f, normalized.mhrCoefficients[2])
        assertEquals(0f, normalized.mhrCoefficients[71])
    }

    @Test
    fun mhrCoefficientOrderMatchesBevyShape45Through116Contract() {
        assertEquals(45, AvatarPresentationPolicy.mhrTargetIndex(0))
        assertEquals(69, AvatarPresentationPolicy.mhrTargetIndex(24))
        assertEquals(116, AvatarPresentationPolicy.mhrTargetIndex(71))
        assertEquals(-1, AvatarPresentationPolicy.mhrTargetIndex(-1))
        assertEquals(-1, AvatarPresentationPolicy.mhrTargetIndex(72))
    }

    @Test
    fun sharedSpeechEnvelopeIsBoundedAndSilentOutsideSpeaking() {
        assertEquals(0f, AvatarPresentationPolicy.speechMouthOpen(1000L, false))
        val values = listOf(0L, 80L, 160L, 240L, 320L).map {
            AvatarPresentationPolicy.speechMouthOpen(it, true)
        }
        assertEquals(true, values.all { it in 0f..0.5f })
        assertEquals(0.08f, values.first(), 0.0001f)
    }
}
