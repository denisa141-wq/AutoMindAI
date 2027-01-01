package com.automindai.ai

/** One completed user/assistant exchange retained for the current app session. */
data class ConversationTurn(
    val userText: String,
    val assistantText: String
)

/**
 * Builds a compact plain-text transcript for both the local GGUF model and
 * OpenAI-compatible providers. The limits keep small on-device context windows usable.
 */
internal object ConversationPrompt {
    const val MAX_HISTORY_TURNS = 2
    const val MAX_CURRENT_TEXT_CHARS = 4_000
    private const val MAX_HISTORY_USER_CHARS = 180
    private const val MAX_HISTORY_ASSISTANT_CHARS = 260

    fun compose(history: List<ConversationTurn>, currentUserText: String): String {
        val current = currentUserText.trim()
        require(current.isNotBlank()) { "Введите сообщение." }
        require(current.length <= MAX_CURRENT_TEXT_CHARS) {
            "Сообщение слишком длинное. Максимум — 4000 символов."
        }

        return buildString {
            val recent = history.takeLast(MAX_HISTORY_TURNS)
            if (recent.isNotEmpty()) {
                appendLine("Краткий контекст предыдущего диалога:")
                recent.forEach { turn ->
                    val user = turn.userText.flattenHistoryText()
                        .takeLast(MAX_HISTORY_USER_CHARS).escapeMarkers()
                    val assistant = turn.assistantText.flattenHistoryText()
                        .take(MAX_HISTORY_ASSISTANT_CHARS).escapeMarkers()
                    if (user.isNotBlank() && assistant.isNotBlank()) {
                        appendLine("Пользователь: $user")
                        appendLine("Ассистент: $assistant")
                    }
                }
                appendLine("Учитывай контекст, но отвечай прежде всего на новую реплику.")
            }
            append("Текущая реплика пользователя:\n")
            append(current.escapeMarkers())
        }
    }

    private fun String.flattenHistoryText(): String =
        replace("\r\n", " ").replace('\r', ' ').replace('\n', ' ').trim()

    private fun String.escapeMarkers(): String = replace("<|", "< |")
}
