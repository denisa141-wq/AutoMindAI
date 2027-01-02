package com.automindai.ai

import androidx.core.net.toUri
import androidx.core.content.edit
import android.annotation.SuppressLint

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
// Synchronous commits persist download and install state before jobs can finish or the process exits.
@SuppressLint("ApplySharedPref")
object QwenModelDownload {
    const val PREFS = "qwen_model_download"
    const val KEY_ID = "download_id"
    const val KEY_STATE = "state"
    const val KEY_ERROR = "error"
    const val STATE_IDLE = "idle"
    const val STATE_QUEUED = "queued"
    const val STATE_INSTALLING = "installing"
    const val STATE_READY = "ready"
    const val STATE_FAILED = "failed"
    const val STATE_CANCELLED = "cancelled"
    const val STATE_NOT_BUNDLED = "not_bundled"
    const val MODEL_FILE = "qwen3-0.6b-q8_0.gguf"
    const val EXPECTED_BYTES = 639_446_688L
    private const val KEY_VERIFIED_LENGTH = "verified_model_length"
    private const val KEY_VERIFIED_MODIFIED = "verified_model_modified"
    private const val KEY_VERIFIED_HASH = "verified_model_hash"
    const val EXPECTED_SHA256 = "9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031"
    private const val INSTALL_RESERVE_BYTES = 128L * 1024L * 1024L
    private const val MIN_FREE_BYTES_FOR_INSTALL = EXPECTED_BYTES + INSTALL_RESERVE_BYTES
    // DownloadManager keeps the downloaded GGUF while the verified installer
    // stages a second copy in app-private storage. Reserve both copies plus headroom.
    const val MIN_FREE_BYTES_FOR_DOWNLOAD = EXPECTED_BYTES * 2L + INSTALL_RESERVE_BYTES

    internal fun hasEnoughFreeBytesToDownload(availableBytes: Long): Boolean =
        availableBytes >= MIN_FREE_BYTES_FOR_DOWNLOAD

    /**
     * A validation/debug APK may intentionally omit the 639 MiB model asset.
     * In that case the user can download the same pinned model on demand; the
     * missing optional asset must not be reported as a failed installation.
     */
    internal fun shouldInstallBundledAsset(installed: Boolean, bundledAssetAvailable: Boolean): Boolean =
        !installed && bundledAssetAvailable

    fun hasBundledAsset(context: Context): Boolean = runCatching {
        context.assets.open("models/$MODEL_FILE").use { true }
    }.getOrDefault(false)

    internal fun shouldMarkBundledAssetMissing(
        state: String,
        error: String?,
        hasDownloadId: Boolean
    ): Boolean = state == STATE_IDLE || state == STATE_NOT_BUNDLED ||
        (state == STATE_INSTALLING && !hasDownloadId) ||
        (state == STATE_FAILED && !hasDownloadId && error?.startsWith("Bundled model installation failed:") == true)

    fun markBundledAssetMissing(context: Context) {
        val preferences = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val current = preferences.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE
        val error = preferences.getString(KEY_ERROR, null)
        val hasDownloadId = preferences.getLong(KEY_ID, -1L) >= 0L
        if (shouldMarkBundledAssetMissing(current, error, hasDownloadId)) {
            preferences.edit(commit = true) {
                putString(KEY_STATE, STATE_NOT_BUNDLED)
                remove(KEY_ERROR)
            }
        }
    }

    internal fun stateAfterMissingInstalledModel(savedState: String, installed: Boolean): String =
        when {
            installed -> STATE_READY
            savedState == STATE_READY -> STATE_FAILED
            else -> savedState
        }
    private const val URL =
        "https://huggingface.co/Qwen/Qwen3-0.6B-GGUF/resolve/23749fefcc72300e3a2ad315e1317431b06b590a/Qwen3-0.6B-Q8_0.gguf?download=true"

    /** Resolve cached transfer state without treating a completed download as model proof. */
    internal fun stateAfterSuccessfulTransfer(savedState: String, installed: Boolean): String =
        when {
            installed -> STATE_READY
            savedState == STATE_READY -> STATE_FAILED
            else -> savedState
        }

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

    /** Full content verification for the pinned model; never trust metadata as proof. */
    internal fun hasPinnedIntegrity(file: File): Boolean =
        file.isFile && file.canRead() && file.length() == EXPECTED_BYTES &&
            runCatching { sha256(file) == EXPECTED_SHA256 }.getOrDefault(false)

