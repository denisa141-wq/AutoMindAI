package com.automindai

import android.app.Activity
import android.os.Bundle
import android.widget.TextView
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.toTelemetryJson

class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val hardware = AndroidHardwareCollector.collect(this)
        val report = buildString {
            appendLine("AutoMindAI — Android hardware profile")
            appendLine()
            appendLine("Android API: ${android.os.Build.VERSION.SDK_INT}")
            appendLine("CPU cores: ${hardware.logicalCpuCores}")
            appendLine("RAM total: ${hardware.totalRamMb} MB")
            appendLine("RAM available: ${hardware.availableRamMb} MB")
            appendLine("Battery saver: ${hardware.batterySaverEnabled}")
            appendLine("Battery saver state known: ${hardware.batterySaverStateKnown}")
            appendLine("Power source known: ${hardware.powerStateKnown}")
            appendLine("On battery: ${hardware.onBattery}")
            appendLine("Thermal state: ${hardware.thermalState}")
            appendLine("GPU inference: not yet validated")
            appendLine()
            appendLine("Versioned telemetry payload:")
            append(hardware.toTelemetryJson())
        }

        val view = TextView(this).apply {
            text = report
            textSize = 14f
            setPadding(32, 48, 32, 32)
        }
        setContentView(view)
    }
}
