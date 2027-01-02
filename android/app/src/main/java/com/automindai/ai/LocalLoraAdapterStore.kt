package com.automindai.ai

import org.json.JSONObject
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.InputStream
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.MessageDigest
import java.util.Locale
import java.util.UUID

/** A registry-signed, owner-approved adapter descriptor returned by Training Gateway. */
data class ActiveAdapterDescriptor(
    val version: String,
    val sha256: String,
    val sizeBytes: Long,
    val baseModel: String,
    val downloadPath: String,
)

data class InstalledLoraAdapter(
    val version: String,
    val file: File,
    val sha256: String,
    val baseModel: String,
    val scale: Float,
)

/**
 * Keeps immutable, SHA-256-verified GGUF LoRA files in app-private storage.
 * The active pointer is replaced atomically only after the complete payload
 * has been received, hashed and checked. A failed transfer never replaces the
 * last working adapter.
 */
class LocalLoraAdapterStore(private val root: File) {
    private val activePointer = File(root, "active.json")
    private val previousPointer = File(root, "previous.json")

    fun isCurrent(descriptor: ActiveAdapterDescriptor): Boolean {
        val installed = readActive() ?: return false
        return installed.version == descriptor.version &&
            installed.sha256 == descriptor.sha256 &&
            installed.baseModel == descriptor.baseModel &&
            installed.file.length() == descriptor.sizeBytes
    }

    /** Install a complete stream and atomically make it the selected local adapter. */
    @Synchronized
    fun install(
        descriptor: ActiveAdapterDescriptor,
        source: InputStream,
        scale: Float = 1.0f
    ): InstalledLoraAdapter {
        validateDescriptor(descriptor)
        require(scale.isFinite() && scale in 0.0f..2.0f) { "Adapter scale is out of range" }
        require(root.mkdirs() || root.isDirectory) { "Cannot create local adapter directory" }
        require(!Files.isSymbolicLink(root.toPath())) { "Adapter directory must not be a symlink" }

        val staging = File(root, ".${descriptor.version}.${UUID.randomUUID()}.part")
        try {
            val digest = MessageDigest.getInstance("SHA-256")
            var written = 0L
            FileOutputStream(staging).use { output ->
                val buffer = ByteArray(1024 * 1024)
                while (true) {
                    val count = source.read(buffer)
                    if (count < 0) break
                    written += count
                    require(written <= descriptor.sizeBytes && written <= MAX_ADAPTER_BYTES) {
                        "Downloaded adapter exceeds its declared size"
                    }
                    digest.update(buffer, 0, count)
                    output.write(buffer, 0, count)
                }
                output.flush()
                output.fd.sync()
            }
            require(written == descriptor.sizeBytes) {
                "Downloaded adapter size does not match the signed registry manifest"
            }
            val actualHash = digest.digest().toHex()
            require(actualHash == descriptor.sha256) {
                "Downloaded adapter failed SHA-256 verification"
            }
            require(hasGgufHeader(staging)) { "Downloaded adapter is not a GGUF file" }

            val versionDirectory = File(root, descriptor.version)
            require(!Files.isSymbolicLink(versionDirectory.toPath())) {
                "Adapter version directory must not be a symlink"
            }
            require(versionDirectory.mkdirs() || versionDirectory.isDirectory) {
                "Cannot create adapter version directory"
            }
            val destination = File(versionDirectory, ADAPTER_FILE_NAME)
            require(!Files.isSymbolicLink(destination.toPath())) { "Adapter payload must not be a symlink" }
            if (destination.exists()) {
                require(destination.isFile && destination.length() == descriptor.sizeBytes &&
                    sha256(destination) == descriptor.sha256
                ) { "An immutable adapter version already exists with different contents" }
                staging.delete()
            } else {
                moveAtomically(staging, destination)
            }

            val installed = InstalledLoraAdapter(
                descriptor.version, destination, descriptor.sha256, descriptor.baseModel, scale
            )
            snapshotPreviousActiveIfNeeded()
            writeActivePointer(installed)
            return installed
        } finally {
            staging.delete()
        }
    }

