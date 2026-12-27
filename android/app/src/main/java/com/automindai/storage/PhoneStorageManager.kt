package com.automindai.storage

import android.content.ContentResolver
import android.content.Context
import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import java.io.IOException
import java.io.InputStream
import java.security.MessageDigest

data class PhoneStorageTransferReceipt(val relativePath: String, val sizeBytes: Long, val sha256: String)

interface PhoneStorageBackupTarget {
    fun writeNew(relativePath: String, input: InputStream): PhoneStorageTransferReceipt
    fun openRead(relativePath: String): InputStream
}

/** User-selected shared storage accessed through Android Storage Access Framework. */
class PhoneStorageManager(context: Context, treeUri: Uri) : PhoneStorageBackupTarget {
    private val resolver: ContentResolver = context.applicationContext.contentResolver
    private val root: DocumentFile = DocumentFile.fromTreeUri(context, treeUri)
        ?: throw IOException("Selected phone storage folder is no longer available")

    fun isAvailable(): Boolean = root.exists() && root.isDirectory && root.canWrite()

    fun createStructure(): Map<String, Boolean> {
        if (!isAvailable()) throw IOException("Phone storage is not writable")
        return REQUIRED_DIRECTORIES.associateWith { name ->
            val existing = root.findFile(name)
            when {
                existing != null -> existing.isDirectory
                else -> root.createDirectory(name) != null
            }
        }
    }

    fun listTopLevel(): List<String> = root.listFiles().mapNotNull { it.name }.sorted()

    /** Creates a new file without overwriting existing phone data, then verifies SHA-256. */
    @Synchronized
    @Throws(IOException::class)
    override fun writeNew(relativePath: String, input: InputStream): PhoneStorageTransferReceipt {
        val parts = validateRelativePath(relativePath)
        if (!isAvailable()) throw IOException("Phone storage is unavailable")
        var parent = root
        for (part in parts.dropLast(1)) {
            val child = parent.findFile(part)
            parent = when {
                child == null -> parent.createDirectory(part)
                    ?: throw IOException("Cannot create storage directory: $part")
                child.isDirectory -> child
                else -> throw IOException("A non-directory blocks path: $part")
            }
        }
        val name = parts.last()
        if (parent.findFile(name) != null) throw IOException("Refusing to overwrite an existing phone file")
        val created = parent.createFile(mimeType(name), name)
            ?: throw IOException("Cannot create phone file")
        try {
            val digest = MessageDigest.getInstance("SHA-256")
            var size = 0L
            resolver.openOutputStream(created.uri, "w")?.use { output ->
                val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
                while (true) {
                    val count = input.read(buffer)
                    if (count < 0) break
                    if (count == 0) continue
                    output.write(buffer, 0, count)
                    digest.update(buffer, 0, count)
                    size += count
                }
                output.flush()
            } ?: throw IOException("Cannot open phone storage output stream")
            if (created.name != name || parent.findFile(name)?.uri != created.uri) {
                throw IOException("Phone storage provider did not create the exact requested filename")
            }
            val checksum = digest.digest().toHex()
            val verified = sha256(created.uri)
            if (checksum != verified) throw IOException("Phone storage SHA-256 verification failed")
            return PhoneStorageTransferReceipt(parts.joinToString("/"), size, verified)
        } catch (failure: Exception) {
            // Cleanup is limited to this newly created incomplete file.
            runCatching { created.delete() }
            if (failure is IOException) throw failure
            throw IOException("Phone file write failed", failure)
        }
    }

    fun sha256(uri: Uri): String {
        val digest = MessageDigest.getInstance("SHA-256")
        resolver.openInputStream(uri)?.use { input ->
            val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                if (count > 0) digest.update(buffer, 0, count)
            }
        } ?: throw IOException("Cannot read phone file for verification")
        return digest.digest().toHex()
    }

    fun openRead(uri: Uri): InputStream =
        resolver.openInputStream(uri) ?: throw IOException("Cannot open phone file")

    override fun openRead(relativePath: String): InputStream {
        val parts = validateRelativePath(relativePath)
        var current = root
        for ((index, part) in parts.withIndex()) {
            current = current.findFile(part) ?: throw IOException("Phone file does not exist: $relativePath")
            if (index < parts.lastIndex && !current.isDirectory) {
                throw IOException("Phone storage path contains a non-directory component")
            }
        }
        if (!current.isFile) throw IOException("Phone storage entry is not a file")
        return openRead(current.uri)
    }

    private fun validateRelativePath(value: String): List<String> {
        if (value.isBlank() || value.length > MAX_RELATIVE_PATH_CHARS ||
            value.startsWith("/") || value.startsWith("\\") || value.contains("\\") ||
            value.contains(":")) throw IllegalArgumentException("Invalid relative phone storage path")
        val parts = value.split("/")
        if (parts.any { it.isBlank() || it == "." || it == ".." ||
                it.length > MAX_COMPONENT_CHARS || it.any { ch -> ch.code < 0x20 } }) {
            throw IllegalArgumentException("Unsafe phone storage path")
        }
        return parts
    }

    private fun mimeType(name: String): String = when (name.substringAfterLast('.', "").lowercase()) {
        "json" -> "application/json"
        "txt", "md", "log" -> "text/plain"
        "zip" -> "application/zip"
        "apk" -> "application/vnd.android.package-archive"
        "pdf" -> "application/pdf"
        else -> "application/octet-stream"
    }

    private fun ByteArray.toHex(): String = joinToString("") { "%02x".format(it) }

    companion object {
        const val PREFERENCES = "phone_storage_preferences"
        const val KEY_TREE_URI = "tree_uri"
        const val MAX_RELATIVE_PATH_CHARS = 512
        const val MAX_COMPONENT_CHARS = 120
        val REQUIRED_DIRECTORIES = listOf("Projects", "Backups", "Knowledge", "Releases", "Logs", "Sync")
    }
}
