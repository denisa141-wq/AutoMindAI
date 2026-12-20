package com.automindai.ai

import java.io.File

object GgufModelPolicy {
    const val MAX_MODEL_FILE_BYTES: Long = 2_500_000_000L
    const val DEFAULT_CONTEXT_SIZE: Int = 1024

    data class Validation(val accepted: Boolean, val reason: String)

    fun validate(file: File, availableRamMb: Long): Validation {
        if (!file.exists() || !file.isFile || !file.canRead())
            return Validation(false, "Файл модели недоступен.")
        if (!file.name.endsWith(".gguf", ignoreCase = true))
            return Validation(false, "Поддерживается только формат GGUF.")
        val size = file.length()
        if (size <= 0L || size > MAX_MODEL_FILE_BYTES)
            return Validation(false, "Размер GGUF должен быть больше нуля и не превышать 2.5 ГБ.")
        if (availableRamMb < 2048L)
            return Validation(false, "Недостаточно свободной RAM: требуется минимум 2 ГБ для попытки загрузки.")
        // File-size and RAM checks are conservative admission checks, not a guarantee
        // that a given quantization/context will fit once KV cache and graph buffers exist.
        if (size / (1024L * 1024L) > availableRamMb / 2L)
            return Validation(false, "Модель слишком велика относительно доступной RAM.")
        return Validation(true, "Файл прошёл предварительную проверку; загрузка ещё должна быть проверена.")
    }
}
