package com.automindai.ai

import android.app.DownloadManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.database.Cursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import java.io.File
import java.io.FileOutputStream
import java.util.concurrent.Executors

/**
 * Explicit, Wi-Fi-only provisioning of the official Qwen2.5 1.5B Instruct GGUF.
 * DownloadManager owns retries and survives Activity/process recreation.
 */
object QwenModelDownload {
    const val PREFS = "qwen_model_download"
    const val KEY_ID = "download_id"
    const val KEY_STATE = "state"
    const val STATE_QUEUED = "queued"
    const val STATE_READY = "ready"
    const val STATE_FAILED = "failed"
    const val MODEL_FILE = "automindai.gguf"
    private const val URL =
        "https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf?download=true"

    fun isInstalled(context: Context): Boolean =
        File(context.filesDir, "models/$MODEL_FILE").let { it.isFile && it.length() > 700_000_000L }

    fun enqueue(context: Context): Long {
        check(!isInstalled(context)) { "Локальная модель уже установлена." }
        val manager = context.getSystemService(DownloadManager::class.java)
            ?: error("Android DownloadManager недоступен.")
        val request = DownloadManager.Request(Uri.parse(URL)).apply {
            setTitle("AutoMindAI — локальная модель Qwen")
            setDescription("Загрузка модели Qwen2.5 1.5B Instruct (примерно 1,12 ГБ)")
            setMimeType("application/octet-stream")
            setAllowedOverMetered(false)
            setAllowedOverRoaming(false)
            setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
            setDestinationInExternalFilesDir(
                context, android.os.Environment.DIRECTORY_DOWNLOADS, "automindai-qwen2.5-1.5b-q4_k_m.gguf"
            )
        }
        val id = manager.enqueue(request)
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
            .putLong(KEY_ID, id).putString(KEY_STATE, STATE_QUEUED).apply()
        return id
    }

    internal fun complete(context: Context, id: Long) {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (prefs.getLong(KEY_ID, -1L) != id) return
        val manager = context.getSystemService(DownloadManager::class.java) ?: return
        val query = DownloadManager.Query().setFilterById(id)
        manager.query(query).use { cursor ->
            if (!cursor.moveToFirst()) return
            val status = cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS))
            if (status != DownloadManager.STATUS_SUCCESSFUL) {
                prefs.edit().putString(KEY_STATE, STATE_FAILED).apply()
                return
            }
        }

        val modelsDir = File(context.filesDir, "models")
        if (!modelsDir.exists() && !modelsDir.mkdirs()) {
            prefs.edit().putString(KEY_STATE, STATE_FAILED).apply()
            return
        }
        val target = File(modelsDir, MODEL_FILE)
        val temp = File(modelsDir, "$MODEL_FILE.part")
        try {
            ParcelFileDescriptor.AutoCloseInputStream(manager.openDownloadedFile(id)).use { input ->
                FileOutputStream(temp).use { output -> input.copyTo(output) }
            }
            require(temp.length() in 700_000_000L..2_000_000_000L) {
                "Downloaded model size is outside the expected range."
            }
            temp.inputStream().use { input ->
                val magic = ByteArray(4)
                require(input.read(magic) == 4 && magic.contentEquals(byteArrayOf(0x47, 0x47, 0x55, 0x46))) {
                    "Downloaded file is not a GGUF model."
                }
            }
            if (target.exists() && !target.delete()) error("Cannot replace previous model.")
            check(temp.renameTo(target)) { "Cannot atomically install the model." }
            prefs.edit().putString(KEY_STATE, STATE_READY).apply()
        } catch (_: Exception) {
            temp.delete()
            prefs.edit().putString(KEY_STATE, STATE_FAILED).apply()
        }
    }
}

/** Receives only this app's DownloadManager completion and installs into private storage. */
class QwenModelDownloadReceiver : BroadcastReceiver() {
    companion object {
        // A single worker prevents concurrent copies and keeps the receiver's
        // main thread free while a multi-gigabyte model is moved into private storage.
        private val installer = Executors.newSingleThreadExecutor()
    }

    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != DownloadManager.ACTION_DOWNLOAD_COMPLETE) return
        val id = intent.getLongExtra(DownloadManager.EXTRA_DOWNLOAD_ID, -1L)
        if (id < 0L) return

        val pending = goAsync()
        try {
            installer.execute {
                try {
                    QwenModelDownload.complete(context.applicationContext, id)
                } finally {
                    pending.finish()
                }
            }
        } catch (_: Exception) {
            pending.finish()
        }
    }
}
