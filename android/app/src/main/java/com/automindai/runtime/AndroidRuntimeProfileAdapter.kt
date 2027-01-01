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
        thermalState = maxThermalState(
            when (thermalState) {
                AndroidHardwareCollector.THERMAL_NORMAL -> SharedThermalState.NORMAL
                AndroidHardwareCollector.THERMAL_WARM -> SharedThermalState.WARM
                AndroidHardwareCollector.THERMAL_HOT -> SharedThermalState.HOT
                AndroidHardwareCollector.THERMAL_CRITICAL -> SharedThermalState.CRITICAL
                else -> SharedThermalState.UNKNOWN
            },
            componentThermalState(gpuTemperatureCelsius, storageTemperatureCelsius)
        )
    )

/**
 * Android port of the CPU/memory/thermal profile policy in
 * src/runtime/hardware_profile.cpp. OpenGL/GLES is only a hardware signal; 3D mode
 * also requires the APK's bundled MHR/Filament backend. Runtime model readiness
 * is asynchronous and is checked by MainActivity before the 3D surface is shown.
 */
fun AndroidHardwareSnapshot.selectAndroidRuntimeProfile(
    avatar3DAvailable: Boolean = false
): AndroidRuntimeProfile =
    toSharedHardwareSnapshot().selectSharedRuntimeProfile(avatar3DAvailable)

private fun maxThermalState(a: SharedThermalState, b: SharedThermalState): SharedThermalState {
    fun rank(state: SharedThermalState) = when (state) {
        SharedThermalState.UNKNOWN -> -1
        SharedThermalState.NORMAL -> 0
        SharedThermalState.WARM -> 1
        SharedThermalState.HOT -> 2
        SharedThermalState.CRITICAL -> 3
    }
    return if (rank(a) >= rank(b)) a else b
}

private fun componentThermalState(gpuC: Double?, storageC: Double?): SharedThermalState {
    val gpu = when {
        gpuC == null -> SharedThermalState.UNKNOWN
        gpuC >= 90.0 -> SharedThermalState.CRITICAL
        gpuC >= 80.0 -> SharedThermalState.HOT
        gpuC >= 70.0 -> SharedThermalState.WARM
        else -> SharedThermalState.NORMAL
    }
    val storage = when {
        storageC == null -> SharedThermalState.UNKNOWN
        storageC >= 75.0 -> SharedThermalState.CRITICAL
        storageC >= 65.0 -> SharedThermalState.HOT
        storageC >= 55.0 -> SharedThermalState.WARM
        else -> SharedThermalState.NORMAL
    }
    return maxThermalState(gpu, storage)
}

fun SharedHardwareSnapshot.selectSharedRuntimeProfile(
    avatar3DAvailable: Boolean = false
): AndroidRuntimeProfile {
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

    // Keep hybrid CPU inference available on capable phones even when the
    // overall device tier is MINIMAL for unrelated reasons (for example,
    // total RAM below the desktop-oriented 4 GiB tier threshold). Local
    // inference still requires a verified model and passes the stricter
    // AndroidLocalModelPolicy memory admission check at runtime.
    val localCpuEligible = logicalCpuCores >= 4 &&
        availableRamMb in 2880L..totalRamMb &&
        !thermallyConstrained &&
        !batterySaverEnabled &&
        thermalState != SharedThermalState.UNKNOWN

    var profile = when (tier) {
        AndroidPerformanceTier.MINIMAL -> AndroidRuntimeProfile(
            tier, AndroidAvatarMode.TWO_DIMENSIONAL,
            if (localCpuEligible) AndroidInferenceMode.HYBRID else AndroidInferenceMode.CLOUD_PREFERRED,
            1, if (localCpuEligible) minOf(1024L, availableRamMb / 3L) else 0L, false, true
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
                if (graphicsAdapterAvailable && avatar3DAvailable)
                    AndroidAvatarMode.THREE_DIMENSIONAL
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
            if (graphicsAdapterAvailable && avatar3DAvailable)
                AndroidAvatarMode.THREE_DIMENSIONAL
            else AndroidAvatarMode.TWO_DIMENSIONAL,
            AndroidInferenceMode.LOCAL_PREFERRED,
            (logicalCpuCores / 2).coerceIn(2, 8),
            (availableRamMb / 2L).coerceAtMost(8192L),
            backgroundPowerSafe && !thermallyConstrained,
            powerConstrained || thermallyConstrained
        )
    }

    if (powerConstrained || thermallyConstrained) {
        val severeThermal = thermalState == SharedThermalState.HOT ||
            thermalState == SharedThermalState.CRITICAL
        profile = profile.copy(
            allowBackgroundHeavyTasks = false,
            reduceAnimationRate = true,
            maxParallelTasks = when {
                severeThermal -> 1
                tier == AndroidPerformanceTier.HIGH -> profile.maxParallelTasks.coerceAtMost(2)
                else -> profile.maxParallelTasks
            },
            avatarMode = if (severeThermal) AndroidAvatarMode.TWO_DIMENSIONAL
                else profile.avatarMode,
            inferenceMode = if (severeThermal) AndroidInferenceMode.CLOUD_PREFERRED
                else profile.inferenceMode,
            maxLocalModelMemoryMb = if (severeThermal) 0L
                else profile.maxLocalModelMemoryMb
        )
    }
    return profile
}
