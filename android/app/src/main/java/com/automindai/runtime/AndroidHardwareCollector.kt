package com.automindai.runtime

import android.app.ActivityManager
import android.content.Context
import android.os.BatteryManager
import android.os.Build
import android.os.PowerManager
import android.content.pm.PackageManager

/**
 * Android 8.0/API 26-compatible capability collector.
 *
 * It reports only values exposed by Android. Dedicated VRAM and a validated
 * inference compute backend are intentionally not guessed from GPU presence.
 */
data class AndroidHardwareSnapshot(
    val logicalCpuCores: Int,
    val totalRamMb: Long,
    val availableRamMb: Long,
    val dedicatedGpuMemoryMb: Long,
    val gpuComputeAvailable: Boolean,
    val batterySaverEnabled: Boolean,
    val onBattery: Boolean,
    val thermalState: Int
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
        val batteryManager =
            appContext.getSystemService(Context.BATTERY_SERVICE) as BatteryManager

        val onBattery = batteryManager.getIntProperty(
            BatteryManager.BATTERY_PROPERTY_STATUS
        ) != android.os.BatteryManager.BATTERY_STATUS_CHARGING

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

        val packageManager = appContext.packageManager
        val hasVulkan = packageManager.hasSystemFeature(
            PackageManager.FEATURE_VULKAN_HARDWARE_LEVEL
        )

        return AndroidHardwareSnapshot(
            logicalCpuCores = Runtime.getRuntime().availableProcessors(),
            totalRamMb = memory.totalMem / (1024L * 1024L),
            availableRamMb = memory.availMem / (1024L * 1024L),
            dedicatedGpuMemoryMb = 0L,
            // Vulkan hardware feature is not proof that a supported inference
            // runtime/model is installed and initialized. Keep this false.
            gpuComputeAvailable = false && hasVulkan,
            batterySaverEnabled = powerManager.isPowerSaveMode,
            onBattery = onBattery,
            thermalState = thermal
        )
    }
}
