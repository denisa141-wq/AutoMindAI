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
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Lifecycle-bound Android hardware monitor.
 *
 * Coalesces bursts of power/thermal events so stale snapshots cannot build an
 * unbounded executor queue. Collection runs off the UI thread; callbacks run
 * on the main thread. Compatible with API 26; thermal callbacks require API 29+.
 */
class AndroidRuntimeMonitor(
    context: Context,
    private val onSnapshot: (AndroidHardwareSnapshot) -> Unit
) : AutoCloseable {
    private val appContext = context.applicationContext
    private val powerManager =
        appContext.getSystemService(Context.POWER_SERVICE) as? PowerManager
    private val worker = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "automindai-hardware-monitor").apply { isDaemon = true }
    }
    private val mainHandler = Handler(Looper.getMainLooper())
    private val mainExecutor = Executor { command -> mainHandler.post(command) }
    private val lifecycleLock = Any()
    private val started = AtomicBoolean(false)
    private val closed = AtomicBoolean(false)
    private val refreshPending = AtomicBoolean(false)
    private val refreshScheduled = AtomicBoolean(false)
    private var receiverRegistered = false
    private var thermalListenerRegistered = false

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
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && powerManager != null) {
            PowerManager.OnThermalStatusChangedListener { refresh() }
        } else {
            null
        }

    fun start() {
        synchronized(lifecycleLock) {
            if (closed.get() || started.get()) return
            val filter = IntentFilter().apply {
                addAction(Intent.ACTION_BATTERY_CHANGED)
                addAction(Intent.ACTION_POWER_CONNECTED)
                addAction(Intent.ACTION_POWER_DISCONNECTED)
                addAction(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED)
            }
            try {
                if (Build.VERSION.SDK_INT >= 33) {
                    appContext.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED)
                } else {
                    @Suppress("DEPRECATION")
                    appContext.registerReceiver(receiver, filter)
                }
                receiverRegistered = true
            } catch (_: RuntimeException) {
                // Leave the monitor stopped; callers can retry on a later start.
                return
            }

            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                thermalListener?.let { listener ->
                    thermalListenerRegistered = runCatching {
                        powerManager?.addThermalStatusListener(mainExecutor, listener)
                        true
                    }.getOrDefault(false)
                }
            }
            started.set(true)
        }
        refresh()
    }

    fun refresh() {
        if (closed.get() || !started.get()) return
        refreshPending.set(true)
        scheduleRefresh()
    }

    private fun scheduleRefresh() {
        if (!refreshScheduled.compareAndSet(false, true)) return
        try {
            worker.execute {
                try {
                    while (started.get() && !closed.get() && refreshPending.getAndSet(false)) {
                        val snapshot = runCatching {
                            AndroidHardwareCollector.collect(appContext)
                        }.getOrNull() ?: continue
                        mainHandler.post {
                            if (started.get() && !closed.get()) {
                                runCatching { onSnapshot(snapshot) }
                            }
                        }
                    }
                } finally {
                    refreshScheduled.set(false)
                    // An event may arrive between the final drain check and reset.
                    if (refreshPending.get() && started.get() && !closed.get()) {
                        scheduleRefresh()
                    }
                }
            }
        } catch (_: RejectedExecutionException) {
            refreshScheduled.set(false)
        }
    }

    fun stop() {
        synchronized(lifecycleLock) {
            if (!started.compareAndSet(true, false)) return
            refreshPending.set(false)
            if (receiverRegistered) {
                runCatching { appContext.unregisterReceiver(receiver) }
                receiverRegistered = false
            }
            if (thermalListenerRegistered) {
                thermalListener?.let { listener ->
                    runCatching { powerManager?.removeThermalStatusListener(listener) }
                }
                thermalListenerRegistered = false
            }
        }
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        stop()
        worker.shutdownNow()
    }
}
