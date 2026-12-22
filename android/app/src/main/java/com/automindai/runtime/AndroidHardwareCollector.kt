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
            appContext.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
        val memory = ActivityManager.MemoryInfo()
        activityManager.getMemoryInfo(memory)

        val powerManager =
            appContext.getSystemService(Context.POWER_SERVICE) as PowerManager
        val batteryIntent = appContext.registerReceiver(
            null,
            IntentFilter(Intent.ACTION_BATTERY_CHANGED)
        )
        val plugged = batteryIntent?.getIntExtra(BatteryManager.EXTRA_PLUGGED, -1) ?: -1
        val powerStateKnown = batteryIntent != null && plugged >= 0
        val onBattery = powerStateKnown && plugged == 0

        // Android's device configuration reports the maximum supported GLES.
        // Quick 3D rendering is enabled only when GLES 3.0+ is advertised.
        val graphicsApiAvailable =
            activityManager.deviceConfigurationInfo.reqGlEsVersion >= 0x30000

        // Thermal APIs were added after Android 8. Guard all references by SDK.
        val thermal = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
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
            totalRamMb = memory.totalMem / (1024L * 1024L),
            availableRamMb = memory.availMem / (1024L * 1024L),
            dedicatedGpuMemoryMb = 0L,
            graphicsApiAvailable = graphicsApiAvailable,
            // A GPU's presence does not prove that an inference backend/model
            // is installed and initialized. Keep this false until verified.
            gpuComputeAvailable = false,
            batterySaverEnabled = powerManager.isPowerSaveMode,
            batterySaverStateKnown = true,
            powerStateKnown = powerStateKnown,
            onBattery = onBattery,
            thermalState = thermal,
            gpuTemperatureCelsius = componentTemperatures.gpuCelsius,
            storageTemperatureCelsius = componentTemperatures.storageCelsius
        )
    }
}
