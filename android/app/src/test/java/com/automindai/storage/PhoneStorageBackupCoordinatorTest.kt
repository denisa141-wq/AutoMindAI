package com.automindai.storage

import com.automindai.security.AndroidFileIntegrityStore
import com.automindai.security.ManifestAuthenticator
import org.junit.Assert.*
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.File
import java.nio.file.Files
import java.security.MessageDigest

class PhoneStorageBackupCoordinatorTest {
    @Test fun publishesCommitMarkerOnlyAfterAuthenticatedReadBack() {
        val root = Files.createTempDirectory("phone-backup-test").toFile()
        try {
            val source = File(root, "project.zip").apply { writeBytes(ByteArray(4096) { (it % 251).toByte() }) }
            val target = MemoryTarget()
            val coordinator = coordinator(target, File(root, "stage"))
            val result = coordinator.createBackup(source, "backup-001")
            assertTrue(target.files.containsKey(result.payloadPath))
            assertTrue(target.files.containsKey(result.manifestPath))
            assertTrue(target.files.containsKey(result.commitPath))
            assertEquals(source.length(), result.sizeBytes)
            assertEquals(source.readBytes().toSha256(), result.sha256)
            assertTrue(source.exists())
            assertEquals("AUTOMINDAI_PHONE_BACKUP_V1", target.files.getValue(result.commitPath).toString(Charsets.UTF_8).lineSequence().first())
            assertFalse(File(root, "stage/backup-001").exists())
        } finally { root.deleteRecursively() }
    }

    @Test fun corruptReadBackNeverPublishesCommitMarkerAndPreservesSource() {
        val root = Files.createTempDirectory("phone-backup-corrupt").toFile()
        try {
            val source = File(root, "source.bin").apply { writeText("keep this source") }
            val target = MemoryTarget(corruptReadBack = true)
            val coordinator = coordinator(target, File(root, "stage"))
            try {
                coordinator.createBackup(source, "backup-002")
                fail("Expected read-back verification to fail")
            } catch (_: java.io.IOException) { }
            assertFalse(target.files.containsKey("Backups/backup-002.complete"))
            assertTrue(source.exists())
            assertTrue(File(root, "stage/backup-002/backup-002.ambackup").exists())
        } finally { root.deleteRecursively() }
    }

    private fun coordinator(target: MemoryTarget, stage: File) = PhoneStorageBackupCoordinator(
        target,
        AndroidFileIntegrityStore(TestAuthenticator),
        stage
    )

    private class MemoryTarget(private val corruptReadBack: Boolean = false) : PhoneStorageBackupTarget {
        val files = linkedMapOf<String, ByteArray>()
        override fun writeNew(relativePath: String, input: java.io.InputStream): PhoneStorageTransferReceipt {
            if (files.containsKey(relativePath)) throw java.io.IOException("immutable")
            val bytes = input.readBytes()
            files[relativePath] = bytes
            return PhoneStorageTransferReceipt(relativePath, bytes.size.toLong(), bytes.toSha256())
        }
        override fun openRead(relativePath: String): java.io.InputStream {
            val bytes = files[relativePath] ?: throw java.io.IOException("missing")
            return ByteArrayInputStream(if (corruptReadBack && relativePath.endsWith(".ambackup")) bytes + byteArrayOf(1) else bytes)
        }
    }

    private object TestAuthenticator : ManifestAuthenticator {
        private val key = "unit-test-only-key".toByteArray()
        override fun sign(data: ByteArray): ByteArray = mac(data)
        override fun verify(data: ByteArray, signature: ByteArray): Boolean = mac(data).contentEquals(signature)
        private fun mac(data: ByteArray): ByteArray {
            val digest = MessageDigest.getInstance("SHA-256")
            digest.update(key)
            return digest.digest(data)
        }
    }

}

private fun ByteArray.toSha256(): String = MessageDigest.getInstance("SHA-256").digest(this)
    .joinToString("") { "%02x".format(it.toInt() and 0xff) }

