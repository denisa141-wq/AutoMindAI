package com.automindai.ai

import android.app.DownloadManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.ComponentName
import android.app.job.JobInfo
import android.app.job.JobParameters
import android.app.job.JobScheduler
import android.app.job.JobService
import android.net.Uri
import android.os.Environment
import android.os.ParcelFileDescriptor
import android.os.StatFs
import java.io.File
import java.io.FileOutputStream
import java.security.MessageDigest
import java.util.concurrent.Executors

/**
 * Pinned, Wi-Fi-only provisioning of the official Qwen3 0.6B GGUF.
 * DownloadManager persists the transfer; installation is staged and verified
 * before the previous model is replaced.
 */
object QwenModelDownload {
    const val PREFS = "qwen_model_download"
    const val KEY_ID = "download_id"
    const val KEY_STATE = "state"
    const val KEY_ERROR = "error"
    const val STATE_IDLE = "idle"
    const val STATE_QUEUED = "queued"
    const val STATE_READY = "ready"
    const val STATE_FAILED = "failed"
    const val STATE_CANCELLED = "cancelled"
    const val MODEL_FILE = "qwen3-0.6b-q8_0.gguf"
    const val EXPECTED_BYTES = 639_446_688L
    const val EXPECTED_SHA256 = "9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031"
    private const val MIN_FREE_BYTES = EXPECTED_BYTES + 128L * 1024L * 1024L
    private const val URL =
        "https://huggingface.co/Qwen/Qwen3-0.6B-GGUF/resolve/23749fefcc72300e3a2ad315e1317431b06b590a/Qwen3-0.6B-Q8_0.gguf?download=true"

    data class Snapshot(
        val state: String,
        val downloadedBytes: Long = 0L,
        val totalBytes: Long = EXPECTED_BYTES,
        val reason: Int = 0
    ) {
        val percent: Int
            get() = if (totalBytes <= 0L) 0 else
                ((downloadedBytes.coerceAtLeast(0L) * 100L) / totalBytes).toInt().coerceIn(0, 100)
    }

