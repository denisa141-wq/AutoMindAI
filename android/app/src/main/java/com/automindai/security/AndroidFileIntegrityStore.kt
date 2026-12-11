package com.automindai.security

import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.MessageDigest
import java.util.Locale

/** Authenticates the canonical manifest body with an app-private key. */
internal interface ManifestAuthenticator {
    fun sign(data: ByteArray): ByteArray
    fun verify(data: ByteArray, signature: ByteArray): Boolean
}

/** App-private snapshots for Android API 26+. Manifest authentication uses Android Keystore. */
class AndroidFileIntegrityStore(
    private val authenticator: ManifestAuthenticator = AndroidKeystoreManifestAuthenticator()
) {
    data class Receipt(val snapshot: File, val manifest: File, val sha256: String, val sizeBytes: Long)

    fun snapshot(source: File, backupDirectory: File, snapshotName: String): Receipt {
        requireValidName(snapshotName)
        rejectSymlinkComponents(source)
        rejectSymlinkComponents(backupDirectory)
        if (!source.isFile) throw IOException("Source must be a regular file")
        if (!backupDirectory.exists() && !backupDirectory.mkdirs()) throw IOException("Cannot create backup directory")
        if (!backupDirectory.isDirectory) throw IOException("Backup destination is not a directory")
        val src = source.canonicalFile
        val root = backupDirectory.canonicalFile
        if (src == root || src.toPath().startsWith(root.toPath())) throw IOException("Backup destination cannot contain source")
        val payload = File(root, "$snapshotName.ambackup")
        val manifest = File(root, "$snapshotName.manifest")
        if (payload.exists() || manifest.exists()) throw IOException("Snapshots are immutable")
        val before = sha256(src)
        val stagedPayload = Files.createTempFile(root.toPath(), ".$snapshotName-", ".payload.tmp").toFile()
        val stagedManifest = Files.createTempFile(root.toPath(), ".$snapshotName-", ".manifest.tmp").toFile()
        try {
            copyAndSync(src, stagedPayload)
            val stagedDigest = sha256(stagedPayload)
            val after = sha256(src)
            if (before != stagedDigest || before != after) throw IOException("Source changed during snapshot")
            val size = stagedPayload.length()
            val body = manifestBody(size, stagedDigest)
            val signature = authenticator.sign(body.toByteArray(Charsets.UTF_8))
            writeAndSync(stagedManifest, body + hex(signature) + "\n")
            atomicMove(stagedPayload, payload, false)
            try { atomicMove(stagedManifest, manifest, false) }
            catch (failure: Exception) { Files.deleteIfExists(payload.toPath()); throw failure }
            return Receipt(payload, manifest, stagedDigest, size)
        } finally {
            Files.deleteIfExists(stagedPayload.toPath())
            Files.deleteIfExists(stagedManifest.toPath())
        }
    }

    fun verify(snapshot: File): Receipt {
        rejectSymlinkComponents(snapshot)
        if (!snapshot.isFile || !snapshot.name.endsWith(".ambackup")) throw IOException("Invalid snapshot file")
        val manifest = File(snapshot.parentFile, snapshot.name.removeSuffix(".ambackup") + ".manifest")
        rejectSymlinkComponents(manifest)
        if (!manifest.isFile) throw IOException("Snapshot manifest is missing")
        if (manifest.length() > MAX_MANIFEST_BYTES) throw IOException("Snapshot manifest is too large")
        val lines = manifest.readLines(Charsets.UTF_8)
        if (lines.size != 4 || lines[0] != MAGIC) throw IOException("Invalid snapshot manifest")
        val expectedSize = lines[1].toLongOrNull() ?: throw IOException("Invalid snapshot size")
        val expectedDigest = lines[2]
        val signature = parseHex(lines[3]) ?: throw IOException("Invalid manifest authentication tag")
        if (expectedSize < 0 || !DIGEST.matches(expectedDigest)) throw IOException("Invalid snapshot metadata")
        val body = manifestBody(expectedSize, expectedDigest)
        if (!authenticator.verify(body.toByteArray(Charsets.UTF_8), signature)) {
            throw IOException("Snapshot manifest authentication failed")
        }
        val actualSize = snapshot.length()
        val actualDigest = sha256(snapshot)
        if (actualSize != expectedSize || actualDigest != expectedDigest) throw IOException("Snapshot integrity check failed")
        return Receipt(snapshot, manifest, actualDigest, actualSize)
    }

    fun restore(snapshot: File, destination: File): Receipt {
        val verified = verify(snapshot)
        rejectSymlinkComponents(destination)
        val parent = destination.absoluteFile.parentFile ?: throw IOException("Restore destination has no parent")
        if (!parent.exists() && !parent.mkdirs()) throw IOException("Cannot create restore directory")
        rejectSymlinkComponents(parent)
        if (destination.exists() && destination.isDirectory) throw IOException("Restore destination is a directory")
        val staged = Files.createTempFile(parent.toPath(), ".automindai-restore-", ".tmp").toFile()
        try {
            copyAndSync(verified.snapshot, staged)
            if (staged.length() != verified.sizeBytes || sha256(staged) != verified.sha256) {
                throw IOException("Restore staging verification failed")
            }
            atomicMove(staged, destination, true)
            return verified.copy(snapshot = destination)
        } finally { Files.deleteIfExists(staged.toPath()) }
    }

    private fun manifestBody(size: Long, digest: String) = "$MAGIC\n$size\n$digest\n"

    private fun copyAndSync(source: File, destination: File) {
        FileInputStream(source).use { input ->
            FileOutputStream(destination, false).use { output ->
                input.copyTo(output)
                output.flush()
                output.fd.sync()
            }
        }
    }

    private fun writeAndSync(destination: File, content: String) {
        FileOutputStream(destination, false).use { output ->
            output.write(content.toByteArray(Charsets.UTF_8))
            output.flush()
            output.fd.sync()
        }
    }

    private fun sha256(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        FileInputStream(file).use { input ->
            val buffer = ByteArray(64 * 1024)
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                if (count > 0) digest.update(buffer, 0, count)
            }
        }
        return hex(digest.digest())
    }

    private fun hex(bytes: ByteArray): String =
        bytes.joinToString("") { "%02x".format(Locale.ROOT, it.toInt() and 0xff) }

    private fun parseHex(value: String): ByteArray? {
        if (value.isEmpty() || value.length % 2 != 0 || !HEX.matches(value)) return null
        return ByteArray(value.length / 2) { index ->
            value.substring(index * 2, index * 2 + 2).toInt(16).toByte()
        }
    }

    private fun atomicMove(source: File, destination: File, replace: Boolean) {
        val options = if (replace) arrayOf(StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
            else arrayOf(StandardCopyOption.ATOMIC_MOVE)
        try { Files.move(source.toPath(), destination.toPath(), *options) }
        catch (failure: AtomicMoveNotSupportedException) {
            throw IOException("Filesystem does not support atomic snapshot publication", failure)
        }
    }

    private fun rejectSymlinkComponents(file: File) {
        val path = file.absoluteFile.toPath().normalize()
        var current = path.root ?: throw IOException("Path has no filesystem root")
        for (part in path) {
            current = current.resolve(part)
            if (Files.isSymbolicLink(current)) throw IOException("Symbolic links are not allowed in protected paths")
        }
    }

    private fun requireValidName(name: String) {
        require(name.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,79}")) && name != "." && name != "..") {
            "Invalid snapshot name"
        }
    }

    companion object {
        private const val MAGIC = "AUTOMINDAI_ANDROID_BACKUP_V2"
        private const val MAX_MANIFEST_BYTES = 512L
        private val DIGEST = Regex("[0-9a-f]{64}")
        private val HEX = Regex("[0-9a-f]+")
    }
}
