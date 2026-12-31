package com.automindai.runtime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidRuntimeProfileAdapterTest {
    private fun snapshot(
        cores: Int = 8,
        totalRam: Long = 8192L,
        availableRam: Long = 4096L,
        graphics: Boolean = true,
        batterySaver: Boolean = false,
        batterySaverKnown: Boolean = true,
        powerKnown: Boolean = true,
        onBattery: Boolean = false,
        thermal: Int = AndroidHardwareCollector.THERMAL_NORMAL,
        gpuTemp: Double? = null,
        storageTemp: Double? = null
    ) = AndroidHardwareSnapshot(
        logicalCpuCores = cores,
        totalRamMb = totalRam,
        availableRamMb = availableRam,
        dedicatedGpuMemoryMb = 0L,
        graphicsApiAvailable = graphics,
        gpuComputeAvailable = false,
        batterySaverEnabled = batterySaver,
        batterySaverStateKnown = batterySaverKnown,
        powerStateKnown = powerKnown,
        onBattery = onBattery,
        thermalState = thermal,
        gpuTemperatureCelsius = gpuTemp,
        storageTemperatureCelsius = storageTemp
    )

    @Test
    fun mapsAndroidSnapshotToSharedHardwareContractWithoutInventingGpuCompute() {
        val mapped = snapshot().toSharedHardwareSnapshot()
        assertEquals(8, mapped.logicalCpuCores)
        assertEquals(8192L, mapped.totalRamMb)
        assertTrue(mapped.graphicsAdapterAvailable)
        assertFalse(mapped.gpuComputeAvailable)
        assertEquals(0L, mapped.availableDedicatedGpuMemoryMb)
        assertEquals(SharedThermalState.NORMAL, mapped.thermalState)
    }

    @Test
    fun balancedDeviceAllowsGuardedCpuHybridWithoutClaimingGpuInference() {
        val profile = snapshot().selectAndroidRuntimeProfile()
        assertEquals(AndroidPerformanceTier.BALANCED, profile.tier)
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)
        assertEquals(AndroidInferenceMode.HYBRID, profile.inferenceMode)
        assertEquals(2, profile.maxParallelTasks)
        assertEquals(1365L, profile.maxLocalModelMemoryMb)
        assertFalse(profile.allowBackgroundHeavyTasks)
        assertFalse(profile.reduceAnimationRate)
    }

    @Test
    fun lowMemoryDeviceFallsBackToMinimalProfile() {
        val profile = snapshot(totalRam = 3072L, availableRam = 1024L)
            .selectAndroidRuntimeProfile()
        assertEquals(AndroidPerformanceTier.MINIMAL, profile.tier)
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)
        assertEquals(1, profile.maxParallelTasks)
        assertEquals(0L, profile.maxLocalModelMemoryMb)
        assertTrue(profile.reduceAnimationRate)
    }

    @Test
    fun minimalTierCanStillUseGuardedHybridInferenceWhenPhoneHasEnoughFreeMemory() {
        val profile = snapshot(cores = 8, totalRam = 3072L, availableRam = 3072L)
            .selectAndroidRuntimeProfile()
        assertEquals(AndroidPerformanceTier.MINIMAL, profile.tier)
        assertEquals(AndroidInferenceMode.HYBRID, profile.inferenceMode)
        assertTrue(profile.maxLocalModelMemoryMb > 0L)
        assertEquals(1, profile.maxParallelTasks)
    }

    @Test
    fun impossibleAvailableMemoryReadingFallsBackToMinimalProfile() {
        val profile = snapshot(totalRam = 4096L, availableRam = 8192L)
            .selectAndroidRuntimeProfile()
        assertEquals(AndroidPerformanceTier.MINIMAL, profile.tier)
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)
        assertEquals(0L, profile.maxLocalModelMemoryMb)
    }

    @Test
    fun batterySaverAndThermalPressureReduceAnimation() {
        val saver = snapshot(batterySaver = true).selectAndroidRuntimeProfile()
        assertTrue(saver.reduceAnimationRate)
        assertFalse(saver.allowBackgroundHeavyTasks)

        val hot = snapshot(thermal = AndroidHardwareCollector.THERMAL_HOT)
            .selectAndroidRuntimeProfile()
        assertTrue(hot.reduceAnimationRate)
        assertFalse(hot.allowBackgroundHeavyTasks)
    }

    @Test
    fun hotGpuDisablesLocalInferenceAndReducesAvatarRendering() {
        val profile = snapshot(gpuTemp = 84.0).selectAndroidRuntimeProfile()
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)
        assertEquals(AndroidInferenceMode.CLOUD_PREFERRED, profile.inferenceMode)
        assertEquals(1, profile.maxParallelTasks)
        assertEquals(0L, profile.maxLocalModelMemoryMb)
        assertFalse(profile.allowBackgroundHeavyTasks)
        assertTrue(profile.reduceAnimationRate)
    }

    @Test
    fun hotStorageReducesParallelWork() {
        val profile = snapshot(storageTemp = 68.0).selectAndroidRuntimeProfile()
        assertEquals(1, profile.maxParallelTasks)
        assertFalse(profile.allowBackgroundHeavyTasks)
        assertTrue(profile.reduceAnimationRate)
    }

    @Test
    fun graphicsApiDoesNotClaimAThreeDimensionalAvatarRenderer() {
        val profile = snapshot(graphics = true).selectAndroidRuntimeProfile()
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)

        val withPackagedRenderer = snapshot(graphics = true)
            .selectAndroidRuntimeProfile(avatar3DAvailable = true)
        assertEquals(AndroidAvatarMode.THREE_DIMENSIONAL, withPackagedRenderer.avatarMode)

        val withoutGraphics = snapshot(graphics = false)
            .selectAndroidRuntimeProfile(avatar3DAvailable = true)
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, withoutGraphics.avatarMode)
        assertFalse(profile.reduceAnimationRate)
    }

    @Test
    fun unknownComponentTemperaturesDoNotInventThermalPressure() {
        val profile = snapshot(gpuTemp = null, storageTemp = null).selectAndroidRuntimeProfile()
        assertEquals(AndroidPerformanceTier.BALANCED, profile.tier)
        assertFalse(profile.reduceAnimationRate)
        assertEquals(AndroidAvatarMode.TWO_DIMENSIONAL, profile.avatarMode)
    }

    @Test
    fun unknownPowerStateNeverEnablesHeavyBackgroundWork() {
        val profile = snapshot(powerKnown = false, batterySaverKnown = false)
            .selectAndroidRuntimeProfile()
        assertFalse(profile.allowBackgroundHeavyTasks)
    }
}