    /** Read and fully re-verify the active local adapter before passing it to JNI. */
    @Synchronized
    fun readActive(): InstalledLoraAdapter? {
        if (!activePointer.isFile || Files.isSymbolicLink(activePointer.toPath())) return null
        return runCatching {
            require(activePointer.length() <= MAX_POINTER_BYTES) {
                "Active adapter pointer exceeds the size limit"
            }
            val metadata = JSONObject(activePointer.readText(Charsets.UTF_8))
            val version = metadata.optString("version")
            if (version == BASE_VERSION) return null
            require(metadata.optInt("schema_version", -1) == 1)
            val descriptor = ActiveAdapterDescriptor(
                version = version,
                sha256 = metadata.optString("sha256"),
                sizeBytes = metadata.optLong("size_bytes", -1L),
                baseModel = metadata.optString("base_model"),
                downloadPath = DOWNLOAD_PATH,
            )
            validateDescriptor(descriptor)
            val scale = metadata.optDouble("scale", 1.0).toFloat()
            require(scale.isFinite() && scale in 0.0f..2.0f)
            val payload = File(File(root, version), ADAPTER_FILE_NAME)
            require(!Files.isSymbolicLink(payload.toPath()) && payload.isFile && payload.canRead())
            require(payload.length() == descriptor.sizeBytes && sha256(payload) == descriptor.sha256)
            require(hasGgufHeader(payload))
            InstalledLoraAdapter(version, payload, descriptor.sha256, descriptor.baseModel, scale)
        }.getOrNull()
    }

    /** Clear the active selection after an owner-approved server-side deactivation. */
    @Synchronized
    fun clearActive() {
        require(root.mkdirs() || root.isDirectory) { "Cannot create local adapter directory" }
        snapshotPreviousActiveIfNeeded()
        writePointer(activePointer, JSONObject().put("version", BASE_VERSION))
    }

    /** Keep the previous selection until llama.cpp has successfully loaded the new adapter. */
    @Synchronized
    fun confirmActive() {
        if (Files.isSymbolicLink(previousPointer.toPath())) {
            require(previousPointer.delete()) { "Cannot remove unsafe previous adapter pointer" }
        } else if (previousPointer.exists()) {
            require(previousPointer.delete() || !previousPointer.exists()) {
                "Cannot clear previous adapter pointer"
            }
        }
    }

    /**
     * Restore the last known-good selection. A missing or invalid previous pointer
     * resolves to the base model rather than leaving a failed adapter selected.
     */
    @Synchronized
    fun rollbackActive(): InstalledLoraAdapter? {
        require(root.mkdirs() || root.isDirectory) { "Cannot create local adapter directory" }
        if (Files.isSymbolicLink(previousPointer.toPath())) {
            require(previousPointer.delete()) { "Cannot remove unsafe previous adapter pointer" }
            writePointer(activePointer, JSONObject().put("version", BASE_VERSION))
            return null
        }
        if (!previousPointer.isFile) {
            writePointer(activePointer, JSONObject().put("version", BASE_VERSION))
            return null
        }
        val previous = runCatching {
            require(previousPointer.length() <= MAX_POINTER_BYTES)
            JSONObject(previousPointer.readText(Charsets.UTF_8))
        }.getOrElse {
            writePointer(activePointer, JSONObject().put("version", BASE_VERSION))
            confirmActive()
            return null
        }
        writePointer(activePointer, previous)
        confirmActive()
        val restored = readActive()
        if (previous.optString("version") != BASE_VERSION && restored == null) {
            writePointer(activePointer, JSONObject().put("version", BASE_VERSION))
            return null
        }
        return restored
    }

