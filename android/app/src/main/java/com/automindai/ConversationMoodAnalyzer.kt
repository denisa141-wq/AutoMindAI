package com.automindai

import java.util.Locale
import kotlin.math.max

/**
 * Lightweight, explainable text-affect estimator.
 *
 * It estimates conversational tone only; it is not a clinical or identity inference system.
 * Its lexical rules and bounded evidence formula mirror the shared C++ analyzer.
 */
internal class ConversationMoodAnalyzer(smoothing: Float = 0.35f) {
    private val smoothing = if (smoothing.isFinite()) smoothing.coerceIn(0.05f, 1f) else 0.35f
    data class State(
        val joy: Float = 0f,
        val sadness: Float = 0f,
        val surprise: Float = 0f,
        val empathy: Float = 0f,
        val interest: Float = 0f,
        val fatigue: Float = 0f,
        val motivation: Float = 0f,
        val curiosity: Float = 0f
    ) {
        fun dominant(): String {
            val values = mapOf(
                "Радость" to joy, "Грусть" to sadness, "Удивление" to surprise,
                "Эмпатия" to empathy, "Интерес" to interest, "Усталость" to fatigue,
                "Мотивация" to motivation, "Любопытство" to curiosity
            )
            val winner = values.maxByOrNull { it.value }
            return if (winner == null || winner.value < 0.18f) "Нейтральное состояние" else winner.key
        }


    }

    private var current = State()

    @Synchronized
    fun update(text: String): State {
        val normalized = text.lowercase(Locale.ROOT)
        // Match the shared C++ analyzer: only an empty input skips smoothing;
        // whitespace-only input decays prior evidence toward neutral.
        if (normalized.isEmpty()) return current

        val raw = State(
            joy = score(normalized, listOf("рад", "счаст", "отлично", "прекрасно", "спасибо", "супер", "здорово", "happy", "great", "thanks")),
            sadness = score(normalized, listOf("груст", "печаль", "плохо", "одинок", "расстро", "sad", "lonely", "upset")),
            surprise = score(normalized, listOf("удив", "неожидан", "ого", "wow", "surpris")),
            empathy = score(normalized, listOf("понимаю", "сочувств", "поддерж", "пережива", "support", "understand")),
            interest = score(normalized, listOf("интересно", "расскажи", "подробнее", "объясни", "интересует", "interesting", "explain")),
            fatigue = score(normalized, listOf("устал", "выгор", "нет сил", "измотан", "tired", "exhausted")),
            motivation = score(normalized, listOf("давай сделаем", "вперёд", "вперед", "получится", "добьюсь", "motivated")),
            curiosity = score(normalized, listOf("почему", "что если", "любопыт", "why", "what if", "curious"))
        )

        val alpha = smoothing
        current = State(
            joy = blend(current.joy, raw.joy, alpha),
            sadness = blend(current.sadness, raw.sadness, alpha),
            surprise = blend(current.surprise, raw.surprise, alpha),
            empathy = blend(current.empathy, raw.empathy, alpha),
            interest = blend(current.interest, raw.interest, alpha),
            fatigue = blend(current.fatigue, raw.fatigue, alpha),
            motivation = blend(current.motivation, raw.motivation, alpha),
            curiosity = blend(current.curiosity, raw.curiosity, alpha)
        )
        return current
    }

    @Synchronized
    fun reset(): State {
        current = State()
        return current
    }

    private fun score(text: String, terms: List<String>): Float {
        val hits = terms.count { text.contains(it) }
        if (hits == 0) return 0f
        val emphasis = if (text.count { it == '!' } >= 2) 0.10f else 0f
        return (0.55f + max(0, hits - 1) * 0.12f + emphasis).coerceAtMost(1f)
    }

    private fun blend(previous: Float, next: Float, alpha: Float): Float =
        (previous * (1f - alpha) + next * alpha).coerceIn(0f, 1f)
}
