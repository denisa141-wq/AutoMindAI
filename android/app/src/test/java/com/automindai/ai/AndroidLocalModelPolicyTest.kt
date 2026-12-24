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

class AndroidLocalModelPolicyTest {
    private fun writeValidGguf(file: File, payloadBytes: Int = 1024) {
        file.writeBytes(byteArrayOf(0x47, 0x47, 0x55, 0x46) + ByteArray(payloadBytes))
    }

    private fun profile(
        mode: AndroidInferenceMode = AndroidInferenceMode.HYBRID,
        budgetMb: Long = 1024L
    ) = AndroidRuntimeProfile(
        tier = AndroidPerformanceTier.BALANCED,
        avatarMode = AndroidAvatarMode.THREE_DIMENSIONAL,
        inferenceMode = mode,
        maxParallelTasks = 2,
        maxLocalModelMemoryMb = budgetMb,
        allowBackgroundHeavyTasks = false,
        reduceAnimationRate = false
    )

    @Test
    fun rejectsCloudPreferredAndLowMemoryProfiles() {
        val model = File.createTempFile("automindai-policy", ".gguf")
        try {
            writeValidGguf(model)
            assertNull(AndroidLocalModelPolicy.createPlan(profile(AndroidInferenceMode.CLOUD_PREFERRED), 4096, 8, model))
            assertNull(AndroidLocalModelPolicy.createPlan(profile(), 1024, 8, model))
        } finally {
            model.delete()
        }
    }

    @Test
    fun capsThreadsAndContextForConstrainedMemory() {
        val model = File.createTempFile("automindai-policy", ".gguf")
        try {
            model.writeBytes(ByteArray(1024))
            val plan = AndroidLocalModelPolicy.createPlan(profile(budgetMb = 512), 2048, 8, model)
            assertNotNull(plan)
            assertEquals(2, plan!!.threads)
            assertEquals(512, plan.contextSize)
            assertEquals(512L, plan.memoryBudgetMb)
        } finally {
            model.delete()
        }
    }

    @Test
    fun rejectsModelLargerThanBudget() {
        val model = File.createTempFile("automindai-policy", ".gguf")
        try {
            writeValidGguf(model, 1024 * 1024 + 1)
            assertNull(AndroidLocalModelPolicy.createPlan(profile(budgetMb = 1), 2048, 8, model))
        } finally {
            model.delete()
        }
    }
    @Test
    fun rejectsFilesWithoutGgufMagic() {
        val model = File.createTempFile("automindai-invalid", ".gguf")
        try {
            model.writeBytes("not-a-model".toByteArray())
            assertEquals(false, GgufModelPolicy.hasValidHeader(model))
            assertEquals(false, GgufModelPolicy.validate(model, 4096).accepted)
        } finally {
            model.delete()
        }
    }

    @Test
    fun acceptsGgufMagicAndRejectsTruncatedHeader() {
        val model = File.createTempFile("automindai-header", ".gguf")
        try {
            model.writeBytes(byteArrayOf(0x47, 0x47, 0x55, 0x46))
            assertEquals(true, GgufModelPolicy.hasValidHeader(model))
            model.writeBytes(byteArrayOf(0x47, 0x47, 0x55))
            assertEquals(false, GgufModelPolicy.hasValidHeader(model))
        } finally {
            model.delete()
        }
    }

}
