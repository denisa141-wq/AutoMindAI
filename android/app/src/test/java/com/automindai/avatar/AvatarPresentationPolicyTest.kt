package com.automindai.avatar

import com.automindai.AvatarPortraitRigPolicy
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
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
    @Test
    fun emotionPresetWritesOnlyExplicitlyMappedMhrChannels() {
        val state = AvatarPresentationState.fromEmotion(
            activity = "speaking",
            joy = 1f,
            sadness = 0.5f,
            surprise = 0.75f,
            empathy = 0f,
            interest = 1f,
            fatigue = 1f,
            motivation = 1f,
            curiosity = 1f,
            gazeX = -0.6f,
            gazeY = 0.4f,
            blink = 0.8f
        )
        assertEquals(0.4f, state.mhrCoefficients[4], 0.0001f)
        assertEquals(0.225f, state.mhrCoefficients[30], 0.0001f)
        assertEquals(0.8f, state.mhrCoefficients[12], 0.0001f)
        assertEquals(0.6125f, state.mhrCoefficients[22], 0.0001f)
        assertEquals(0.8f, state.mhrCoefficients[32], 0.0001f)
        assertEquals(-0.6f, state.gazeX, 0.0001f)
        assertEquals(0.4f, state.gazeY, 0.0001f)
        assertEquals(0.4f, state.mhrCoefficients[14], 0.0001f)
        assertEquals(0.4f, state.mhrCoefficients[15], 0.0001f)
        assertEquals(0.6f, state.mhrCoefficients[16], 0.0001f)
        assertEquals(0.6f, state.mhrCoefficients[17], 0.0001f)

        val explicitlyMapped = setOf(0, 1, 4, 5, 12, 13, 14, 15, 16, 17, 22, 23, 30, 31, 32, 33)
        val activeCoefficients = state.mhrCoefficients.indices.filter {
            state.mhrCoefficients[it] != 0f
        }.toSet()
        assertEquals(true, explicitlyMapped.containsAll(activeCoefficients))
        assertEquals(0f, state.mhrCoefficients[18], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[20], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[28], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[68], 0.0001f)
    }


    @Test
    fun gazeMapsPositiveAndNegativeDirectionsToReviewedMhrEyeChannels() {
        val state = AvatarPresentationState.fromEmotion(
            activity = "thinking",
            joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
            interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
            gazeX = 0.35f,
            gazeY = -0.25f
        )
        assertEquals(0.35f, state.mhrCoefficients[18], 0.0001f)
        assertEquals(0.35f, state.mhrCoefficients[19], 0.0001f)
        assertEquals(0.25f, state.mhrCoefficients[20], 0.0001f)
        assertEquals(0.25f, state.mhrCoefficients[21], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[14], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[15], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[16], 0.0001f)
        assertEquals(0f, state.mhrCoefficients[17], 0.0001f)
    }

    @Test
    fun ambientGazeSaccadesAreSmallDeterministicAndActivityGated() {
        val x = AvatarPresentationPolicy.ambientGazeX(1_460L, "idle")
        val y = AvatarPresentationPolicy.ambientGazeY(2_960L, "listening")
        assertEquals(x, AvatarPresentationPolicy.ambientGazeX(1_460L, "idle"), 0.0001f)
        assertEquals(true, x in 0f..0.13f)
        assertEquals(true, y in -0.07f..0f)
        assertEquals(0f, AvatarPresentationPolicy.ambientGazeX(1_460L, "speaking"), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.ambientGazeY(2_960L, "error"), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.ambientGazeX(0L, "idle"), 0.0001f)
    }

    @Test
    fun explicitGazeWinsAndInvalidGazeFallsBackToSafeAmbientMotion() {
        assertEquals(-0.5f, AvatarPresentationPolicy.resolveGazeX(-0.5f, 1_460L, "idle"), 0.0001f)
        assertEquals(0.4f, AvatarPresentationPolicy.resolveGazeY(0.4f, 2_960L, "listening"), 0.0001f)
        assertEquals(0.13f, AvatarPresentationPolicy.resolveGazeX(0f, 1_460L, "idle"), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.resolveGazeX(Float.NaN, 1_460L, "speaking"), 0.0001f)
        assertEquals(1f, AvatarPresentationPolicy.resolveGazeX(2f, 1_460L, "idle"), 0.0001f)
    }

    @Test
    fun explicitCentreGazeSuppressesAmbientSaccadesInBothAxes() {
        val centred = AvatarPresentationState.fromEmotion(
            activity = "idle",
            joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
            interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
            gazeX = 0f, gazeY = 0f, gazeExplicit = true
        )
        assertEquals(true, centred.gazeExplicit)
        assertEquals(0f, AvatarPresentationPolicy.resolveGazeX(
            centred.gazeX, 1_460L, centred.activity, centred.gazeExplicit
        ), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.resolveGazeY(
            centred.gazeY, 2_960L, centred.activity, centred.gazeExplicit
        ), 0.0001f)
        assertEquals(0f, AvatarPortraitRigPolicy.eyeOffsetX(centred, 1_460L), 0.0001f)
        assertEquals(0f, AvatarPortraitRigPolicy.eyeOffsetY(centred, 2_960L), 0.0001f)
    }

    @Test
    fun ambientGazeIsBoundedAcrossLongTimelines() {
        for (elapsed in 0L..120_000L step 37L) {
            assertTrue(AvatarPresentationPolicy.ambientGazeX(elapsed, "thinking") in -0.13f..0.13f)
            assertTrue(AvatarPresentationPolicy.ambientGazeY(elapsed, "idle") in -0.07f..0.07f)
        }
    }

    @Test
    fun blinkEnvelopeIsBoundedAndReturnsToOpenState() {
        assertEquals(0f, AvatarPresentationPolicy.blinkAt(0L), 0.0001f)
        assertEquals(0.5f, AvatarPresentationPolicy.blinkAt(45L), 0.0001f)
        assertEquals(1f, AvatarPresentationPolicy.blinkAt(100L), 0.0001f)
        assertEquals(0.5f, AvatarPresentationPolicy.blinkAt(190L), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.blinkAt(250L), 0.0001f)
        assertEquals(0f, AvatarPresentationPolicy.blinkAt(4_200L), 0.0001f)
    }

    @Test
    fun visemePacketSelectsReviewedMhrLipChannels() {
        val rounded = AvatarPresentationState.fromEmotion(
            activity = "speaking",
            joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
            interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
            viseme = "oh"
        )
        assertEquals("oh", rounded.viseme)
        assertEquals(0.20f, rounded.mhrCoefficients[24], 0.0001f)
        assertEquals(0.40f, rounded.mhrCoefficients[40], 0.0001f)
        assertEquals(0.40f, rounded.mhrCoefficients[41], 0.0001f)

        val unmapped = listOf("mbp", "fv", "l", "th").map { viseme ->
            AvatarPresentationState.fromEmotion(
                activity = "speaking",
                joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
                interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
                viseme = viseme
            )
        }
        assertEquals(true, unmapped.all { state ->
            state.viseme in setOf("mbp", "fv", "l", "th") &&
                state.mhrCoefficients.all { it == 0f }
        })
    }

    @Test
    fun measuredPcmEnvelopeIsBoundedAndPassedToTheJawMorph() {
        val state = AvatarPresentationState.fromEmotion(
            activity = "speaking",
            joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
            interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
            mouthOpen = 0.73f,
            speechEnvelopeAvailable = true
        )
        assertEquals(true, state.speechEnvelopeAvailable)
        assertEquals(0.73f, state.mouthOpen, 0.0001f)
        assertEquals(0.73f, state.mhrCoefficients[AvatarPresentationState.MHR_JAW_COEFFICIENT], 0.0001f)

        val clamped = state.copy(mouthOpen = Float.POSITIVE_INFINITY).normalized()
        assertEquals(0f, clamped.mouthOpen, 0.0001f)
        assertEquals(true, clamped.speechEnvelopeAvailable)
    }

    @Test
    fun measuredPcmEnvelopeDoesNotOverrideExplicitVisemePose() {
        val state = AvatarPresentationState.fromEmotion(
            activity = "speaking",
            joy = 0f, sadness = 0f, surprise = 0f, empathy = 0f,
            interest = 0f, fatigue = 0f, motivation = 0f, curiosity = 0f,
            viseme = "oh",
            mouthOpen = 0.9f,
            speechEnvelopeAvailable = true
        )
        assertEquals(0.20f, state.mhrCoefficients[AvatarPresentationState.MHR_JAW_COEFFICIENT], 0.0001f)
        assertEquals(0.9f, state.mouthOpen, 0.0001f)
    }

}

