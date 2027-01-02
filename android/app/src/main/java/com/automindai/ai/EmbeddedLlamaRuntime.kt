package com.automindai.ai

import java.io.File

/**
 * Embedded llama.cpp runtime. Supports CPU GGUF loading and bounded, synchronous
 * token generation. Generation is serialized with load/unload by this instance.
 */
/** Prompt formatting is delegated to the GGUF's embedded chat template in llama.cpp. */

class EmbeddedLlamaRuntime : LocalInferenceRuntime {
    companion object {
        init { System.loadLibrary("automindai_native") }
        // llama.cpp state is process-global in the JNI bridge; serialize all
        // runtime instances and track which instance owns the loaded model.
        private val processLock = Any()
        private var activeRuntime: EmbeddedLlamaRuntime? = null
    }

    private external fun nativeVersion(): String
    private external fun nativeLoadModel(path: String, threads: Int, contextSize: Int): Boolean
    private external fun nativeGenerate(prompt: String, maxTokens: Int): String?
    private external fun nativeLoadAdapter(path: String, scale: Float): Boolean
    private external fun nativeUnloadAdapter()
    private external fun nativeUnloadModel()

    @Volatile
    var isModelLoaded: Boolean = false
        private set

    fun version(): String = synchronized(processLock) { nativeVersion() }

    fun loadGguf(file: File, threads: Int = 2, contextSize: Int = 1024) = synchronized(processLock) {
        require(file.isFile && file.canRead()) { "GGUF model file is not readable." }
        require(file.extension.equals("gguf", ignoreCase = true)) { "Expected a .gguf model." }
        require(file.length() in 4L..GgufModelPolicy.MAX_MODEL_FILE_BYTES) {
            "GGUF model size must be between 4 bytes and 2.5 GB."
        }
        require(GgufModelPolicy.hasValidHeader(file)) { "Invalid GGUF container header." }
        // The bundled Qwen provisioning filename is a trust boundary. Metadata
        // cache entries are only UI hints; re-hash the complete file immediately
        // before native loading so same-size/same-mtime replacement is rejected.
        if (file.name == QwenModelDownload.MODEL_FILE) {
            require(QwenModelDownload.hasPinnedIntegrity(file)) {
                "Pinned Qwen model failed full SHA-256 integrity verification."
            }
        }
        require(threads in 1..8) { "Thread count must be between 1 and 8." }
        require(contextSize in 256..4096) { "Context size must be between 256 and 4096." }
        nativeUnloadModel()
        activeRuntime?.isModelLoaded = false
        activeRuntime = null
        isModelLoaded = nativeLoadModel(file.absolutePath, threads, contextSize)
        check(isModelLoaded) { "llama.cpp could not load this GGUF model." }
        activeRuntime = this
    }

    /**
     * Generates a complete response locally. This is intentionally bounded and
     * synchronous; streaming/cancellation will be added through a callback API
     * after the JNI decode path has device-level regression coverage.
     */
    override fun loadLoraAdapter(file: File, scale: Float): Boolean = synchronized(processLock) {
        if (activeRuntime !== this || !isModelLoaded) return@synchronized false
        if (!file.isFile || !file.canRead() || !file.extension.equals("gguf", ignoreCase = true)) {
            return@synchronized false
        }
        if (file.length() !in 4L..(1024L * 1024L * 1024L) ||
            !GgufModelPolicy.hasValidHeader(file) ||
            !scale.isFinite() || scale !in 0.0f..2.0f
        ) return@synchronized false
        nativeLoadAdapter(file.absolutePath, scale)
    }

    override fun unloadLoraAdapter() = synchronized(processLock) {
        if (activeRuntime === this && isModelLoaded) nativeUnloadAdapter()
    }

    override fun generate(prompt: String, maxTokens: Int): String = synchronized(processLock) {
        check(activeRuntime === this && isModelLoaded) { "This runtime instance does not own the loaded local model." }
        require(prompt.isNotBlank()) { "Prompt must not be blank." }
        require(prompt.toByteArray(Charsets.UTF_8).size <= 32_768) {
            "Prompt exceeds the 32 KiB input limit."
        }
        require(maxTokens in 1..256) { "maxTokens must be between 1 and 256." }
        nativeGenerate(QwenChatPrompt.escapeUserText(prompt), maxTokens)
            ?: throw IllegalStateException("Local llama.cpp generation failed or exceeded the context window.")
    }

    /**
     * Load only when the current device profile admits the model within a
     * conservative memory budget. This does not guarantee native allocations
     * will succeed.
     */
    override fun loadGgufForProfile(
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

    override fun close() = synchronized(processLock) {
        if (activeRuntime === this) {
            nativeUnloadModel()
            activeRuntime = null
        }
        isModelLoaded = false
    }
}
