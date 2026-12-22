package com.automindai.runtime

import java.io.File

/**
 * Best-effort component temperature reader for Android/Linux sysfs.
 * Android vendors frequently restrict these nodes; unavailable readings stay null.
 */
data class ComponentThermalReadings(
    val gpuCelsius: Double? = null,
    val storageCelsius: Double? = null
)

object AndroidComponentThermalSensors {
    private val gpuTokens = listOf("gpu", "kgsl", "gpuss", "graphics")
    private val storageTokens = listOf("ufs", "emmc", "mmc", "nvme", "storage", "flash")

    @JvmStatic
    fun read(): ComponentThermalReadings {
        var gpu: Double? = null
        var storage: Double? = null

        fun accept(label: String, value: Double?) {
            if (value == null) return
            val normalized = label.lowercase()
            if (gpuTokens.any(normalized::contains)) {
                gpu = maxOfNullable(gpu, value)
            }
            if (storageTokens.any(normalized::contains)) {
                storage = maxOfNullable(storage, value)
            }
        }

        val thermalRoot = File("/sys/class/thermal")
        thermalRoot.listFiles()
            ?.asSequence()
            ?.filter { it.name.startsWith("thermal_zone") }
            ?.take(128)
            ?.forEach { zone ->
                val label = runCatching { File(zone, "type").readText().trim() }.getOrNull()
                    ?: zone.name
                val value = readMilliCelsius(File(zone, "temp"))
                accept(label, value)
            }

        // Enumerate only direct hwmonN entries. Recursive walkTopDown() can
        // follow sysfs symlink trees and scan unrelated devices on vendor kernels.
        // Bound both the number of controllers and files inspected per controller.
        File("/sys/class/hwmon").listFiles()
            ?.asSequence()
            ?.filter { it.name.matches(Regex("hwmon[0-9]+")) }
            ?.take(32)
            ?.forEach { hwmon ->
            val deviceName = runCatching { File(hwmon, "name").readText().trim() }
                .getOrNull().orEmpty()
            hwmon.listFiles()
                ?.filter { it.name.matches(Regex("temp[0-9]+_input")) }
                ?.take(16)
                ?.forEach { input ->
                    val index = input.name.removePrefix("temp").removeSuffix("_input")
                    val label = runCatching {
                        File(hwmon, "temp${index}_label").readText().trim()
                    }.getOrNull().orEmpty()
                    accept("$deviceName $label ${hwmon.path}", readMilliCelsius(input))
                }
        }
        return ComponentThermalReadings(gpu, storage)
    }

    /** Linux thermal/hwmon sysfs reports millidegrees Celsius. */
    @JvmStatic
    fun parseMilliCelsius(raw: String): Double? {
        val milli = raw.trim().toLongOrNull() ?: return null
        val celsius = milli / 1000.0
        return celsius.takeIf { it in -20.0..150.0 }
    }

    private fun readMilliCelsius(file: File): Double? =
        runCatching { parseMilliCelsius(file.readText()) }.getOrNull()

    private fun maxOfNullable(current: Double?, next: Double): Double =
        if (current == null) next else maxOf(current, next)
}
