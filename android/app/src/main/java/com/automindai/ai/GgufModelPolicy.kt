package com.automindai.ai

import java.io.File
import java.io.FileInputStream

object GgufModelPolicy {
    const val MAX_MODEL_FILE_BYTES: Long = 2_500_000_000L
    const val DEFAULT_CONTEXT_SIZE: Int = 1024
    private val GGUF_MAGIC = byteArrayOf(0x47, 0x47, 0x55, 0x46) // "GGUF"

    data class Validation(val accepted: Boolean, val reason: String)

    /** Validate the GGUF container header independently of the filename. */
    fun hasValidHeader(file: File): Boolean {
        if (!file.isFile || !file.canRead() || file.length() < GGUF_MAGIC.size) return false
        return try {
            FileInputStream(file).use { input ->
                val actual = ByteArray(GGUF_MAGIC.size)
                var offset = 0
                while (offset < actual.size) {
                    val count = input.read(actual, offset, actual.size - offset)
                    if (count <= 0) return false
                    offset += count
                }
                actual.contentEquals(GGUF_MAGIC)
            }
        } catch (_: Exception) {
            false
        }
    }

    fun validate(file: File, availableRamMb: Long): Validation {
        if (!file.exists() || !file.isFile || !file.canRead())
            return Validation(false, "Файл модели недоступен.")
        if (!file.name.endsWith(".gguf", ignoreCase = true))
            return Validation(false, "Поддерживается только формат GGUF.")
        val size = file.length()
        if (size < GGUF_MAGIC.size || size > MAX_MODEL_FILE_BYTES)
            return Validation(false, "Размер GGUF должен быть не меньше 4 байт и не превышать 2.5 ГБ.")
        if (!hasValidHeader(file))
            return Validation(false, "Некорректная сигнатура GGUF.")
        if (availableRamMb < 2048L)
            return Validation(false, "Недостаточно свободной RAM: требуется минимум 2 ГБ для попытки загрузки.")
        // File-size and RAM checks are conservative admission checks, not a guarantee
        // that a given quantization/context will fit once KV cache and graph buffers exist.
        if (size / (1024L * 1024L) > availableRamMb / 2L)
            return Validation(false, "Модель слишком велика относительно доступной RAM.")
        return Validation(true, "Файл прошёл предварительную проверку; загрузка ещё должна быть проверена.")
    }
}