    /** Testable digest/size primitive used by the pinned-model verifier. */
    internal fun matchesIntegrity(file: File, expectedBytes: Long, expectedSha256: String): Boolean =
        file.isFile && file.canRead() && file.length() == expectedBytes &&
            runCatching { sha256(file) == expectedSha256 }.getOrDefault(false)

    /**
     * Installs the model shipped inside the APK. Call from a worker thread:
     * copying and hashing the 610 MiB asset is intentionally not done on UI.
     * The same pinned length and SHA-256 gate used by network provisioning applies.
     */
    @Synchronized
    fun installBundledAsset(context: Context): Boolean {
        if (!hasBundledAsset(context)) {
            markBundledAssetMissing(context)
            return false
        }
        val dir = File(context.filesDir, "models")
        if (!dir.exists() && !dir.mkdirs()) {
            context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit(commit = true) {
                putString(KEY_STATE, STATE_FAILED)
                putString(KEY_ERROR, "Не удалось создать каталог для локальной модели Qwen3.")
            }
            return false
        }
        val target = File(dir, MODEL_FILE)
        val temp = File(dir, "$MODEL_FILE.bundled.part")
        val identity = File(dir, "$MODEL_FILE.sha256")
        val identityTemp = File(dir, "$MODEL_FILE.sha256.part")
        val backup = File(dir, "$MODEL_FILE.previous")
        val identityBackup = File(dir, "$MODEL_FILE.sha256.previous")

        return try {
            // Recover an interrupted model/identity pair before checking installation.
            // These backup names match the DownloadManager installer and recovery helper.
            recoverInstallState(dir)
            if (isInstalled(context)) return true
            context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit(commit = true) {
                putString(KEY_STATE, STATE_INSTALLING)
                remove(KEY_ERROR)
            }

            val availableBytes = StatFs(dir.absolutePath).availableBytes
            require(availableBytes >= MIN_FREE_BYTES_FOR_INSTALL) {
                "Для установки встроенной модели Qwen3 требуется не менее 740 МиБ свободного места."
            }

            val digest = MessageDigest.getInstance("SHA-256")
            var copied = 0L
            context.assets.open("models/$MODEL_FILE").use { input ->
                FileOutputStream(temp).use { output ->
                    val buffer = ByteArray(1024 * 1024)
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        copied += count
                        require(copied <= EXPECTED_BYTES) { "Bundled Qwen model is larger than expected." }
                        digest.update(buffer, 0, count)
                        output.write(buffer, 0, count)
                    }
                    output.fd.sync()
                }
            }
            val hash = digest.digest().joinToString("") {
                (it.toInt() and 0xff).toString(16).padStart(2, '0')
            }
            require(copied == EXPECTED_BYTES && hash == EXPECTED_SHA256) {
                "Bundled Qwen model failed size or SHA-256 verification."
            }

            var targetBackedUp = false
            var identityBackedUp = false
            var newTargetInstalled = false
            var newIdentityInstalled = false
            try {
                if (target.exists()) {
                    backup.delete()
                    check(target.renameTo(backup)) { "Cannot preserve existing Qwen model." }
                    targetBackedUp = true
                }
                if (identity.exists()) {
                    identityBackup.delete()
                    check(identity.renameTo(identityBackup)) { "Cannot preserve existing Qwen model identity." }
                    identityBackedUp = true
                }
                check(temp.renameTo(target)) { "Cannot install bundled Qwen model." }
                newTargetInstalled = true

                FileOutputStream(identityTemp).use { output ->
                    output.write((EXPECTED_SHA256 + "\n").toByteArray(Charsets.UTF_8))
                    output.fd.sync()
                }
                check(identityTemp.renameTo(identity)) { "Cannot commit bundled model identity." }
                newIdentityInstalled = true
                check(target.length() == EXPECTED_BYTES && sha256(target) == EXPECTED_SHA256) {
                    "Committed bundled model failed integrity verification."
                }
                val preferences = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                val previousDownloadId = preferences.getLong(KEY_ID, -1L)
                val committed = preferences.edit()
                    .putLong(KEY_VERIFIED_LENGTH, target.length())
                    .putLong(KEY_VERIFIED_MODIFIED, target.lastModified())
                    .putString(KEY_VERIFIED_HASH, EXPECTED_SHA256)
                    .putString(KEY_STATE, STATE_READY)
                    .remove(KEY_ID)
                    .remove(KEY_ERROR)
                    .commit()
                check(committed) { "Cannot persist verified bundled model state." }

                // A pending/completed DownloadManager transfer is obsolete now.
                // Removing its ID first makes any already scheduled install job a no-op.
                if (previousDownloadId >= 0L) {
                    runCatching {
                        context.getSystemService(DownloadManager::class.java)?.remove(previousDownloadId)
                    }
                }
                backup.delete()
                identityBackup.delete()
                true
            } catch (error: Exception) {
                identityTemp.delete()
                if (newIdentityInstalled) identity.delete()
                if (newTargetInstalled) target.delete()
                if (identityBackedUp && identityBackup.exists()) {
                    check(identityBackup.renameTo(identity)) { "Cannot restore previous model identity." }
                }
                if (targetBackedUp && backup.exists()) {
                    check(backup.renameTo(target)) { "Cannot restore previous model." }
                }
                throw error
            }
        } catch (error: Exception) {
            temp.delete()
            identityTemp.delete()
            context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit(commit = true) {
                putString(KEY_STATE, STATE_FAILED)
                putString(KEY_ERROR, "Bundled model installation failed: ${error.message}")
            }
            false
        }
    }

    /** Fast metadata-only check; full hashing must run on a worker thread. */
    fun isInstalled(context: Context): Boolean {
        val model = File(context.filesDir, "models/$MODEL_FILE")
        val identity = File(context.filesDir, "models/$MODEL_FILE.sha256")
        if (!model.isFile || model.length() != EXPECTED_BYTES || !identity.isFile) return false
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        return runCatching {
            identity.readText().trim() == EXPECTED_SHA256 &&
                prefs.getLong(KEY_VERIFIED_LENGTH, -1L) == model.length() &&
                prefs.getLong(KEY_VERIFIED_MODIFIED, -1L) == model.lastModified() &&
                prefs.getString(KEY_VERIFIED_HASH, null) == EXPECTED_SHA256
        }.getOrDefault(false)
    }

    /** Performs full integrity verification. Must be called off the main thread. */
    fun verifyInstalled(context: Context): Boolean {
        val dir = File(context.filesDir, "models")
        recoverInstallState(dir)
        val model = File(dir, MODEL_FILE)
        val identity = File(dir, "$MODEL_FILE.sha256")
        val valid = identity.isFile && runCatching {
            identity.readText().trim() == EXPECTED_SHA256 && hasPinnedIntegrity(model)
        }.getOrDefault(false)
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit(commit = true) {
        if (valid) {
            putLong(KEY_VERIFIED_LENGTH, model.length())
                .putLong(KEY_VERIFIED_MODIFIED, model.lastModified())
                .putString(KEY_VERIFIED_HASH, EXPECTED_SHA256)
                .putString(KEY_STATE, STATE_READY)
                .remove(KEY_ERROR)
        } else {
            // Do not leave a stale READY state after a failed full digest check.
            // Otherwise a completed DownloadManager row can make snapshot() report
            // an installed model even though the current file failed verification.
            remove(KEY_VERIFIED_LENGTH)
                .remove(KEY_VERIFIED_MODIFIED)
                .remove(KEY_VERIFIED_HASH)
                .putString(KEY_STATE, STATE_FAILED)
                .putString(KEY_ERROR, "Установленная модель не прошла проверку SHA-256. Повторите загрузку.")
        }
        }
        return valid
    }

    /** Recovers model and identity as one installation pair after process interruption. */
    internal fun recoverInstallState(dir: File) {
        val target = File(dir, MODEL_FILE)
        val identity = File(dir, "$MODEL_FILE.sha256")
        val backup = File(dir, "$MODEL_FILE.previous")
        val identityBackup = File(dir, "$MODEL_FILE.sha256.previous")
        val committed = target.isFile && target.length() == EXPECTED_BYTES && identity.isFile && runCatching {
            identity.readText().trim() == EXPECTED_SHA256 && sha256(target) == EXPECTED_SHA256
        }.getOrDefault(false)
        if (committed) { backup.delete(); identityBackup.delete(); return }
        if (backup.exists()) {
            if (target.exists()) target.delete()
            check(backup.renameTo(target)) { "Cannot restore previous model after interrupted installation." }
        }
        if (identityBackup.exists()) {
            if (identity.exists()) identity.delete()
            check(identityBackup.renameTo(identity)) { "Cannot restore previous model identity after interrupted installation." }
        }
    }

    fun snapshot(context: Context): Snapshot {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (isInstalled(context)) return Snapshot(STATE_READY, EXPECTED_BYTES, EXPECTED_BYTES)
        val id = prefs.getLong(KEY_ID, -1L)
        if (id < 0L) {
            val savedState = prefs.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE
            val effectiveState = stateAfterMissingInstalledModel(savedState, installed = false)
            if (effectiveState != savedState) {
                prefs.edit(commit = true) {
                    putString(KEY_STATE, effectiveState)
                    putString(KEY_ERROR, "Установленная модель отсутствует или не прошла проверку. Загрузите Qwen3 повторно.")
                }
            }
            return Snapshot(effectiveState)
        }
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
                        DownloadManager.STATUS_SUCCESSFUL -> {
                            val savedState = prefs.getString(KEY_STATE, STATE_QUEUED) ?: STATE_QUEUED
                            // A completed transfer is not proof that the installed
                            // model still exists or passed integrity verification.
                            val effectiveState = stateAfterSuccessfulTransfer(savedState, installed = isInstalled(context))
                            Snapshot(effectiveState, downloaded,
                                total.takeIf { it > 0L } ?: EXPECTED_BYTES)
                        }
                        DownloadManager.STATUS_FAILED -> {
                            prefs.edit {
                                putString(KEY_STATE, STATE_FAILED)
                                putString(KEY_ERROR, "DownloadManager error $reason")
                            }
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

    /** Pure decision policy for recovery of DownloadManager-completed transfers. */
    internal fun shouldResumeCompletedTransfer(
        savedState: String,
        installed: Boolean,
        transferCompleted: Boolean,
        retryFailed: Boolean = false
    ): Boolean = !installed && transferCompleted && when (savedState) {
        STATE_QUEUED, STATE_INSTALLING -> true
        STATE_FAILED -> retryFailed
        else -> false
    }

    /** True when a completed source file is still retained by DownloadManager. */
    fun hasCompletedTransfer(context: Context): Boolean {
        if (isInstalled(context)) return false
        val id = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getLong(KEY_ID, -1L)
        if (id < 0L) return false
        val manager = context.getSystemService(DownloadManager::class.java) ?: return false
        return runCatching {
            manager.query(DownloadManager.Query().setFilterById(id)).use { cursor ->
                cursor.moveToFirst() &&
                    cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS)) ==
                    DownloadManager.STATUS_SUCCESSFUL
            }
        }.getOrDefault(false)
    }

    /**
     * Recovers a finished transfer if Android missed its completion broadcast
     * or its installer job. Runs only from a worker thread because it copies and
     * hashes the 609 MiB GGUF. A failed install retains the source transfer so
     * the user can retry installation without downloading the model again.
     */
    @Synchronized
    fun resumeCompletedTransfer(context: Context, retryFailed: Boolean = false): Boolean {
        if (isInstalled(context)) return true
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val id = prefs.getLong(KEY_ID, -1L)
        if (id < 0L) return false
        val manager = context.getSystemService(DownloadManager::class.java) ?: return false
        val completed = runCatching {
            manager.query(DownloadManager.Query().setFilterById(id)).use { cursor ->
                cursor.moveToFirst() &&
                    cursor.getInt(cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS)) ==
                    DownloadManager.STATUS_SUCCESSFUL
            }
        }.getOrDefault(false)
        val savedState = prefs.getString(KEY_STATE, STATE_IDLE) ?: STATE_IDLE
        if (!shouldResumeCompletedTransfer(savedState, false, completed, retryFailed)) return false
        complete(context, id)
        return isInstalled(context)
    }

    fun enqueue(context: Context): Long {
        check(!isInstalled(context)) { "Локальная модель уже установлена." }
        val current = snapshot(context)
        check(current.state != STATE_QUEUED) { "Загрузка модели уже выполняется." }
        val availableBytes = StatFs(context.filesDir.absolutePath).availableBytes
        check(hasEnoughFreeBytesToDownload(availableBytes)) {
            "Для загрузки и безопасной установки Qwen3 требуется около 1,4 ГБ свободного места."
        }
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val oldId = prefs.getLong(KEY_ID, -1L)
        val manager = context.getSystemService(DownloadManager::class.java)
            ?: error("Android DownloadManager недоступен.")
        if (oldId >= 0L) runCatching { manager.remove(oldId) }
        val request = DownloadManager.Request(URL.toUri()).apply {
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
        prefs.edit(commit = true) {
            putLong(KEY_ID, id)
            putString(KEY_STATE, STATE_QUEUED)
            remove(KEY_ERROR)
        }
        return id
    }

    fun cancel(context: Context): Boolean {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val id = prefs.getLong(KEY_ID, -1L)
        if (id < 0L) return false
        val manager = context.getSystemService(DownloadManager::class.java) ?: return false
        val removed = manager.remove(id) > 0
        if (removed) {
            prefs.edit(commit = true) {
                putString(KEY_STATE, STATE_CANCELLED)
                remove(KEY_ERROR)
            }
        }
        return removed
    }

    @Synchronized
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
            prefs.edit(commit = true) {
                putString(KEY_STATE, STATE_FAILED)
                putString(KEY_ERROR, "Download did not complete")
            }
            return
        }

        prefs.edit(commit = true) {
            putString(KEY_STATE, STATE_INSTALLING)
            remove(KEY_ERROR)
        }
        val modelsDir = File(context.filesDir, "models")
        val temp = File(modelsDir, "$MODEL_FILE.part")
        val target = File(modelsDir, MODEL_FILE)
        val backup = File(modelsDir, "$MODEL_FILE.previous")
        try {
            recoverInstallState(modelsDir)
            val stat = StatFs(context.filesDir.absolutePath)
            require(stat.availableBytes >= MIN_FREE_BYTES_FOR_INSTALL) {
                "Недостаточно свободного места для установки модели после загрузки."
            }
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
            var targetBackedUp = false
            var identityBackedUp = false
            var newTargetInstalled = false
            var newIdentityInstalled = false
            try {
                if (target.exists()) { check(target.renameTo(backup)) { "Cannot preserve previous model." }; targetBackedUp = true }
                if (identity.exists()) { check(identity.renameTo(identityBackup)) { "Cannot preserve previous model identity." }; identityBackedUp = true }
                check(temp.renameTo(target)) { "Cannot atomically install the model." }
                newTargetInstalled = true
                identityTemp.writeText(EXPECTED_SHA256 + "\n")
                FileOutputStream(identityTemp, true).use { it.fd.sync() }
                check(identityTemp.renameTo(identity)) { "Cannot commit model identity marker." }
                newIdentityInstalled = true
                check(target.length() == EXPECTED_BYTES && sha256(target) == EXPECTED_SHA256) { "Committed model failed integrity verification." }
                backup.delete(); identityBackup.delete()
            } catch (error: Exception) {
                identityTemp.delete()
                if (newIdentityInstalled) identity.delete()
                if (newTargetInstalled) target.delete()
                if (identityBackedUp && identityBackup.exists()) check(identityBackup.renameTo(identity)) { "Model identity rollback failed." }
                if (targetBackedUp && backup.exists()) check(backup.renameTo(target)) { "Model rollback failed." }
                throw error
            }
            prefs.edit(commit = true) {
                putLong(KEY_VERIFIED_LENGTH, target.length())
                putLong(KEY_VERIFIED_MODIFIED, target.lastModified())
                putString(KEY_VERIFIED_HASH, EXPECTED_SHA256)
                putString(KEY_STATE, STATE_READY)
                remove(KEY_ERROR)
            }
            // The private verified copy is now committed. Remove the DownloadManager
            // copy so the phone does not keep two 610 MB model files permanently.
            runCatching { manager.remove(id) }
        } catch (error: Exception) {
            temp.delete()
            // Keep the successful DownloadManager row. Removing it here destroyed
            // the only downloaded copy on transient storage/scheduler failures.
            prefs.edit(commit = true) {
                putString(KEY_STATE, STATE_FAILED)
                putString(KEY_ERROR, error.message ?: "Model installation failed")
            }
        }
    }
}

/** Schedules durable background installation after DownloadManager completes. */
@SuppressLint("ApplySharedPref")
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
            context.getSharedPreferences(QwenModelDownload.PREFS, Context.MODE_PRIVATE).edit(commit = true) {
                putString(QwenModelDownload.KEY_STATE, QwenModelDownload.STATE_FAILED)
                putString(QwenModelDownload.KEY_ERROR, "Android could not schedule model installation ($result)")
            }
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
