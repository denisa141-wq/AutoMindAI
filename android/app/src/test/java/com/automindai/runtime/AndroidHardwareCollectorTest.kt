package com.automindai.runtime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidHardwareCollectorTest {
    @Test
    fun missingActivityManagerDisablesGraphicsAndReportsUnknownMemoryAsZero() {
        val telemetry = resolveAndroidServiceTelemetry(
            activityManagerAvailable = false,
            powerManagerAvailable = true,
            totalRamMb = 8192L,
            availableRamMb = 4096L,
            glesVersion = 0x30000,
            batterySaverEnabled = false
        )
        assertEquals(0L, telemetry.totalRamMb)
        assertEquals(0L, telemetry.availableRamMb)
        assertFalse(telemetry.graphicsApiAvailable)
        assertTrue(telemetry.batterySaverStateKnown)
    }

    @Test
    fun missingPowerManagerDoesNotInventBatterySaverState() {
        val telemetry = resolveAndroidServiceTelemetry(
            activityManagerAvailable = true,
            powerManagerAvailable = false,
            totalRamMb = 8192L,
            availableRamMb = 4096L,
            glesVersion = 0x30000,
            batterySaverEnabled = true
        )
        assertTrue(telemetry.graphicsApiAvailable)
        assertFalse(telemetry.batterySaverEnabled)
        assertFalse(telemetry.batterySaverStateKnown)
    }

    @Test
    fun bothMissingServicesProduceConservativeFallbacks() {
        val telemetry = resolveAndroidServiceTelemetry(
            activityManagerAvailable = false,
            powerManagerAvailable = false,
            totalRamMb = 8192L,
            availableRamMb = 4096L,
            glesVersion = 0x30000,
            batterySaverEnabled = true
        )
        assertEquals(0L, telemetry.totalRamMb)
        assertEquals(0L, telemetry.availableRamMb)
        assertFalse(telemetry.graphicsApiAvailable)
        assertFalse(telemetry.batterySaverEnabled)
        assertFalse(telemetry.batterySaverStateKnown)
    }

    @Test
    fun unavailableGlesMetadataDoesNotEnableThreeDimensionalCapability() {
        val telemetry = resolveAndroidServiceTelemetry(
            activityManagerAvailable = true,
            powerManagerAvailable = true,
            totalRamMb = 4096L,
            availableRamMb = 2048L,
            glesVersion = null,
            batterySaverEnabled = false
        )
        assertFalse(telemetry.graphicsApiAvailable)
    }
}