    /** Snapshot the old pointer once; do not overwrite it during an unconfirmed update. */
    private fun snapshotPreviousActiveIfNeeded() {
        require(!Files.isSymbolicLink(previousPointer.toPath())) {
            "Previous adapter pointer must not be a symlink"
        }
        if (previousPointer.exists()) return
        val metadata = if (activePointer.exists() || Files.isSymbolicLink(activePointer.toPath())) {
            require(!Files.isSymbolicLink(activePointer.toPath()) && activePointer.isFile) {
                "Active adapter pointer is unsafe"
            }
            require(activePointer.length() <= MAX_POINTER_BYTES) {
                "Active adapter pointer exceeds the size limit"
            }
            JSONObject(activePointer.readText(Charsets.UTF_8))
        } else {
            JSONObject().put("version", BASE_VERSION)
        }
        writePointer(previousPointer, metadata)
    }

    private fun validateDescriptor(descriptor: ActiveAdapterDescriptor) {
        require(VERSION.matches(descriptor.version)) { "Invalid adapter version" }
        require(SHA256.matches(descriptor.sha256)) { "Invalid adapter SHA-256" }
        require(descriptor.sizeBytes in 4L..MAX_ADAPTER_BYTES) { "Adapter size is outside the supported limit" }
        require(isSupportedBaseModel(descriptor.baseModel)) {
            "Adapter base model does not match the embedded Qwen3-0.6B model"
        }
        require(descriptor.downloadPath == DOWNLOAD_PATH) { "Untrusted adapter download path" }
    }

    private fun isSupportedBaseModel(value: String): Boolean {
        val normalized = value.trim().lowercase(Locale.ROOT).replace('\\', '/').substringAfterLast('/')
        return normalized == "qwen3-0.6b" ||
            normalized == "qwen3-0.6b-instruct" ||
            normalized == "qwen3:0.6b"
    }

    private fun writeActivePointer(adapter: InstalledLoraAdapter) {
        writePointer(activePointer, JSONObject()
            .put("schema_version", 1)
            .put("version", adapter.version)
            .put("sha256", adapter.sha256)
            .put("size_bytes", adapter.file.length())
            .put("base_model", adapter.baseModel)
            .put("scale", adapter.scale.toDouble())
        )
    }

    private fun writePointer(target: File, metadata: JSONObject) {
        val temporary = File(root, ".${target.name}.${UUID.randomUUID()}.tmp")
        try {
            FileOutputStream(temporary).use { output ->
                output.write(metadata.toString().toByteArray(Charsets.UTF_8))
                output.flush()
                output.fd.sync()
            }
            moveAtomically(temporary, target, replace = true)
        } finally {
            temporary.delete()
        }
    }

    private fun moveAtomically(source: File, target: File, replace: Boolean = false) {
        val options = if (replace) {
            arrayOf(StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
        } else {
            arrayOf(StandardCopyOption.ATOMIC_MOVE)
        }
        try {
            Files.move(source.toPath(), target.toPath(), *options)
        } catch (_: AtomicMoveNotSupportedException) {
            val fallback = if (replace) {
                arrayOf(StandardCopyOption.REPLACE_EXISTING)
            } else {
                emptyArray()
            }
            Files.move(source.toPath(), target.toPath(), *fallback)
        }
    }

    private fun hasGgufHeader(file: File): Boolean = runCatching {
        FileInputStream(file).use { input ->
            val magic = ByteArray(4)
            input.read(magic) == 4 && magic.contentEquals(byteArrayOf('G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte()))
        }
    }.getOrDefault(false)

    private fun sha256(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        FileInputStream(file).buffered().use { input ->
            val buffer = ByteArray(1024 * 1024)
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                digest.update(buffer, 0, count)
            }
        }
        return digest.digest().toHex()
    }

    private fun ByteArray.toHex(): String = joinToString("") {
        (it.toInt() and 0xff).toString(16).padStart(2, '0')
    }

    companion object {
        const val ADAPTER_FILE_NAME = "adapter.gguf"
        const val DOWNLOAD_PATH = "/registry/active/adapter.gguf"
        const val BASE_VERSION = "base"
        const val MAX_ADAPTER_BYTES = 1024L * 1024L * 1024L
        private const val MAX_POINTER_BYTES = 64L * 1024L
        private val VERSION = Regex("v\\d{8}_\\d{6}_[a-f0-9]{8}")
        private val SHA256 = Regex("[a-f0-9]{64}")
    }
}
