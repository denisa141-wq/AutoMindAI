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

    /** Apply a GGUF LoRA adapter to the already loaded base model. */
    fun loadLoraAdapter(file: File, scale: Float = 1.0f): Boolean = false

    /** Return the runtime to the base model without an adapter. */
    fun unloadLoraAdapter() = Unit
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
    private var adapterFile: File? = null
    private var adapterScale: Float = 1.0f
    @Volatile private var lastFailure: String? = null
    private val adapterStore: LocalLoraAdapterStore? = modelFile.parentFile
        ?.takeIf { it.name == "models" }
        ?.parentFile
        ?.let { LocalLoraAdapterStore(File(it, "local-adapters")) }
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
        lastFailure = null
        // An adapter trained against a different base must never be silently
        // carried over to a newly selected GGUF model.
        adapterFile = null
        adapterScale = 1.0f
        unloadLocked()
    }

    /**
     * Select or clear the verified adapter for this base model. When the native
     * model is already resident, llama.cpp switches it immediately under its
     * process lock. When it is not loaded, the selection is retained and applied
     * immediately after the next successful base-model load.
     */
    @Synchronized
    fun updateAdapter(nextAdapter: File?, scale: Float = 1.0f): Boolean {
        if (closed || !scale.isFinite() || scale !in 0.0f..2.0f) return false
        if (nextAdapter != null) {
            // The currently embedded mobile base is the pinned Qwen3-0.6B GGUF.
            // Never mount an adapter onto the legacy Qwen2.5 fallback or an
            // unrelated model just because both files are valid GGUF containers.
            if (modelFile.name != QwenModelDownload.MODEL_FILE) return false
            if (!nextAdapter.isFile || !nextAdapter.canRead() ||
                nextAdapter.extension != "gguf" || nextAdapter.length() !in 4L..(1024L * 1024L * 1024L)
            ) return false
        }
        val currentAdapter = adapterFile
        val sameAdapter = currentAdapter?.absoluteFile?.normalize() == nextAdapter?.absoluteFile?.normalize() &&
            (nextAdapter == null || adapterScale == scale)
        if (sameAdapter) {
            if (nextAdapter == null || runtime != null) adapterStore?.confirmActive()
            return true
        }
        val activeRuntime = runtime
        if (activeRuntime != null) {
            val applied = if (nextAdapter == null) {
                activeRuntime.unloadLoraAdapter()
                true
            } else {
                activeRuntime.loadLoraAdapter(nextAdapter, scale)
            }
            if (!applied) {
                // Keep the last known-good adapter selected when the native
                // runtime rejects a replacement. The in-memory selection is
                // authoritative when no persistent adapter store is attached
                // (for example, isolated runtime tests and temporary models).
                val previous = adapterStore?.rollbackActive()
                // Without a persistent store, a failed native replacement is
                // required to leave the previously loaded adapter untouched.
                // Do not unload or retry it: the runtime's false result means
                // the replacement was rejected, not that the old adapter vanished.
                if (previous == null && currentAdapter != null) return false

                val previousFile = previous?.file
                val previousScale = previous?.scale ?: 1.0f
                val alreadyApplied = previousFile != null &&
                    currentAdapter?.absoluteFile?.normalize() == previousFile.absoluteFile.normalize() &&
                    adapterScale == previousScale
                if (previousFile != null &&
                    (alreadyApplied || activeRuntime.loadLoraAdapter(previousFile, previousScale))
                ) {
                    adapterFile = previousFile
                    adapterScale = previousScale
                    return false
                }

                // If there was no previous adapter, restore the base model.
                if (previousFile == null) {
                    activeRuntime.unloadLoraAdapter()
                    adapterFile = null
                    adapterScale = 1.0f
                    adapterStore?.confirmActive()
                    return false
                }

                // The previous adapter also failed to reload: fail closed to
                // the base model and clear the unusable persisted selection.
                activeRuntime.unloadLoraAdapter()
                adapterFile = null
                adapterScale = 1.0f
                adapterStore?.clearActive()
                adapterStore?.confirmActive()
                return false
            }
        }
        adapterFile = nextAdapter
        adapterScale = if (nextAdapter == null) 1.0f else scale
        // When runtime is lazy, leave the rollback pointer pending until the
        // first native load confirms that the adapter is actually usable.
        if (activeRuntime != null || nextAdapter == null) adapterStore?.confirmActive()
        return true
    }

    /** True only when a readable model and the latest device profile admit local inference. */
    @Synchronized
    fun isLocalInferenceAvailable(): Boolean {
        if (closed) return false
        val currentProfile = profile ?: return false
        return AndroidLocalModelPolicy.createPlan(
            currentProfile, availableRamMb, logicalCpuCores, modelFile
        ) != null
    }

    /**
     * Returns null when local inference is not admitted or fails. This makes
     * unavailable without silently switching to a network service.
     */
    /** Exact local-only failure from the most recent request; never includes prompt text. */
    fun lastFailureReason(): String? = lastFailure

    @Synchronized
    fun generateOrNull(prompt: String, maxTokens: Int = 128): String? {
        if (closed) {
            lastFailure = "Локальный движок уже закрыт. Перезапустите экран AutoMindAI."
            return null
        }
        if (prompt.isBlank()) {
            lastFailure = "Пустой запрос не передан локальной модели."
            return null
        }
        val currentProfile = profile ?: run {
            lastFailure = "Android ещё не передал профиль памяти и температуры. Повторите запрос через несколько секунд."
            return null
        }
        if (!modelFile.isFile || !modelFile.canRead()) {
            lastFailure = "Файл локальной модели отсутствует: ${modelFile.name}. Проверьте раздел «Подключения и настройки» и завершение установки Qwen3."
            return null
        }
        if (currentProfile.inferenceMode == AndroidInferenceMode.CLOUD_PREFERRED) {
            lastFailure = "Профиль устройства временно запретил локальный вывод. Проверьте свободную RAM, энергосбережение и температуру телефона."
            return null
        }
        val plan = AndroidLocalModelPolicy.createPlan(
            currentProfile, availableRamMb, logicalCpuCores, modelFile
        ) ?: run {
            lastFailure = when {
                availableRamMb < 1536L -> "Недостаточно свободной памяти для локальной Qwen3: ${availableRamMb} МБ доступно."
                currentProfile.maxLocalModelMemoryMb <= 0L -> "Профиль Android выделил 0 МБ для локальной модели."
                else -> "Локальная Qwen3 не проходит ограничение памяти: файл ${modelFile.length() / (1024 * 1024)} МБ, доступно RAM ${availableRamMb} МБ, бюджет модели ${currentProfile.maxLocalModelMemoryMb} МБ."
            }
            return null
        }

        return try {
            if (runtime == null || loadedPlan != plan) {
                unloadLocked()
                val candidate = runtimeFactory()
                try {
                    val candidatePlan = candidate.loadGgufForProfile(
                        modelFile, currentProfile, availableRamMb, logicalCpuCores
                    )
                    val selectedAdapter = adapterFile
                    if (selectedAdapter != null && !candidate.loadLoraAdapter(selectedAdapter, adapterScale)) {
                        val previous = adapterStore?.rollbackActive()
                        if (previous != null && candidate.loadLoraAdapter(previous.file, previous.scale)) {
                            adapterFile = previous.file
                            adapterScale = previous.scale
                        } else {
                            candidate.unloadLoraAdapter()
                            adapterFile = null
                            adapterScale = 1.0f
                            if (adapterStore != null) {
                                adapterStore.clearActive()
                                adapterStore.confirmActive()
                            } else {
                                throw IllegalStateException("Verified local LoRA adapter could not be applied to the base model.")
                            }
                        }
                    } else if (selectedAdapter != null) {
                        adapterStore?.confirmActive()
                    }
                    runtime = candidate
                    loadedPlan = candidatePlan
                } catch (error: Throwable) {
                    runCatching { candidate.close() }
                    throw error
                }
            }
            val activeRuntime = runtime ?: return null
            val localPrompt = AndroidLocalModelPolicy.fitPromptToContext(
                prompt, plan.contextSize, maxTokens
            )
            if (localPrompt.isBlank()) {
                lastFailure = "Запрос не помещается в доступное окно контекста локальной модели. Сократите историю диалога."
                return null
            }
            activeRuntime.generate(localPrompt, maxTokens).also {
                lastFailure = null
            }
        } catch (error: Exception) {
            lastFailure = "Ошибка локального движка Qwen3: ${safeFailure(error)}"
            unloadLocked()
            null
        } catch (error: LinkageError) {
            lastFailure = "Не удалось загрузить Android native runtime: ${safeFailure(error)}"
            unloadLocked()
            null
        } catch (error: OutOfMemoryError) {
            lastFailure = "Телефону не хватило памяти при запуске локальной Qwen3. Закройте другие приложения и повторите."
            unloadLocked()
            null
        }
    }

    @Synchronized
    fun unload() = unloadLocked()

    private fun safeFailure(error: Throwable): String {
        val detail = error.message?.trim().orEmpty().take(240)
        return if (detail.isBlank()) error.javaClass.simpleName else detail
    }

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
