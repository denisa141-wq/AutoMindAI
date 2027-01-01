package com.automindai.ai

/**
 * Escapes user-controlled text before it is embedded in the ChatML prompt.
 * llama.cpp parses special-token spellings in the final prompt; breaking the
 * token prefix keeps user text from creating control tokens or new messages.
 */
internal object QwenChatPrompt {
    fun escapeUserText(userText: String): String =
        userText.replace("<|", "< |")

    fun format(userText: String): String {
        val systemText = "Ты — AutoMindAI, русскоязычный универсальный ИИ-помощник с углублённой специализацией " +
            "по автомобильной диагностике, ремонту двигателей, автоэлектрике и ECU. " +
            "Помогай и по другим темам. Для автомобильных задач отделяй подтверждённые измерения, " +
            "коды и факты от гипотез; предлагай безопасные пошаговые проверки и не утверждай, " +
            "что проверка выполнена без результатов. Не выдумывай факты."
        return "<|im_start|>system\n$systemText<|im_end|>\n" +
            "<|im_start|>user\n${escapeUserText(userText)}<|im_end|>\n" +
            "<|im_start|>assistant\n"
    }
}
