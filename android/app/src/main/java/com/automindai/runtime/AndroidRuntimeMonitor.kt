package com.automindai.runtime

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import java.util.concurrent.Executor
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Lifecycle-bound Android hardware monitor.
 *
 * Re-collects capabilities after power/battery changes and thermal callbacks.
 * Collection runs off the main thread; consumers are notified on the main thread.
 * Compatible with API 26; thermal callbacks are enabled only on API 29+.
 */
class AndroidRuntimeMonitor(
    context: Context,
    private val onSnapshot: (AndroidHardwareSnapshot) -> Unit
) : AutoCloseable {
    private val appContext = context.applicationContext
    private val powerManager =
        appContext.getSystemService(Context.POWER_SERVICE) as PowerManager
    private val worker = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "automindai-hardware-monitor").apply { isDaemon = true }
    }
    private val mainHandler = Handler(Looper.getMainLooper())
    private val mainExecutor = Executor { command -> mainHandler.post(command) }
    private val started = AtomicBoolean(false)
    private val closed = AtomicBoolean(false)

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            when (intent?.action) {
                Intent.ACTION_BATTERY_CHANGED,
                Intent.ACTION_POWER_CONNECTED,
                Intent.ACTION_POWER_DISCONNECTED,
                PowerManager.ACTION_POWER_SAVE_MODE_CHANGED -> refresh()
            }
        }
    }

    private val thermalListener =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            PowerManager.OnThermalStatusChangedListener { refresh() }
        } else {
            null
        }

    fun start() {
        if (closed.get() || !started.compareAndSet(false, true)) return
        val filter = IntentFilter().apply {
            addAction(Intent.ACTION_BATTERY_CHANGED)
            addAction(Intent.ACTION_POWER_CONNECTED)
            addAction(Intent.ACTION_POWER_DISCONNECTED)
            addAction(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED)
        }
        if (Build.VERSION.SDK_INT >= 33) {
            appContext.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED)
        } else {
            @Suppress("DEPRECATION")
            appContext.registerReceiver(receiver, filter)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            thermalListener?.let { powerManager.addThermalStatusListener(mainExecutor, it) }
        }
        refresh()
    }

    fun refresh() {
        if (closed.get() || !started.get()) return
        runCatching {
            worker.execute {
                val snapshot = runCatching {
                    AndroidHardwareCollector.collect(appContext)
                }.getOrNull() ?: return@execute
                mainHandler.post {
                    if (started.get() && !closed.get()) onSnapshot(snapshot)
                }
            }
        }
    }

    fun stop() {
        if (!started.compareAndSet(true, false)) return
        runCatching { appContext.unregisterReceiver(receiver) }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            thermalListener?.let { runCatching { powerManager.removeThermalStatusListener(it) } }
        }
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        stop()
        worker.shutdownNow()
    }
}
