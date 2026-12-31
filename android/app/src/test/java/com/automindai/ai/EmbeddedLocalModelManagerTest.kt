package com.automindai.ai

import com.automindai.runtime.AndroidAvatarMode
import com.automindai.runtime.AndroidInferenceMode
import com.automindai.runtime.AndroidPerformanceTier
import com.automindai.runtime.AndroidRuntimeProfile
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertNotNull
import org.junit.Test

class EmbeddedLocalModelManagerTest {
    private class FakeRuntime : LocalInferenceRuntime {
        var loads = 0
        var closes = 0
        var generations = 0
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
            assertNull(manager.generateOrNull("retry"))
            assertEquals(2, calls)
            manager.close()
        } finally { file.delete() }
    }
}
