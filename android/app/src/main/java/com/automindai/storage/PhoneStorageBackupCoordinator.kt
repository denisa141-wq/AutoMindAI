package com.automindai.storage

import com.automindai.security.AndroidFileIntegrityStore
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.nio.file.Files
import java.security.MessageDigest

/** Publishes a backup to phone storage only after payload and authenticated manifest read back cleanly. */
class PhoneStorageBackupCoordinator(
    private val target: PhoneStorageBackupTarget,
    private val integrityStore: AndroidFileIntegrityStore,
    private val stagingDirectory: File
) {
    data class BackupReceipt(
        val name: String,
        val payloadPath: String,
        val manifestPath: String,
        val commitPath: String,
        val sizeBytes: Long,
        val sha256: String
    )

    @Synchronized
    @Throws(IOException::class)
    fun createBackup(source: File, backupName: String): BackupReceipt {
        require(backupName.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,79}")) && backupName != "." && backupName != "..") {
            "Invalid backup name"
        }
        if (!source.isFile) throw IOException("Backup source must be a regular file")
        if (!stagingDirectory.exists() && !stagingDirectory.mkdirs()) {
            throw IOException("Cannot create private backup staging directory")
        }
        if (!stagingDirectory.isDirectory) throw IOException("Backup staging path is not a directory")
        val stage = File(stagingDirectory, backupName)
        if (stage.exists()) throw IOException("A pending backup with this name already exists")
        if (!stage.mkdir()) throw IOException("Cannot create private backup staging area")

        val verifyDir = Files.createTempDirectory(stagingDirectory.toPath(), ".verify-").toFile()
        var published = false
        try {
            val local = integrityStore.snapshot(source, stage, backupName)
            val payloadPath = "Backups/$backupName.ambackup"
            val manifestPath = "Backups/$backupName.manifest"
            val commitPath = "Backups/$backupName.complete"
            val payloadReceipt = FileInputStream(local.snapshot).use { target.writeNew(payloadPath, it) }
            val manifestReceipt = FileInputStream(local.manifest).use { target.writeNew(manifestPath, it) }
            if (payloadReceipt.sha256 != sha256(local.snapshot) || payloadReceipt.sizeBytes != local.sizeBytes) {
                throw IOException("Phone payload transfer receipt does not match local snapshot")
            }
            if (manifestReceipt.sha256 != sha256(local.manifest) || manifestReceipt.sizeBytes != local.manifest.length()) {
                throw IOException("Phone manifest transfer receipt does not match local manifest")
            }

            val readBackPayload = File(verifyDir, "$backupName.ambackup")
            val readBackManifest = File(verifyDir, "$backupName.manifest")
            target.openRead(payloadPath).use { input -> FileOutputStream(readBackPayload).use { input.copyTo(it); it.fd.sync() } }
            target.openRead(manifestPath).use { input -> FileOutputStream(readBackManifest).use { input.copyTo(it); it.fd.sync() } }
            val verified = integrityStore.verify(readBackPayload)
            if (verified.sha256 != local.sha256 || verified.sizeBytes != local.sizeBytes) {
                throw IOException("Phone backup read-back verification failed")
            }

            // The commit marker is deliberately last. Consumers must ignore files without it.
            val marker = "AUTOMINDAI_PHONE_BACKUP_V1\n$backupName\n${verified.sizeBytes}\n${verified.sha256}\n"
            val markerReceipt = target.writeNew(commitPath, marker.byteInputStream(Charsets.UTF_8))
            if (markerReceipt.sha256 != sha256(marker.toByteArray())) {
                throw IOException("Phone backup commit marker verification failed")
            }
            published = true
            return BackupReceipt(backupName, payloadPath, manifestPath, commitPath, verified.sizeBytes, verified.sha256)
        } finally {
            verifyDir.deleteRecursively()
            if (published) stage.deleteRecursively()
            // On failure, keep the private staged snapshot for recovery; source is never removed.
        }
    }

    private fun sha256(file: File): String = FileInputStream(file).use { sha256(it) }

    private fun sha256(bytes: ByteArray): String = sha256(bytes.inputStream())

    private fun sha256(input: java.io.InputStream): String {
        val digest = MessageDigest.getInstance("SHA-256")
        input.use {
            val buffer = ByteArray(64 * 1024)
            while (true) {
                val count = it.read(buffer)
                if (count < 0) break
                if (count > 0) digest.update(buffer, 0, count)
            }
        }
        return digest.digest().joinToString("") { "%02x".format(it.toInt() and 0xff) }
    }
}
