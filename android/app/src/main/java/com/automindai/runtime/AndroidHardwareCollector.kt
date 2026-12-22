package com.automindai.runtime

import android.app.ActivityManager
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.os.Build
import android.os.PowerManager

/**
 * Android 8.0/API 26-compatible capability collector.
 *
 * Reports only values exposed by Android. Dedicated VRAM and a validated
 * inference compute backend are intentionally not guessed from GPU presence.
 */

/** Pure fallback policy for nullable Android system services. */
data class AndroidServiceTelemetry(
    val totalRamMb: Long,
    val availableRamMb: Long,
    val graphicsApiAvailable: Boolean,
    val batterySaverEnabled: Boolean,
    val batterySaverStateKnown: Boolean
)

internal fun resolveAndroidServiceTelemetry(
    activityManagerAvailable: Boolean,
    powerManagerAvailable: Boolean,
    totalRamMb: Long,
    availableRamMb: Long,
    glesVersion: Int?,
    batterySaverEnabled: Boolean
): AndroidServiceTelemetry = AndroidServiceTelemetry(
    totalRamMb = if (activityManagerAvailable) totalRamMb.coerceAtLeast(0L) else 0L,
    availableRamMb = if (activityManagerAvailable) availableRamMb.coerceAtLeast(0L) else 0L,
    graphicsApiAvailable = activityManagerAvailable && (glesVersion ?: 0) >= 0x30000,
    batterySaverEnabled = powerManagerAvailable && batterySaverEnabled,
    batterySaverStateKnown = powerManagerAvailable
)

data class AndroidHardwareSnapshot(
    val logicalCpuCores: Int,
    val totalRamMb: Long,
    val availableRamMb: Long,
    val dedicatedGpuMemoryMb: Long,
    val graphicsApiAvailable: Boolean,
    val gpuComputeAvailable: Boolean,
    val batterySaverEnabled: Boolean,
    val batterySaverStateKnown: Boolean,
    val powerStateKnown: Boolean,
    val onBattery: Boolean,
    val thermalState: Int,
    val gpuTemperatureCelsius: Double? = null,
    val storageTemperatureCelsius: Double? = null
)

object AndroidHardwareCollector {
    const val THERMAL_UNKNOWN = 0
    const val THERMAL_NORMAL = 1
    const val THERMAL_WARM = 2
    const val THERMAL_HOT = 3
    const val THERMAL_CRITICAL = 4

    @JvmStatic
    fun collect(context: Context): AndroidHardwareSnapshot {
        val appContext = context.applicationContext
        val activityManager =
            appContext.getSystemService(Context.ACTIVITY_SERVICE) as? ActivityManager
        val powerManager =
            appContext.getSystemService(Context.POWER_SERVICE) as? PowerManager

        val memory = ActivityManager.MemoryInfo()
        if (activityManager != null) {
            activityManager.getMemoryInfo(memory)
        }

        // A missing service or missing device metadata is represented as
        // unknown/conservative telemetry; it must never crash collection.
        val glesVersion = activityManager?.deviceConfigurationInfo?.reqGlEsVersion
        val serviceTelemetry = resolveAndroidServiceTelemetry(
            activityManagerAvailable = activityManager != null,
            powerManagerAvailable = powerManager != null,
            totalRamMb = memory.totalMem / (1024L * 1024L),
            availableRamMb = memory.availMem / (1024L * 1024L),
            glesVersion = glesVersion,
            batterySaverEnabled = powerManager?.isPowerSaveMode ?: false
        )

        val batteryIntent = appContext.registerReceiver(
            null,
            IntentFilter(Intent.ACTION_BATTERY_CHANGED)
        )
        val plugged = batteryIntent?.getIntExtra(BatteryManager.EXTRA_PLUGGED, -1) ?: -1
        val powerStateKnown = batteryIntent != null && plugged >= 0
        val onBattery = powerStateKnown && plugged == 0

        // Thermal APIs were added after Android 8. Guard all references by SDK.
        val thermal = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && powerManager != null) {
            when (powerManager.currentThermalStatus) {
                PowerManager.THERMAL_STATUS_NONE,
                PowerManager.THERMAL_STATUS_LIGHT -> THERMAL_NORMAL
                PowerManager.THERMAL_STATUS_MODERATE -> THERMAL_WARM
                PowerManager.THERMAL_STATUS_SEVERE -> THERMAL_HOT
                PowerManager.THERMAL_STATUS_CRITICAL,
                PowerManager.THERMAL_STATUS_EMERGENCY,
                PowerManager.THERMAL_STATUS_SHUTDOWN -> THERMAL_CRITICAL
                else -> THERMAL_UNKNOWN
            }
        } else {
            THERMAL_UNKNOWN
        }

        val componentTemperatures = AndroidComponentThermalSensors.read()

        return AndroidHardwareSnapshot(
            logicalCpuCores = Runtime.getRuntime().availableProcessors(),
            totalRamMb = serviceTelemetry.totalRamMb,
            availableRamMb = serviceTelemetry.availableRamMb,
            dedicatedGpuMemoryMb = 0L,
            graphicsApiAvailable = serviceTelemetry.graphicsApiAvailable,
            // A GPU's presence does not prove that an inference backend/model
            // is installed and initialized. Keep this false until verified.
            gpuComputeAvailable = false,
            batterySaverEnabled = serviceTelemetry.batterySaverEnabled,
            batterySaverStateKnown = serviceTelemetry.batterySaverStateKnown,
            powerStateKnown = powerStateKnown,
            onBattery = onBattery,
            thermalState = thermal,
            gpuTemperatureCelsius = componentTemperatures.gpuCelsius,
            storageTemperatureCelsius = componentTemperatures.storageCelsius
        )
    }
}
