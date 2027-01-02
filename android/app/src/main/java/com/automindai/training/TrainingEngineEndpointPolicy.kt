package com.automindai.training

import java.net.URI

/** Transport policy for the optional SFT/DPO training gateway. */
internal object TrainingEngineEndpointPolicy {
    /** CPU SFT or QLoRA-capable SFT may start; DPO uses its separately probed CPU runtime. */
    fun canStartTraining(
        mode: String,
        cpuTrainingEnabled: Boolean,
        dpoCpuTrainingEnabled: Boolean,
        qloraEnabled: Boolean,
        useQlora: Boolean,
    ): Boolean = when (mode) {
        "sft" -> if (useQlora) qloraEnabled else cpuTrainingEnabled
        "dpo" -> dpoCpuTrainingEnabled && !useQlora
        else -> false
    }

    fun validateBaseUrl(value: String): String? {
        val uri = runCatching { URI(value.trim().trimEnd('/')) }.getOrNull()
            ?: return "Некорректный URL Training Engine."
        val host = uri.host ?: return "Некорректный URL Training Engine."
        val loopbackHttp = uri.scheme.equals("http", true) &&
            (host.equals("127.0.0.1", true) || host.equals("localhost", true) || host == "::1")
        if (!uri.scheme.equals("https", true) && !loopbackHttp) {
            return "Training Engine должен использовать HTTPS; HTTP разрешён только для loopback."
        }
        if (uri.userInfo != null || uri.query != null || uri.fragment != null ||
            uri.path.isNotEmpty() && uri.path != "/") {
            return "Укажите только базовый URL Training Engine без пути, параметров и учётных данных."
        }
        return null
    }
}

