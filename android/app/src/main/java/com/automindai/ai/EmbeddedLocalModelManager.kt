package com.automindai.ai

import com.automindai.runtime.AndroidInferenceMode
import com.automindai.runtime.AndroidRuntimeProfile
import java.io.File

/**
 * Owns one process-local GGUF runtime and applies the current device admission
 * policy before loading. Native initialization is lazy and failures are
 * contained so the caller can continue with its cloud/server fallback.
 */
interface LocalInferenceRuntime : AutoCloseable {
    fun loadGgufForProfile(
        file: File,
        profile: AndroidRuntimeProfile,
        availableRamMb: Long,
        logicalCpuCores: Int
    ): AndroidLocalModelLoadPlan
    fun generate(prompt: String, maxTokens: Int = 128): String
}

class EmbeddedLocalModelManager(
    private var modelFile: File,
    private val runtimeFactory: () -> LocalInferenceRuntime
) : AutoCloseable {
    private var runtime: LocalInferenceRuntime? = null
    private var loadedPlan: AndroidLocalModelLoadPlan? = null
    private var profile: AndroidRuntimeProfile? = null
    private var availableRamMb: Long = 0L
    private var logicalCpuCores: Int = 0
    private var closed = false

    @Synchronized
    fun updateDeviceProfile(
        nextProfile: AndroidRuntimeProfile,
        nextAvailableRamMb: Long,
        nextLogicalCpuCores: Int
    ) {
        if (closed) return
        val normalizedRam = nextAvailableRamMb.coerceAtLeast(0L)
        val normalizedCores = nextLogicalCpuCores.coerceAtLeast(0)
        val nextPlan = AndroidLocalModelPolicy.createPlan(
            nextProfile, normalizedRam, normalizedCores, modelFile
        )
        val policyChanged = profile?.inferenceMode != nextProfile.inferenceMode
        profile = nextProfile
        availableRamMb = normalizedRam
        logicalCpuCores = normalizedCores
        // Ignore small telemetry fluctuations. Unload only when admission is
        // revoked or the effective load plan (context/threads/budget) changes.
        if (policyChanged || (loadedPlan != null && loadedPlan != nextPlan)) unloadLocked()
    }

    /**
     * Switch the GGUF source after a verified download completes while the
     * Activity remains open. Keep the current device profile and unload only
     * the old native runtime; the next request loads the new file.
     */
    @Synchronized
    fun updateModelFile(nextModelFile: File) {
        if (closed) return
        if (modelFile.absoluteFile.normalize() == nextModelFile.absoluteFile.normalize()) return
        modelFile = nextModelFile
        unloadLocked()
    }

    /**
     * Returns null when local inference is not admitted or fails. This makes
     * cloud/server failover explicit and prevents native failures escaping UI.
     */
    @Synchronized
    fun generateOrNull(prompt: String, maxTokens: Int = 128): String? {
        if (closed || prompt.isBlank()) return null
        val currentProfile = profile ?: return null
        if (currentProfile.inferenceMode == AndroidInferenceMode.CLOUD_PREFERRED) return null
        val plan = AndroidLocalModelPolicy.createPlan(
            currentProfile, availableRamMb, logicalCpuCores, modelFile
        ) ?: return null

        return try {
            if (runtime == null || loadedPlan != plan) {
                unloadLocked()
                val candidate = runtimeFactory()
                runtime = candidate
                loadedPlan = candidate.loadGgufForProfile(
                    modelFile, currentProfile, availableRamMb, logicalCpuCores
                )
            }
            val activeRuntime = runtime ?: return null
            val localPrompt = AndroidLocalModelPolicy.fitPromptToContext(
                prompt, plan.contextSize, maxTokens
            )
            if (localPrompt.isBlank()) return null
            activeRuntime.generate(localPrompt, maxTokens)
        } catch (_: Exception) {
            unloadLocked()
            null
        } catch (_: LinkageError) {
            unloadLocked()
            null
        } catch (_: OutOfMemoryError) {
            unloadLocked()
            null
        }
    }

    @Synchronized
    fun unload() = unloadLocked()

    private fun unloadLocked() {
        val old = runtime
        runtime = null
        loadedPlan = null
        runCatching { old?.close() }
    }

    @Synchronized
    override fun close() {
        if (closed) return
        closed = true
        unloadLocked()
    }
}
