package com.automindai.runtime

/**
 * Stable, versioned JSON contract for Android hardware telemetry.
 *
 * Unknown measurements are emitted as JSON null, never as fabricated zeroes.
 * GPU compute remains explicitly false until an inference backend is validated.
 */
fun AndroidHardwareSnapshot.toTelemetryJson(
    collectedAtEpochMs: Long = System.currentTimeMillis()
): String {
    fun nullableLong(value: Long): String = if (value > 0L) value.toString() else "null"
    fun nullableInt(value: Int): String = if (value > 0) value.toString() else "null"
    fun nullableBoolean(known: Boolean, value: Boolean): String =
        if (known) value.toString() else "null"
    fun nullableTemperature(value: Double?): String =
        value?.takeIf { it.isFinite() && it in -20.0..150.0 }
            ?.let { String.format(java.util.Locale.US, "%.1f", it) } ?: "null"

    val thermal = when (thermalState) {
        AndroidHardwareCollector.THERMAL_NORMAL -> "\"normal\""
        AndroidHardwareCollector.THERMAL_WARM -> "\"warm\""
        AndroidHardwareCollector.THERMAL_HOT -> "\"hot\""
        AndroidHardwareCollector.THERMAL_CRITICAL -> "\"critical\""
        else -> "null"
    }

    return buildString {
        append('{')
        append("\"schema_version\":1,")
        append("\"platform\":\"android\",")
        append("\"collected_at_epoch_ms\":")
        append(collectedAtEpochMs.coerceAtLeast(0L))
        append(",\"hardware\":{")
        append("\"logical_cpu_cores\":")
        append(nullableInt(logicalCpuCores))
        append(",\"total_ram_mb\":")
        append(nullableLong(totalRamMb))
        append(",\"available_ram_mb\":")
        append(nullableLong(availableRamMb))
        append(",\"dedicated_gpu_memory_mb\":")
        append(nullableLong(dedicatedGpuMemoryMb))
        append(",\"graphics_api_available\":")
        append(graphicsApiAvailable)
        append(",\"gpu_compute_available\":")
        append(gpuComputeAvailable)
        append(",\"battery_saver_enabled\":")
        append(nullableBoolean(batterySaverStateKnown, batterySaverEnabled))
        append(",\"on_battery\":")
        append(nullableBoolean(powerStateKnown, onBattery))
        append(",\"thermal_state\":")
        append(thermal)
        append(",\"gpu_temperature_celsius\":")
        append(nullableTemperature(gpuTemperatureCelsius))
        append(",\"storage_temperature_celsius\":")
        append(nullableTemperature(storageTemperatureCelsius))
        append("}}")
    }
}
