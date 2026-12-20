package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ConversationMoodAnalyzerTest {
    @Test
    fun detectsSingleClearCueAboveDominantThreshold() {
        val curiosity = ConversationMoodAnalyzer().update("Почему?")
        assertTrue(curiosity.curiosity >= 0.18f)
        assertEquals("Любопытство", curiosity.dominant())

        val sadness = ConversationMoodAnalyzer().update("Грустно")
        assertTrue(sadness.sadness >= 0.18f)
        assertEquals("Грусть", sadness.dominant())
    }

    @Test
    fun matchesSharedCppSingleCueAndEmphasisEvidence() {
        val singleCue = ConversationMoodAnalyzer().update("Почему?")
        assertEquals(0.1925f, singleCue.curiosity, 0.0001f)

        val emphasized = ConversationMoodAnalyzer().update("Почему!!")
        assertEquals(0.2275f, emphasized.curiosity, 0.0001f)

        val twoCues = ConversationMoodAnalyzer().update("Почему? Что если?")
        assertEquals(0.2345f, twoCues.curiosity, 0.0001f)

        val threeCues = ConversationMoodAnalyzer().update("Почему? Что если? Любопытно?")
        assertEquals(0.2765f, threeCues.curiosity, 0.0001f)
    }

    @Test
    fun detectsPositiveMoodFromRussianText() {
        val state = ConversationMoodAnalyzer().update("Я очень рад, спасибо, это отлично!")
        assertTrue(state.joy > 0.2f)
        assertEquals("Радость", state.dominant())
    }

    @Test
    fun detectsFatigueAndCuriosity() {
        val analyzer = ConversationMoodAnalyzer()
        val tired = analyzer.update("Я очень устал, совсем нет сил")
        assertTrue(tired.fatigue > 0.1f)

        val curious = ConversationMoodAnalyzer().update("Почему это происходит? Хочу узнать подробнее")
        assertTrue(curious.curiosity > 0.05f)
        assertTrue(curious.interest > 0.05f)
    }

    @Test
    fun smoothsTransitionsInsteadOfSwitchingAbruptly() {
        val analyzer = ConversationMoodAnalyzer(smoothing = 0.25f)
        val first = analyzer.update("Это отлично, я счастлив!")
        val second = analyzer.update("Мне грустно и очень плохо")
        assertTrue(second.joy > 0f)
        assertTrue(second.sadness > 0f)
        assertTrue(second.joy < first.joy)
    }

    @Test
    fun returnsToNeutralOnNeutralMessages() {
        val analyzer = ConversationMoodAnalyzer(smoothing = 1f)
        analyzer.update("Это отлично!")
        val neutral = analyzer.update("Проверим параметры двигателя")
        assertEquals("Нейтральное состояние", neutral.dominant())
    }

    @Test
    fun whitespaceInputDecaysStateLikeSharedCppAnalyzer() {
        val analyzer = ConversationMoodAnalyzer()
        val initial = analyzer.update("Почему?")
        val decayed = analyzer.update("   \n\t")
        assertEquals(initial.curiosity * 0.65f, decayed.curiosity, 0.0001f)
    }

    @Test
    fun clampsSmoothingAndEmotionScores() {
        val analyzer = ConversationMoodAnalyzer(smoothing = 2f)
        val state = analyzer.update("Супер! Отлично! Прекрасно! Я счастлив!")
        assertTrue(state.joy in 0f..1f)

        val invalidSmoothing = ConversationMoodAnalyzer(smoothing = Float.NaN)
        val finiteState = invalidSmoothing.update("Почему?")
        assertEquals(0.1925f, finiteState.curiosity, 0.0001f)
    }
}
