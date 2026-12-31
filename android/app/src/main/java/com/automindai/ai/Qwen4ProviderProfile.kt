package com.automindai.ai

/** Server/cloud profile for Qwen4-Max with an open-weight self-hosted alternative. */
internal object Qwen4ProviderProfile {
    const val MODEL_ID = "qwen4-max"
    const val OPEN_MODEL_ID = "qwen4-35b-a3b"
    const val REGION_SINGAPORE = "ap-southeast-1"
    const val DEFAULT_BASE_URL =
        "https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1"

    /** Build the recommended Singapore Model Studio endpoint from a workspace ID. */
    fun singaporeBaseUrl(workspaceId: String): String? {
        val id = workspaceId.trim().lowercase()
        // Model Studio documents IDs such as llm-xxxxxxxxxxxxxxxx and ws-xxxxxxxxxxxxxxxx.
        // Keep the suffix DNS-label safe and require an official workspace prefix.
        if (!id.matches(Regex("(?:llm|ws)-[a-z0-9](?:[a-z0-9-]{6,60}[a-z0-9])"))) return null
        return "https://$id.$REGION_SINGAPORE.maas.aliyuncs.com/compatible-mode/v1"
    }
}
