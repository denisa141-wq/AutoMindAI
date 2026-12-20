package com.automindai

import org.json.JSONObject
import java.util.Locale
import kotlin.math.max

/**
 * Lightweight, explainable text-affect estimator.
 *
 * It estimates conversational tone only; it is not a clinical or identity inference system.
 * Scores are smoothed to avoid abrupt avatar expression changes between adjacent messages.
 */
internal class ConversationMoodAnalyzer(
    private val smoothing: Float = 0.35f
) {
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

        fun toJson(): JSONObject = JSONObject()
            .put("joy", joy.toDouble())
            .put("sadness", sadness.toDouble())
            .put("surprise", surprise.toDouble())
            .put("empathy", empathy.toDouble())
            .put("interest", interest.toDouble())
            .put("fatigue", fatigue.toDouble())
            .put("motivation", motivation.toDouble())
            .put("curiosity", curiosity.toDouble())
    }

    private var current = State()

    @Synchronized
    fun update(text: String): State {
        val normalized = text.lowercase(Locale.ROOT)
        if (normalized.isBlank()) return current

        val raw = State(
            joy = score(normalized, listOf("рад", "рада", "счаст", "отлично", "прекрасно", "спасибо", "класс", "здорово", "супер", "люблю", "happy", "great", "thanks", "excellent", "love")),
            sadness = score(normalized, listOf("груст", "печаль", "плохо", "жаль", "одинок", "расстро", "тяжело", "больно", "sad", "sorry", "upset", "lonely", "hurt")),
            surprise = score(normalized, listOf("неожидан", "удив", "ого", "ничего себе", "не может быть", "wow", "surprised", "unexpected")),
            empathy = score(normalized, listOf("понимаю", "сочувств", "поддерж", "пережива", "трудно тебе", "держись", "understand", "support", "with you")),
            interest = score(normalized, listOf("интересно", "расскажи", "подробнее", "хочу узнать", "объясни", "интересует", "интересуюсь", "interesting", "tell me", "explain")),
            fatigue = score(normalized, listOf("устал", "устала", "выгорел", "выгорела", "нет сил", "измотан", "сонный", "сонная", "надоело", "tired", "exhausted", "burned out")),
            motivation = score(normalized, listOf("давай сделаем", "получится", "готов работать", "вперёд", "вперед", "цель", "планирую", "добьюсь", "let's do", "we can", "motivated", "goal")),
            curiosity = score(normalized, listOf("почему", "как это", "что если", "любопытно", "а если", "интересно узнать", "why", "how does", "what if", "curious"))
        )

        val alpha = smoothing.coerceIn(0.05f, 1f)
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
        val exclamation = if (text.count { it == '!' } >= 2) 0.12f else 0f
        return (0.55f + max(0, hits - 1) * 0.12f + if (exclamation > 0f) 0.10f else 0f).coerceAtMost(1f)
    }

    private fun blend(previous: Float, next: Float, alpha: Float): Float =
        (previous * (1f - alpha) + next * alpha).coerceIn(0f, 1f)
}
