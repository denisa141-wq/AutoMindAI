package com.automindai.ai

import java.net.URI

/** Security and compatibility policy for OpenAI Chat Completions endpoints. */
internal object OpenAiChatEndpointPolicy {
    fun validateCloudBaseUrl(value: String): String? {
        if (value.contains("{WorkspaceId}", ignoreCase = true) || value.contains("<workspace-id>", ignoreCase = true)) {
            return "Замените Workspace ID в адресе Qwen4 на свой ID из Model Studio."
        }
        val uri = parse(value) ?: return "Некорректный URL облачного ИИ."
        if (!uri.scheme.equals("https", ignoreCase = true)) {
            return "Облачный endpoint должен использовать HTTPS."
        }
        val host = uri.host
        if (host.isNullOrBlank() || uri.userInfo != null || uri.fragment != null || uri.query != null) {
            return "URL облачного ИИ содержит недопустимые компоненты."
        }
        if (host.contains('{') || host.contains('}') || host.startsWith("<")) {
            return "Замените Workspace ID в адресе Qwen4 на свой ID из Model Studio."
        }
        return null
    }

    fun validateGatewayBaseUrl(value: String): String? {
        val uri = parse(value) ?: return "Некорректный URL Chat Gateway."
        val host = uri.host ?: return "Некорректный URL Chat Gateway."
        val loopbackHttp = uri.scheme.equals("http", ignoreCase = true) &&
            (host.equals("127.0.0.1", ignoreCase = true) ||
                host.equals("localhost", ignoreCase = true) ||
                host.equals("::1", ignoreCase = true))
        if (!uri.scheme.equals("https", ignoreCase = true) && !loopbackHttp) {
            return "Chat Gateway должен использовать HTTPS; HTTP разрешён только для loopback."
        }
        if (uri.userInfo != null || uri.fragment != null || uri.query != null) {
            return "URL Chat Gateway содержит недопустимые компоненты."
        }
        val path = uri.path.trimEnd('/')
        if (!path.endsWith("/v1") && !path.endsWith("/v1/chat/completions")) {
            return "Base URL Chat Gateway должен включать версию API /v1."
        }
        return null
    }

    fun validateLocalBaseUrl(value: String): String? {
        val uri = parse(value) ?: return "Некорректный URL локального ИИ."
        val host = uri.host ?: return "Некорректный URL локального ИИ."
        val loopback = uri.scheme.equals("http", ignoreCase = true) &&
            (host.equals("127.0.0.1", ignoreCase = true) ||
                host.equals("localhost", ignoreCase = true))
        if (!loopback) {
            return "Локальный endpoint должен использовать HTTP и точный loopback host (127.0.0.1/localhost)."
        }
        if (uri.userInfo != null || uri.fragment != null || uri.query != null) {
            return "URL локального ИИ содержит недопустимые компоненты."
        }
        return null
    }

    private fun parse(value: String): URI? =
        runCatching { URI(value.trim().trimEnd('/')) }.getOrNull()
}
