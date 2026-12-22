package com.automindai.ai

import com.automindai.runtime.AndroidRuntimeProfile
import java.io.File

/**
 * Conservative admission policy for optional on-device GGUF loading.
 *
 * File size is only a lower-bound proxy for resident memory; callers must not
 * interpret admission as proof that model initialization will fit. The native
 * loader remains responsible for allocation failure handling.
 */
data class AndroidLocalModelLoadPlan(
    val threads: Int,
    val contextSize: Int,
    val maxModelFileBytes: Long,
    val memoryBudgetMb: Long
)

object AndroidLocalModelPolicy {
    private const val MIN_AVAILABLE_RAM_MB = 1536L
    private const val MAX_CONTEXT = 2048

    fun createPlan(
        profile: AndroidRuntimeProfile,
        availableRamMb: Long,
        logicalCpuCores: Int,
        modelFile: File
    ): AndroidLocalModelLoadPlan? {
        if (!modelFile.isFile || !modelFile.canRead() || modelFile.length() <= 0L) return null
        if (profile.inferenceMode == com.automindai.runtime.AndroidInferenceMode.CLOUD_PREFERRED) return null
        if (availableRamMb < MIN_AVAILABLE_RAM_MB) return null
        if (profile.maxLocalModelMemoryMb <= 0L) return null

        val budgetMb = minOf(profile.maxLocalModelMemoryMb, availableRamMb / 3L, 4096L)
        if (budgetMb <= 0L) return null
        val budgetBytes = budgetMb * 1024L * 1024L
        // Reserve at least one third of the inference budget for runtime
        // overhead, KV cache, allocator fragmentation and non-mapped tensors.
        val modelFileLimitBytes = budgetBytes * 2L / 3L
        if (modelFile.length() > modelFileLimitBytes) return null

        val threads = minOf(
            logicalCpuCores.coerceAtLeast(1),
            profile.maxParallelTasks.coerceIn(1, 2),
            2
        )
        val contextSize = when {
            budgetMb >= 1536L && availableRamMb >= 4096L -> MAX_CONTEXT
            budgetMb >= 768L -> 1024
            else -> 512
        }
        return AndroidLocalModelLoadPlan(
            threads = threads.coerceAtLeast(1),
            contextSize = contextSize,
            maxModelFileBytes = modelFileLimitBytes,
            memoryBudgetMb = budgetMb
        )
    }
}
