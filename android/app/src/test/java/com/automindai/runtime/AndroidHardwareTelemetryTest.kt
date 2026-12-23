package com.automindai.runtime

import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidHardwareTelemetryTest {
    @Test
    fun emitsVersionedContractAndKnownMeasurements() {
        val snapshot = AndroidHardwareSnapshot(
            logicalCpuCores = 8,
            totalRamMb = 8192L,
            availableRamMb = 4096L,
            dedicatedGpuMemoryMb = 0L,
            graphicsApiAvailable = true,
            gpuComputeAvailable = false,
            batterySaverEnabled = false,
            batterySaverStateKnown = true,
            powerStateKnown = true,
            onBattery = false,
            thermalState = AndroidHardwareCollector.THERMAL_NORMAL,
            gpuTemperatureCelsius = 74.2,
            storageTemperatureCelsius = null
        )

        val json = snapshot.toTelemetryJson(collectedAtEpochMs = 1234L)

        assertTrue(json.contains("\"schema_version\":1"))
        assertTrue(json.contains("\"platform\":\"android\""))
        assertTrue(json.contains("\"collected_at_epoch_ms\":1234"))
        assertTrue(json.contains("\"logical_cpu_cores\":8"))
        assertTrue(json.contains("\"dedicated_gpu_memory_mb\":null"))
        assertTrue(json.contains("\"gpu_compute_available\":false"))
        assertTrue(json.contains("\"thermal_state\":\"normal\""))
        assertTrue(json.contains("\"gpu_temperature_celsius\":74.2"))
        assertTrue(json.contains("\"storage_temperature_celsius\":null"))
    }

    @Test
    fun unknownPowerAndThermalMeasurementsRemainNull() {
        val snapshot = AndroidHardwareSnapshot(
            logicalCpuCores = 4,
            totalRamMb = 4096L,
            availableRamMb = 1024L,
            dedicatedGpuMemoryMb = 0L,
            graphicsApiAvailable = false,
            gpuComputeAvailable = false,
            batterySaverEnabled = false,
            batterySaverStateKnown = false,
            powerStateKnown = false,
            onBattery = false,
            thermalState = AndroidHardwareCollector.THERMAL_UNKNOWN
        )

        val json = snapshot.toTelemetryJson(collectedAtEpochMs = 0L)

        assertTrue(json.contains("\"battery_saver_enabled\":null"))
        assertTrue(json.contains("\"on_battery\":null"))
        assertTrue(json.contains("\"thermal_state\":null"))
    }
}
