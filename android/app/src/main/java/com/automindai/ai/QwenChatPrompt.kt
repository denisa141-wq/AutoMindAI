package com.automindai.ai

/**
 * Escapes user-controlled text before it is embedded in the ChatML prompt.
 * llama.cpp parses special-token spellings in the final prompt; breaking the
 * token prefix keeps user text from creating control tokens or new messages.
 */
internal object QwenChatPrompt {
    fun escapeUserText(userText: String): String =
        userText.replace("<|", "< |")
}
