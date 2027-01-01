package com.automindai.ai

import org.json.JSONArray
import org.json.JSONObject

/**
 * Bounded serialization for the encrypted on-device conversation context.
 * Only the last two completed turns are retained because ConversationPrompt
 * deliberately limits the small local model's context window.
 */
internal object ConversationHistoryCodec {
    private const val MAX_USER_CHARS = ConversationPrompt.MAX_CURRENT_TEXT_CHARS
    private const val MAX_ASSISTANT_CHARS = 8_000
    private const val MAX_SERIALIZED_CHARS = 32_768

    fun encode(history: List<ConversationTurn>): String {
        val array = JSONArray()
        history.takeLast(ConversationPrompt.MAX_HISTORY_TURNS).forEach { turn ->
            val user = turn.userText.trim().take(MAX_USER_CHARS)
            val assistant = turn.assistantText.trim().take(MAX_ASSISTANT_CHARS)
            if (user.isNotBlank() && assistant.isNotBlank()) {
                array.put(JSONObject().put("user", user).put("assistant", assistant))
            }
        }
        return array.toString()
    }

    fun decode(serialized: String): List<ConversationTurn> {
        if (serialized.isBlank() || serialized.length > MAX_SERIALIZED_CHARS) return emptyList()
        return runCatching {
            val array = JSONArray(serialized)
            val start = (array.length() - ConversationPrompt.MAX_HISTORY_TURNS).coerceAtLeast(0)
            buildList {
                for (index in start until array.length()) {
                    val item = array.optJSONObject(index) ?: continue
                    val user = item.optString("user").trim().take(MAX_USER_CHARS)
                    val assistant = item.optString("assistant").trim().take(MAX_ASSISTANT_CHARS)
                    if (user.isNotBlank() && assistant.isNotBlank()) {
                        add(ConversationTurn(user, assistant))
                    }
                }
            }
        }.getOrDefault(emptyList())
    }
}
