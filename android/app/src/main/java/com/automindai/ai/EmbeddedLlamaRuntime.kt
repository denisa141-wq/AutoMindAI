package com.automindai.ai

import java.io.File

/**
 * Embedded llama.cpp runtime. This API currently validates and loads a GGUF
 * model into a CPU context; token generation is deliberately not exposed until
 * the Android native decode path and device memory limits have regression tests.
 */
class EmbeddedLlamaRuntime : AutoCloseable {
    companion object {
        init { System.loadLibrary("automindai_native") }
    }

    private external fun nativeVersion(): String
    private external fun nativeLoadModel(path: String, threads: Int, contextSize: Int): Boolean
    private external fun nativeUnloadModel()

    @Volatile
    var isModelLoaded: Boolean = false
        private set

    fun version(): String = nativeVersion()

    @Synchronized
    fun loadGguf(file: File, threads: Int = 2, contextSize: Int = 1024) {
        require(file.isFile && file.canRead()) { "GGUF model file is not readable." }
        require(file.extension.equals("gguf", ignoreCase = true)) { "Expected a .gguf model." }
        require(threads in 1..8) { "Thread count must be between 1 and 8." }
        require(contextSize in 256..4096) { "Context size must be between 256 and 4096." }
        nativeUnloadModel()
        isModelLoaded = nativeLoadModel(file.absolutePath, threads, contextSize)
        check(isModelLoaded) { "llama.cpp could not load this GGUF model." }
    }

    /**
     * Load only when the current device profile admits the model within a
     * conservative memory budget. This does not guarantee native allocations
     * will succeed and does not enable token generation by itself.
     */
    @Synchronized
    fun loadGgufForProfile(
        file: File,
        profile: com.automindai.runtime.AndroidRuntimeProfile,
        availableRamMb: Long,
        logicalCpuCores: Int
    ): AndroidLocalModelLoadPlan {
        val plan = AndroidLocalModelPolicy.createPlan(
            profile, availableRamMb, logicalCpuCores, file
        ) ?: throw IllegalStateException(
            "Local model loading is disabled by the current Android resource profile."
        )
        loadGguf(file, plan.threads, plan.contextSize)
        return plan
    }

    @Synchronized
    override fun close() {
        nativeUnloadModel()
        isModelLoaded = false
    }
}
