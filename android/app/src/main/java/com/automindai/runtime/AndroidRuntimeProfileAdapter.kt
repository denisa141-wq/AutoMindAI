package com.automindai.runtime

/**
 * Android-side representation of the shared C++ HardwareSnapshot contract.
 * Unknown/unsupported measurements use zero, false plus explicit known flags,
 * matching the C++ snapshot's conservative defaults.
 */
data class SharedHardwareSnapshot(
    val logicalCpuCores: Int,
    val totalRamMb: Long,
    val availableRamMb: Long,
    val dedicatedGpuMemoryMb: Long,
    val availableDedicatedGpuMemoryMb: Long,
    val graphicsAdapterAvailable: Boolean,
    val gpuComputeAvailable: Boolean,
    val batterySaverEnabled: Boolean,
    val batterySaverStateKnown: Boolean,
    val onBattery: Boolean,
    val powerStateKnown: Boolean,
    val thermalState: SharedThermalState
)

enum class SharedThermalState { UNKNOWN, NORMAL, WARM, HOT, CRITICAL }
enum class AndroidPerformanceTier { MINIMAL, BALANCED, HIGH }
enum class AndroidAvatarMode { TWO_DIMENSIONAL, THREE_DIMENSIONAL }
enum class AndroidInferenceMode { CLOUD_PREFERRED, HYBRID, LOCAL_PREFERRED }

data class AndroidRuntimeProfile(
    val tier: AndroidPerformanceTier,
    val avatarMode: AndroidAvatarMode,
    val inferenceMode: AndroidInferenceMode,
    val maxParallelTasks: Int,
    val maxLocalModelMemoryMb: Long,
    val allowBackgroundHeavyTasks: Boolean,
    val reduceAnimationRate: Boolean
)

/** Maps Android telemetry into the same field semantics as C++ HardwareSnapshot. */
fun AndroidHardwareSnapshot.toSharedHardwareSnapshot(): SharedHardwareSnapshot =
    SharedHardwareSnapshot(
        logicalCpuCores = logicalCpuCores.coerceAtLeast(0),
        totalRamMb = totalRamMb.coerceAtLeast(0L),
        availableRamMb = availableRamMb.coerceAtLeast(0L),
        dedicatedGpuMemoryMb = dedicatedGpuMemoryMb.coerceAtLeast(0L),
        // Android does not expose a reliable device-wide available VRAM budget.
        availableDedicatedGpuMemoryMb = 0L,
        graphicsAdapterAvailable = graphicsApiAvailable,
        // Never infer compute support from GLES or GPU presence.
        gpuComputeAvailable = false,
        batterySaverEnabled = batterySaverEnabled,
        batterySaverStateKnown = batterySaverStateKnown,
        onBattery = onBattery,
        powerStateKnown = powerStateKnown,
        thermalState = when (thermalState) {
            AndroidHardwareCollector.THERMAL_NORMAL -> SharedThermalState.NORMAL
            AndroidHardwareCollector.THERMAL_WARM -> SharedThermalState.WARM
            AndroidHardwareCollector.THERMAL_HOT -> SharedThermalState.HOT
            AndroidHardwareCollector.THERMAL_CRITICAL -> SharedThermalState.CRITICAL
            else -> SharedThermalState.UNKNOWN
        }
    )

/**
 * Deterministic Android port of select_runtime_profile() in
 * src/runtime/hardware_profile.cpp. Keep thresholds and fail-closed behavior
 * synchronized with that C++ implementation.
 */
fun AndroidHardwareSnapshot.selectAndroidRuntimeProfile(): AndroidRuntimeProfile =
    toSharedHardwareSnapshot().selectSharedRuntimeProfile()

fun SharedHardwareSnapshot.selectSharedRuntimeProfile(): AndroidRuntimeProfile {
    val memoryKnown = totalRamMb > 0L
    // Keep parity with C++: impossible available-RAM readings are treated as
    // constrained telemetry, not as evidence of extra capacity.
    val memoryConstrained = memoryKnown &&
        (totalRamMb < 4096L ||
            availableRamMb < 768L ||
            availableRamMb > totalRamMb)
    val cpuConstrained = logicalCpuCores > 0 && logicalCpuCores < 4
    val thermallyConstrained = thermalState == SharedThermalState.WARM ||
        thermalState == SharedThermalState.HOT ||
        thermalState == SharedThermalState.CRITICAL
    val powerConstrained = batterySaverEnabled || (powerStateKnown && onBattery)
    val backgroundPowerSafe = powerStateKnown && !onBattery &&
        batterySaverStateKnown && !batterySaverEnabled

    val tier = when {
        !memoryKnown || logicalCpuCores == 0 || memoryConstrained ||
            cpuConstrained || thermalState == SharedThermalState.CRITICAL ->
            AndroidPerformanceTier.MINIMAL
        totalRamMb >= 8192L &&
            logicalCpuCores >= 8 &&
            gpuComputeAvailable &&
            dedicatedGpuMemoryMb >= 2048L &&
            availableRamMb >= 2048L &&
            thermalState != SharedThermalState.HOT &&
            thermalState != SharedThermalState.WARM ->
            AndroidPerformanceTier.HIGH
        else -> AndroidPerformanceTier.BALANCED
    }

    var profile = when (tier) {
        AndroidPerformanceTier.MINIMAL -> AndroidRuntimeProfile(
            tier, AndroidAvatarMode.TWO_DIMENSIONAL,
            AndroidInferenceMode.CLOUD_PREFERRED, 1, 0L, false, true
        )
        AndroidPerformanceTier.BALANCED -> {
            // CPU inference is a supported hybrid fallback; GPU compute is not
            // inferred from graphics capability and remains independently gated.
            val localCpuEligible = logicalCpuCores >= 4 &&
                availableRamMb >= 2048L &&
                !thermallyConstrained &&
                !batterySaverEnabled
            AndroidRuntimeProfile(
                tier,
                if (graphicsAdapterAvailable) AndroidAvatarMode.THREE_DIMENSIONAL
                else AndroidAvatarMode.TWO_DIMENSIONAL,
                if (localCpuEligible) AndroidInferenceMode.HYBRID
                else AndroidInferenceMode.CLOUD_PREFERRED,
                2,
                if (localCpuEligible) minOf(1536L, availableRamMb / 3L) else 0L,
                false,
                false
            )
        }
        AndroidPerformanceTier.HIGH -> AndroidRuntimeProfile(
            tier,
            if (graphicsAdapterAvailable) AndroidAvatarMode.THREE_DIMENSIONAL
            else AndroidAvatarMode.TWO_DIMENSIONAL,
            AndroidInferenceMode.LOCAL_PREFERRED,
            (logicalCpuCores / 2).coerceIn(2, 8),
            (availableRamMb / 2L).coerceAtMost(8192L),
            backgroundPowerSafe && !thermallyConstrained,
            powerConstrained || thermallyConstrained
        )
    }

    if (powerConstrained || thermallyConstrained) {
        profile = profile.copy(
            allowBackgroundHeavyTasks = false,
            reduceAnimationRate = true,
            maxParallelTasks = if (tier == AndroidPerformanceTier.HIGH)
                profile.maxParallelTasks.coerceAtMost(2) else profile.maxParallelTasks
        )
    }
    return profile
}