    internal fun sha256(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().buffered().use { input ->
            val buffer = ByteArray(1024 * 1024)
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                digest.update(buffer, 0, count)
            }
        }
        return digest.digest().joinToString("") {
            (it.toInt() and 0xff).toString(16).padStart(2, '0')
        }
    }

    fun isInstalled(context: Context): Boolean {
        val model = File(context.filesDir, "models/$MODEL_FILE")
        val identity = File(context.filesDir, "models/$MODEL_FILE.sha256")
        if (!model.isFile || model.length() != EXPECTED_BYTES || !identity.isFile) return false
        return runCatching {
            identity.readText().trim() == EXPECTED_SHA256 && sha256(model) == EXPECTED_SHA256
        }.getOrDefault(false)
    }

    fun snapshot(context: Context): Snapshot {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (isInstalled(context)) return Snapshot(STATE_READY, EXPECTED_BYTES, EXPECTED_BYTES)
        val id = prefs.getLong(KEY_ID, -1L)
        if (id < 0L) return Snapshot(prefs.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE)
        val manager = context.getSystemService(DownloadManager::class.java)
            ?: return Snapshot(STATE_FAILED)
        return try {
            manager.query(DownloadManager.Query().setFilterById(id)).use { cursor ->
                if (!cursor.moveToFirst()) {
                    val saved = prefs.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE
                    Snapshot(if (saved == STATE_QUEUED) STATE_FAILED else saved)
                } else {
                    val status = cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS))
                    val downloaded = cursor.getLong(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_BYTES_DOWNLOADED_SO_FAR))
                    val total = cursor.getLong(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_TOTAL_SIZE_BYTES))
                    val reason = cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_REASON))
                    when (status) {
                        DownloadManager.STATUS_PENDING, DownloadManager.STATUS_RUNNING ->
                            Snapshot(STATE_QUEUED, downloaded, total.takeIf { it > 0L } ?: EXPECTED_BYTES)
                        DownloadManager.STATUS_PAUSED ->
                            Snapshot(STATE_QUEUED, downloaded, total.takeIf { it > 0L } ?: EXPECTED_BYTES, reason)
                        DownloadManager.STATUS_SUCCESSFUL ->
                            Snapshot(prefs.getString(KEY_STATE, STATE_QUEUED) ?: STATE_QUEUED,
                                downloaded, total.takeIf { it > 0L } ?: EXPECTED_BYTES)
                        DownloadManager.STATUS_FAILED -> {
                            prefs.edit().putString(KEY_STATE, STATE_FAILED).putString(KEY_ERROR, "DownloadManager error $reason").apply()
                            Snapshot(STATE_FAILED, downloaded, total, reason)
                        }
                        else -> Snapshot(prefs.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE, downloaded, total, reason)
                    }
                }
            }
        } catch (_: Exception) {
            Snapshot(prefs.getString(KEY_STATE, STATE_FAILED) ?: STATE_FAILED)
        }
    }

    fun enqueue(context: Context): Long {
        check(!isInstalled(context)) { "Локальная модель уже установлена." }
        val current = snapshot(context)
        check(current.state != STATE_QUEUED) { "Загрузка модели уже выполняется." }
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val oldId = prefs.getLong(KEY_ID, -1L)
        val manager = context.getSystemService(DownloadManager::class.java)
            ?: error("Android DownloadManager недоступен.")
        if (oldId >= 0L) runCatching { manager.remove(oldId) }
        val request = DownloadManager.Request(Uri.parse(URL)).apply {
            setTitle("AutoMindAI — локальная модель Qwen")
            setDescription("Загрузка модели Qwen3 0.6B Q8_0 (около 610 МБ)")
            setMimeType("application/octet-stream")
            setAllowedNetworkTypes(DownloadManager.Request.NETWORK_WIFI)
            setAllowedOverRoaming(false)
            setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
            setDestinationInExternalFilesDir(
                context, Environment.DIRECTORY_DOWNLOADS, "qwen3-0.6b-q8_0.gguf"
            )
        }
        val id = manager.enqueue(request)
        prefs.edit().putLong(KEY_ID, id).putString(KEY_STATE, STATE_QUEUED)
            .remove(KEY_ERROR).commit()
        return id
    }

    fun cancel(context: Context): Boolean {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val id = prefs.getLong(KEY_ID, -1L)
        if (id < 0L) return false
        val manager = context.getSystemService(DownloadManager::class.java) ?: return false
        val removed = manager.remove(id) > 0
        if (removed) {
            prefs.edit().putString(KEY_STATE, STATE_CANCELLED).remove(KEY_ERROR).commit()
        }
        return removed
    }

    internal fun complete(context: Context, id: Long) {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (prefs.getLong(KEY_ID, -1L) != id) return
        val manager = context.getSystemService(DownloadManager::class.java) ?: return
        val successful = try {
            manager.query(DownloadManager.Query().setFilterById(id)).use { cursor ->
                cursor.moveToFirst() && cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS)) ==
                    DownloadManager.STATUS_SUCCESSFUL
            }
        } catch (_: Exception) { false }
        if (!successful) {
            prefs.edit().putString(KEY_STATE, STATE_FAILED).putString(KEY_ERROR, "Download did not complete").commit()
            return
        }

        val modelsDir = File(context.filesDir, "models")
        val temp = File(modelsDir, "$MODEL_FILE.part")
        val target = File(modelsDir, MODEL_FILE)
        val backup = File(modelsDir, "$MODEL_FILE.previous")
        try {
            if (!target.exists() && backup.exists()) {
                require(backup.renameTo(target)) { "Cannot restore the previous model after an interrupted install." }
            }
            val stat = StatFs(context.filesDir.absolutePath)
            require(stat.availableBytes >= MIN_FREE_BYTES) { "Недостаточно свободного места для установки модели." }
            if (!modelsDir.exists()) require(modelsDir.mkdirs()) { "Cannot create model directory." }
            temp.delete()
            val digest = MessageDigest.getInstance("SHA-256")
            ParcelFileDescriptor.AutoCloseInputStream(manager.openDownloadedFile(id)).use { input ->
                FileOutputStream(temp).use { output ->
                    val buffer = ByteArray(1024 * 1024)
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        digest.update(buffer, 0, count)
                        output.write(buffer, 0, count)
                    }
                    output.fd.sync()
                }
            }
            require(temp.length() == EXPECTED_BYTES) { "Downloaded model size mismatch." }
            val actualHash = digest.digest().joinToString("") { (it.toInt() and 0xff).toString(16).padStart(2, '0') }
            require(actualHash == EXPECTED_SHA256) { "Downloaded model SHA-256 mismatch." }

            val identity = File(modelsDir, "$MODEL_FILE.sha256")
            val identityTemp = File(modelsDir, "$MODEL_FILE.sha256.part")
            val identityBackup = File(modelsDir, "$MODEL_FILE.sha256.previous")
            backup.delete()
            identityBackup.delete()
            if (target.exists()) require(target.renameTo(backup)) { "Cannot preserve previous model." }
            if (identity.exists()) require(identity.renameTo(identityBackup)) { "Cannot preserve previous model identity." }
            try {
                check(temp.renameTo(target)) { "Cannot atomically install the model." }
                identityTemp.writeText(EXPECTED_SHA256 + "\n")
                FileOutputStream(identityTemp, true).use { it.fd.sync() }
                check(identityTemp.renameTo(identity)) { "Cannot commit model identity marker." }
                backup.delete()
                identityBackup.delete()
            } catch (error: Exception) {
                identityTemp.delete()
                target.delete()
                identity.delete()
                if (backup.exists()) require(backup.renameTo(target)) { "Model rollback failed." }
                if (identityBackup.exists()) require(identityBackup.renameTo(identity)) { "Model identity rollback failed." }
                throw error
            }
            prefs.edit().putString(KEY_STATE, STATE_READY).remove(KEY_ERROR).commit()
        } catch (error: Exception) {
            temp.delete()
            prefs.edit().putString(KEY_STATE, STATE_FAILED)
                .putString(KEY_ERROR, error.message ?: "Model installation failed").commit()
        }
    }
}

