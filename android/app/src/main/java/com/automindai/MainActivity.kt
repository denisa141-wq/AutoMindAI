package com.automindai

import android.app.Activity
import android.os.Bundle
import android.widget.TextView
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.selectAndroidRuntimeProfile
import com.automindai.runtime.toTelemetryJson

class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val hardware = AndroidHardwareCollector.collect(this)
        val profile = hardware.selectAndroidRuntimeProfile()
        val report = buildString {
            appendLine("AutoMindAI — Android runtime profile")
            appendLine()
            appendLine("Android API: ${android.os.Build.VERSION.SDK_INT}")
            appendLine("CPU cores: ${hardware.logicalCpuCores}")
            appendLine("RAM total: ${hardware.totalRamMb} MB")
            appendLine("RAM available: ${hardware.availableRamMb} MB")
            appendLine("Battery saver: ${hardware.batterySaverEnabled}")
            appendLine("Power source known: ${hardware.powerStateKnown}")
            appendLine("On battery: ${hardware.onBattery}")
            appendLine("Thermal state: ${hardware.thermalState}")
            appendLine("GPU inference: not yet validated")
            appendLine()
            appendLine("Shared policy adapter:")
            appendLine("Performance tier: ${profile.tier}")
            appendLine("Avatar mode: ${profile.avatarMode}")
            appendLine("Inference mode: ${profile.inferenceMode}")
            appendLine("Parallel task limit: ${profile.maxParallelTasks}")
            appendLine("Local model memory budget: ${profile.maxLocalModelMemoryMb} MB")
            appendLine("Heavy background tasks: ${profile.allowBackgroundHeavyTasks}")
            appendLine("Reduce animation: ${profile.reduceAnimationRate}")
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
