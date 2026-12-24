package com.automindai.ai

import java.io.File

/**
 * Embedded llama.cpp runtime. Supports CPU GGUF loading and bounded, synchronous
 * token generation. Generation is serialized with load/unload by this instance.
 */
/**
 * Qwen2.5 Instruct uses ChatML. Escape user-supplied token spellings before
 * enabling llama.cpp special-token parsing, so text cannot forge message boundaries.
 */
internal object QwenChatPrompt {
    private val reservedToken = Regex("<\\\\|[^<>\\\\r\\\\n]{1,80}\\\\|>")

    fun format(userText: String): String {
        require(userText.isNotBlank()) { "Prompt must not be blank." }
        val safeText = reservedToken.replace(userText) { match -> match.value.replace("<|", "< |") }
        return "<|im_start|>system\\nТы — AutoMindAI, русскоязычный технический ассистент. Отвечай точно, по существу и не выдумывай результаты проверок.<|im_end|>\\n" +
            "<|im_start|>user\\n$safeText<|im_end|>\\n" +
            "<|im_start|>assistant\\n"
    }
}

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
    private external fun nativeUnloadModel()

    @Volatile
    var isModelLoaded: Boolean = false
        private set

    fun version(): String = synchronized(processLock) { nativeVersion() }

    fun loadGguf(file: File, threads: Int = 2, contextSize: Int = 1024) = synchronized(processLock) {
        require(file.isFile && file.canRead()) { "GGUF model file is not readable." }
        require(file.extension.equals("gguf", ignoreCase = true)) { "Expected a .gguf model." }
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
    override fun generate(prompt: String, maxTokens: Int): String = synchronized(processLock) {
        check(activeRuntime === this && isModelLoaded) { "This runtime instance does not own the loaded local model." }
        require(prompt.isNotBlank()) { "Prompt must not be blank." }
        require(prompt.toByteArray(Charsets.UTF_8).size <= 32_768) {
            "Prompt exceeds the 32 KiB input limit."
        }
        require(maxTokens in 1..256) { "maxTokens must be between 1 and 256." }
        nativeGenerate(QwenChatPrompt.format(prompt), maxTokens)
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