/** Schedules durable background installation after DownloadManager completes. */
class QwenModelDownloadReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != DownloadManager.ACTION_DOWNLOAD_COMPLETE) return
        val id = intent.getLongExtra(DownloadManager.EXTRA_DOWNLOAD_ID, -1L)
        if (id < 0L) return
        val expectedId = context.getSharedPreferences(QwenModelDownload.PREFS, Context.MODE_PRIVATE)
            .getLong(QwenModelDownload.KEY_ID, -1L)
        if (id != expectedId) return
        val component = ComponentName(context, QwenModelInstallJobService::class.java)
        val extras = android.os.PersistableBundle().apply { putLong(QwenModelInstallJobService.EXTRA_DOWNLOAD_ID, id) }
        val job = JobInfo.Builder(QwenModelInstallJobService.JOB_ID, component)
            .setRequiredNetworkType(JobInfo.NETWORK_TYPE_NONE)
            .setPersisted(false)
            .setExtras(extras)
            .build()
        val scheduler = context.getSystemService(JobScheduler::class.java)
        val result = scheduler?.schedule(job) ?: JobScheduler.RESULT_FAILURE
        if (result != JobScheduler.RESULT_SUCCESS) {
            context.getSharedPreferences(QwenModelDownload.PREFS, Context.MODE_PRIVATE).edit()
                .putString(QwenModelDownload.KEY_STATE, QwenModelDownload.STATE_FAILED)
                .putString(QwenModelDownload.KEY_ERROR, "Android could not schedule model installation ($result)")
                .commit()
        }
    }
}

/** JobScheduler keeps installation alive across Activity and app-process recreation. */
class QwenModelInstallJobService : JobService() {
    companion object {
        const val JOB_ID = 7301
        const val EXTRA_DOWNLOAD_ID = "download_id"
        private val installer = Executors.newSingleThreadExecutor()
    }

    override fun onStartJob(params: JobParameters): Boolean {
        val id = params.extras.getLong(EXTRA_DOWNLOAD_ID, -1L)
        if (id < 0L) return false
        installer.execute {
            QwenModelDownload.complete(applicationContext, id)
            jobFinished(params, false)
        }
        return true
    }

    override fun onStopJob(params: JobParameters): Boolean = true
}
