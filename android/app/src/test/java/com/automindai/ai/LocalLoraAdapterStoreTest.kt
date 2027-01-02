package com.automindai.ai

import java.io.ByteArrayInputStream
import java.io.File
import java.nio.file.Files
import java.security.MessageDigest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class LocalLoraAdapterStoreTest {
    private fun payload(): ByteArray = byteArrayOf(
        'G'.code.toByte(), 'G'.code.toByte(), 'U'.code.toByte(), 'F'.code.toByte()
    ) + "verified test adapter payload".toByteArray()

    private fun digest(bytes: ByteArray): String =
        MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") {
            (it.toInt() and 0xff).toString(16).padStart(2, '0')
        }

    private fun descriptor(bytes: ByteArray, version: String = "v20270102_120000_deadbeef") =
        ActiveAdapterDescriptor(
            version = version,
            sha256 = digest(bytes),
            sizeBytes = bytes.size.toLong(),
            baseModel = "/models/Qwen3-0.6B",
            downloadPath = LocalLoraAdapterStore.DOWNLOAD_PATH,
        )

    @Test
    fun installsOnlyAfterHashAndHeaderVerificationAndPersistsPointer() {
        val root = Files.createTempDirectory("automindai-lora-store").toFile()
        val store = LocalLoraAdapterStore(root)
        val bytes = payload()
        try {
            val installed = store.install(descriptor(bytes), ByteArrayInputStream(bytes))
            assertEquals("v20270102_120000_deadbeef", installed.version)
            assertTrue(installed.file.isFile)
            assertEquals(digest(bytes), installed.sha256)
            assertEquals(installed.version, store.readActive()?.version)
            assertTrue(store.isCurrent(descriptor(bytes)))
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun refusesOversizedActivePointerWithoutParsingIt() {
        val root = Files.createTempDirectory("automindai-lora-pointer-limit").toFile()
        try {
            File(root, "active.json").writeBytes(ByteArray(64 * 1024 + 1) { 'x'.code.toByte() })
            assertNull(LocalLoraAdapterStore(root).readActive())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun rejectedReplacementLeavesPreviouslyInstalledAdapterActive() {
        val root = Files.createTempDirectory("automindai-lora-rollback").toFile()
        val store = LocalLoraAdapterStore(root)
        val original = payload()
        val bad = payload() + byteArrayOf(1)
        try {
            store.install(descriptor(original), ByteArrayInputStream(original))
            val invalid = descriptor(bad, "v20270102_120001_deadbeef").copy(sha256 = "0".repeat(64))
            assertThrows(IllegalArgumentException::class.java) {
                store.install(invalid, ByteArrayInputStream(bad))
            }
            assertEquals("v20270102_120000_deadbeef", store.readActive()?.version)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun refusesUnsupportedBaseModelAndInvalidGgufHeader() {
        val root = Files.createTempDirectory("automindai-lora-reject").toFile()
        val store = LocalLoraAdapterStore(root)
        val valid = payload()
        val wrongModel = descriptor(valid).copy(baseModel = "Llama-3.1-8B")
        val badHeader = "not-gguf".toByteArray()
        try {
            assertThrows(IllegalArgumentException::class.java) {
                store.install(wrongModel, ByteArrayInputStream(valid))
            }
            assertThrows(IllegalArgumentException::class.java) {
                store.install(descriptor(badHeader, "v20270102_120001_deadbeef"), ByteArrayInputStream(badHeader))
            }
            assertNull(store.readActive())
            assertFalse(File(root, "active.json").exists())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun failedNativeActivationCanRestoreTheLastKnownGoodAdapter() {
        val root = Files.createTempDirectory("automindai-lora-previous").toFile()
        val store = LocalLoraAdapterStore(root)
        val originalBytes = payload()
        val replacementBytes = payload() + byteArrayOf(2)
        val original = descriptor(originalBytes)
        val replacement = descriptor(replacementBytes, "v20270102_120001_deadbeef")
        try {
            store.install(original, ByteArrayInputStream(originalBytes))
            store.confirmActive()
            store.install(replacement, ByteArrayInputStream(replacementBytes))
            assertEquals(replacement.version, store.readActive()?.version)

            val restored = store.rollbackActive()
            assertEquals(original.version, restored?.version)
            assertEquals(original.version, store.readActive()?.version)
            assertFalse(File(root, "previous.json").exists())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun failedFirstActivationRollsBackToBaseModel() {
        val root = Files.createTempDirectory("automindai-lora-first-failure").toFile()
        val store = LocalLoraAdapterStore(root)
        val bytes = payload()
        try {
            store.install(descriptor(bytes), ByteArrayInputStream(bytes))
            assertNull(store.rollbackActive())
            assertNull(store.readActive())
            assertFalse(File(root, "previous.json").exists())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun ownerApprovedDeactivationClearsOnlyTheActivePointer() {
        val root = Files.createTempDirectory("automindai-lora-clear").toFile()
        val store = LocalLoraAdapterStore(root)
        val bytes = payload()
        try {
            val installed = store.install(descriptor(bytes), ByteArrayInputStream(bytes))
            store.clearActive()
            assertNull(store.readActive())
            assertTrue(installed.file.isFile)
        } finally {
            root.deleteRecursively()
        }
    }

    private fun assertTrue(value: Boolean) = org.junit.Assert.assertTrue(value)
}
