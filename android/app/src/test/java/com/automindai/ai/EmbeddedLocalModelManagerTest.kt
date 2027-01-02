package com.automindai.ai

import com.automindai.runtime.AndroidAvatarMode
import com.automindai.runtime.AndroidInferenceMode
import com.automindai.runtime.AndroidPerformanceTier
import com.automindai.runtime.AndroidRuntimeProfile
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

class EmbeddedLocalModelManagerTest {
    private class FakeRuntime : LocalInferenceRuntime {
        var loads = 0
        var closes = 0
        var generations = 0
        var activeAdapter: File? = null
        var adapterLoads = 0
        var acceptAdapter = true
        var rejectedAdapter: File? = null
        override fun loadLoraAdapter(file: File, scale: Float): Boolean {
            if (!acceptAdapter || file.absoluteFile.normalize() == rejectedAdapter?.absoluteFile?.normalize()) return false
            adapterLoads++
            activeAdapter = file
            return true
        }
        override fun unloadLoraAdapter() { activeAdapter = null }
        override fun loadGgufForProfile(
            file: File,
            profile: AndroidRuntimeProfile,
            availableRamMb: Long,
            logicalCpuCores: Int
        ): AndroidLocalModelLoadPlan {
            loads++
            return AndroidLocalModelPolicy.createPlan(profile, availableRamMb, logicalCpuCores, file)!!
        }
        override fun generate(prompt: String, maxTokens: Int): String {
            generations++
            return "local:$prompt"
        }
        override fun close() { closes++ }
    }

    private fun profile(mode: AndroidInferenceMode = AndroidInferenceMode.HYBRID) =
        AndroidRuntimeProfile(
            AndroidPerformanceTier.BALANCED,
            AndroidAvatarMode.THREE_DIMENSIONAL,
            mode, 2, 1024L, false, false
        )

    @Test
    fun localAvailabilityRequiresReadableModelAndAdmittingDeviceProfile() {
        val file = File.createTempFile("automindai-model", ".gguf")
        file.writeBytes(ByteArray(1024))
        try {
            val manager = EmbeddedLocalModelManager(file) { FakeRuntime() }
            assertFalse(manager.isLocalInferenceAvailable())

            manager.updateDeviceProfile(profile(AndroidInferenceMode.CLOUD_PREFERRED), 4096L, 8)
            assertFalse(manager.isLocalInferenceAvailable())

            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertEquals(true, manager.isLocalInferenceAvailable())

            manager.updateDeviceProfile(profile(), 1024L, 8)
            assertFalse(manager.isLocalInferenceAvailable())

            manager.updateDeviceProfile(profile(), 4096L, 8)
            manager.close()
            assertFalse(manager.isLocalInferenceAvailable())
        } finally {
            file.delete()
        }
    }

    @Test
    fun loadsOnlyOnceAndReusesRuntimeForRepeatedPrompts() {
        val file = File.createTempFile("automindai-model", ".gguf")
        file.writeBytes(ByteArray(1024))
        val fake = FakeRuntime()
        try {
            val manager = EmbeddedLocalModelManager(file) { fake }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertEquals("local:hello", manager.generateOrNull("hello"))
            assertEquals("local:again", manager.generateOrNull("again"))
            assertEquals(1, fake.loads)
            assertEquals(2, fake.generations)
            manager.close()
            assertEquals(1, fake.closes)
        } finally { file.delete() }
    }

    @Test
    fun cloudPreferredProfileDoesNotInitializeNativeRuntime() {
        val file = File.createTempFile("automindai-model", ".gguf")
        file.writeBytes(ByteArray(1024))
        var factoryCalls = 0
        try {
            val manager = EmbeddedLocalModelManager(file) {
                factoryCalls++
                FakeRuntime()
            }
            manager.updateDeviceProfile(profile(AndroidInferenceMode.CLOUD_PREFERRED), 4096L, 8)
            assertNull(manager.generateOrNull("hello"))
            assertEquals(0, factoryCalls)
            manager.close()
        } finally { file.delete() }
    }

    @Test
    fun profileChangeUnloadsRuntimeBeforeReevaluation() {
        val file = File.createTempFile("automindai-model", ".gguf")
        file.writeBytes(ByteArray(1024))
        val runtimes = mutableListOf<FakeRuntime>()
        try {
            val manager = EmbeddedLocalModelManager(file) {
                FakeRuntime().also(runtimes::add)
            }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNotNull(manager.generateOrNull("hello"))
            manager.updateDeviceProfile(profile(), 2048L, 8)
            assertEquals(1, runtimes[0].closes)
            assertNotNull(manager.generateOrNull("again"))
            assertEquals(2, runtimes.size)
            manager.close()
        } finally { file.delete() }
    }

