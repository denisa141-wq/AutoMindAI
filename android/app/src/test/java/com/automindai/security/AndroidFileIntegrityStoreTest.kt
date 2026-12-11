package com.automindai.security

import java.io.File
import java.io.IOException
import java.nio.file.Files
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidFileIntegrityStoreTest {
    private val store = AndroidFileIntegrityStore(TestManifestAuthenticator())

    @Test fun snapshotCanBeVerifiedAndRestored() {
        val root = Files.createTempDirectory("automindai-integrity").toFile()
        try {
            val source = File(root, "source.bin").apply { writeBytes(byteArrayOf(1, 2, 3, 4, 5)) }
            val receipt = store.snapshot(source, File(root, "backups"), "snapshot-001")
            val verified = store.verify(receipt.snapshot)
            assertEquals(receipt.sha256, verified.sha256)
            assertEquals(5L, verified.sizeBytes)
            val destination = File(root, "restored.bin")
            store.restore(receipt.snapshot, destination)
            assertTrue(destination.readBytes().contentEquals(source.readBytes()))
        } finally { root.deleteRecursively() }
    }

    @Test fun modifiedSnapshotIsRejected() {
        val root = Files.createTempDirectory("automindai-tamper").toFile()
        try {
            val source = File(root, "source.bin").apply { writeText("original") }
            val receipt = store.snapshot(source, File(root, "backups"), "snapshot-002")
            receipt.snapshot.writeText("damaged")
            var rejected = false
            try { store.verify(receipt.snapshot) } catch (_: IOException) { rejected = true }
            assertTrue("Modified backup must fail verification", rejected)
        } finally { root.deleteRecursively() }
    }

    @Test fun modifiedManifestIsRejectedEvenWhenPayloadIsUnchanged() {
        val root = Files.createTempDirectory("automindai-manifest-tamper").toFile()
        try {
            val source = File(root, "source.bin").apply { writeText("trusted payload") }
            val receipt = store.snapshot(source, File(root, "backups"), "snapshot-004")
            val lines = receipt.manifest.readLines().toMutableList()
            lines[1] = "999999"
            receipt.manifest.writeText(lines.joinToString("\n", postfix = "\n"))
            var rejected = false
            try { store.verify(receipt.snapshot) } catch (_: IOException) { rejected = true }
            assertTrue("Forged manifest must fail HMAC verification", rejected)
        } finally { root.deleteRecursively() }
    }

    @Test fun snapshotsAreImmutableAndNamesAreValidated() {
        val root = Files.createTempDirectory("automindai-immutable").toFile()
        try {
            val source = File(root, "source.bin").apply { writeText("data") }
            val backups = File(root, "backups")
            store.snapshot(source, backups, "snapshot-003")
            var duplicateRejected = false
            try { store.snapshot(source, backups, "snapshot-003") } catch (_: IOException) { duplicateRejected = true }
            assertTrue("Existing snapshot must not be overwritten", duplicateRejected)
            var traversalRejected = false
            try { store.snapshot(source, backups, "../escape") } catch (_: IllegalArgumentException) { traversalRejected = true }
            assertTrue("Traversal-style names must be rejected", traversalRejected)
            assertFalse(File(root, "escape.ambackup").exists())
        } finally { root.deleteRecursively() }
    }

    private class TestManifestAuthenticator : ManifestAuthenticator {
        private val key = SecretKeySpec(ByteArray(32) { (it + 1).toByte() }, "HmacSHA256")
        override fun sign(data: ByteArray): ByteArray = Mac.getInstance("HmacSHA256").run {
            init(key)
            doFinal(data)
        }
        override fun verify(data: ByteArray, signature: ByteArray): Boolean =
            java.security.MessageDigest.isEqual(sign(data), signature)
    }
}