    @Test
    fun modelFileCanBeSwitchedAfterDownloadWithoutLosingDeviceProfile() {
        val oldFile = File.createTempFile("automindai-old-model", ".gguf")
        val newFile = File.createTempFile("automindai-new-model", ".gguf")
        oldFile.writeBytes(ByteArray(1024))
        newFile.writeBytes(ByteArray(2048))
        val runtimes = mutableListOf<FakeRuntime>()
        try {
            val manager = EmbeddedLocalModelManager(oldFile) {
                FakeRuntime().also { runtimes += it }
            }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNotNull(manager.generateOrNull("before download"))
            manager.updateModelFile(newFile)
            assertEquals(1, runtimes[0].closes)
            assertNotNull(manager.generateOrNull("after download"))
            assertEquals(2, runtimes.size)
            manager.close()
            assertEquals(1, runtimes[1].closes)
        } finally {
            oldFile.delete()
            newFile.delete()
        }
    }

    @Test
    fun selectedAdapterIsAppliedAfterEveryLazyBaseModelLoadAndCanBeCleared() {
        val directory = java.nio.file.Files.createTempDirectory("automindai-lora-runtime").toFile()
        val base = File(directory, QwenModelDownload.MODEL_FILE)
        val adapter = File.createTempFile("automindai-adapter", ".gguf")
        base.writeBytes(ByteArray(1024))
        adapter.writeBytes(byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte()))
        val runtimes = mutableListOf<FakeRuntime>()
        try {
            val manager = EmbeddedLocalModelManager(base) {
                FakeRuntime().also(runtimes::add)
            }
            assertEquals(true, manager.updateAdapter(adapter, 0.8f))
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNotNull(manager.generateOrNull("first"))
            assertEquals(adapter, runtimes.last().activeAdapter)
            assertEquals(1, runtimes.last().adapterLoads)

            manager.updateDeviceProfile(profile(), 2048L, 8)
            assertNotNull(manager.generateOrNull("after runtime reload"))
            assertEquals(adapter, runtimes.last().activeAdapter)
            assertEquals(1, runtimes.last().adapterLoads)

            assertEquals(true, manager.updateAdapter(null))
            assertEquals(null, runtimes.last().activeAdapter)
            manager.close()
        } finally {
            base.delete()
            adapter.delete()
            directory.delete()
        }
    }

    @Test
    fun lazyNativeLoadFailureRestoresPreviousApprovedAdapterFromDisk() {
        val appFiles = java.nio.file.Files.createTempDirectory("automindai-lora-app").toFile()
        val models = File(appFiles, "models").apply { mkdirs() }
        val base = File(models, QwenModelDownload.MODEL_FILE).apply { writeBytes(ByteArray(1024)) }
        val store = LocalLoraAdapterStore(File(appFiles, "local-adapters"))
        val originalBytes = byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte(), 1)
        val replacementBytes = originalBytes + byteArrayOf(2)
        fun descriptor(bytes: ByteArray, version: String) = ActiveAdapterDescriptor(
            version, java.security.MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") {
                (it.toInt() and 0xff).toString(16).padStart(2, '0')
            }, bytes.size.toLong(), "/models/Qwen3-0.6B", LocalLoraAdapterStore.DOWNLOAD_PATH
        )
        val original = descriptor(originalBytes, "v20270102_120000_deadbeef")
        val replacement = descriptor(replacementBytes, "v20270102_120001_deadbeef")
        val runtime = FakeRuntime()
        try {
            store.install(original, java.io.ByteArrayInputStream(originalBytes))
            store.confirmActive()
            val oldInstalled = store.readActive()!!
            store.install(replacement, java.io.ByteArrayInputStream(replacementBytes))
            runtime.rejectedAdapter = store.readActive()!!.file

            val manager = EmbeddedLocalModelManager(base) { runtime }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertEquals(true, manager.updateAdapter(store.readActive()!!.file))
            assertNotNull(manager.generateOrNull("first local response"))

            assertEquals(original.version, store.readActive()?.version)
            assertEquals(oldInstalled.file, runtime.activeAdapter)
            assertFalse(File(appFiles, "local-adapters/previous.json").exists())
            manager.close()
        } finally {
            appFiles.deleteRecursively()
        }
    }

    @Test
    fun failedPersistedAdapterSwitchRestoresPreviousPointerAndKeepsRuntimeAdapter() {
        val appFiles = java.nio.file.Files.createTempDirectory("automindai-lora-switch-store").toFile()
        val models = File(appFiles, "models").apply { mkdirs() }
        val base = File(models, QwenModelDownload.MODEL_FILE).apply { writeBytes(ByteArray(1024)) }
        val store = LocalLoraAdapterStore(File(appFiles, "local-adapters"))
        val previousBytes = byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte(), 1)
        val candidateBytes = previousBytes + byteArrayOf(2)
        fun descriptor(bytes: ByteArray, version: String) = ActiveAdapterDescriptor(
            version, java.security.MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") {
                (it.toInt() and 0xff).toString(16).padStart(2, '0')
            }, bytes.size.toLong(), "/models/Qwen3-0.6B", LocalLoraAdapterStore.DOWNLOAD_PATH
        )
        val previousDescriptor = descriptor(previousBytes, "v20270102_121000_deadbeef")
        val candidateDescriptor = descriptor(candidateBytes, "v20270102_121001_cafe1234")
        val runtime = FakeRuntime()
        try {
            val previous = store.install(previousDescriptor, java.io.ByteArrayInputStream(previousBytes))
            store.confirmActive()
            val manager = EmbeddedLocalModelManager(base) { runtime }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNotNull(manager.generateOrNull("load local base"))
            assertEquals(true, manager.updateAdapter(previous.file))
            assertEquals(previous.file, runtime.activeAdapter)

            val candidate = store.install(candidateDescriptor, java.io.ByteArrayInputStream(candidateBytes))
            runtime.acceptAdapter = false
            assertEquals(false, manager.updateAdapter(candidate.file))
            assertEquals(previous.version, store.readActive()?.version)
            assertEquals(previous.file, runtime.activeAdapter)
            assertFalse(File(appFiles, "local-adapters/previous.json").exists())
            manager.close()
        } finally {
            appFiles.deleteRecursively()
        }
    }

    @Test
    fun failedAdapterSwitchKeepsPreviouslySelectedAdapter() {
        val directory = java.nio.file.Files.createTempDirectory("automindai-lora-switch").toFile()
        val base = File(directory, QwenModelDownload.MODEL_FILE)
        val adapter = File.createTempFile("automindai-adapter", ".gguf")
        val replacement = File.createTempFile("automindai-replacement", ".gguf")
        base.writeBytes(ByteArray(1024))
        adapter.writeBytes(byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte()))
        replacement.writeBytes(byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte()))
        val runtime = FakeRuntime()
        try {
            val manager = EmbeddedLocalModelManager(base) { runtime }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNotNull(manager.generateOrNull("first"))
            assertEquals(true, manager.updateAdapter(adapter))
            assertEquals(adapter, runtime.activeAdapter)
            runtime.acceptAdapter = false
            assertEquals(false, manager.updateAdapter(replacement))
            assertEquals(adapter, runtime.activeAdapter)
            manager.close()
        } finally {
            base.delete()
            adapter.delete()
            replacement.delete()
            directory.delete()
        }
    }

    @Test
    fun missingLocalModelReturnsAnActionableOfflineDiagnostic() {
        val directory = java.nio.file.Files.createTempDirectory("automindai-missing-model").toFile()
        val missing = File(directory, QwenModelDownload.MODEL_FILE)
        try {
            val manager = EmbeddedLocalModelManager(missing) { error("Runtime must not initialize") }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNull(manager.generateOrNull("hello"))
            assertTrue(manager.lastFailureReason()?.contains("отсутствует") == true)
            manager.close()
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun lowMemoryAdmissionReturnsAnActionableOfflineDiagnostic() {
        val file = File.createTempFile("automindai-low-memory", ".gguf")
        file.writeBytes(ByteArray(1024))
        try {
            val manager = EmbeddedLocalModelManager(file) { error("Runtime must not initialize") }
            manager.updateDeviceProfile(profile(), 1024L, 8)
            assertNull(manager.generateOrNull("hello"))
            assertTrue(manager.lastFailureReason()?.contains("Недостаточно свободной памяти") == true)
            manager.close()
        } finally {
            file.delete()
        }
    }

    @Test
    fun failedNativeInitializationIsContainedAndCanBeRetried() {
        val file = File.createTempFile("automindai-model", ".gguf")
        file.writeBytes(ByteArray(1024))
        var calls = 0
        try {
            val manager = EmbeddedLocalModelManager(file) {
                calls++
                object : LocalInferenceRuntime {
                    override fun loadGgufForProfile(file: File, profile: AndroidRuntimeProfile,
                        availableRamMb: Long, logicalCpuCores: Int): AndroidLocalModelLoadPlan {
                        throw UnsatisfiedLinkError("native library unavailable")
                    }
                    override fun generate(prompt: String, maxTokens: Int) = "unreachable"
                    override fun close() {}
                }
            }
            manager.updateDeviceProfile(profile(), 4096L, 8)
            assertNull(manager.generateOrNull("hello"))
            assertTrue(manager.lastFailureReason()?.contains("native library unavailable") == true)
            assertNull(manager.generateOrNull("retry"))
            assertEquals(2, calls)
            manager.close()
        } finally { file.delete() }
    }
}
