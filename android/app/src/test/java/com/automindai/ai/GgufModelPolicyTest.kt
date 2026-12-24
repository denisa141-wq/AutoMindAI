package com.automindai.ai

import java.io.File
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class GgufModelPolicyTest {
    private fun writeValidHeader(file: File) {
        file.writeBytes(byteArrayOf(0x47, 0x47, 0x55, 0x46) + ByteArray(124))
    }

    @Test fun rejectsMissingFile() {
        val file = File.createTempFile("missing-model", ".gguf")
        file.delete()
        assertFalse(GgufModelPolicy.validate(file, 4096L).accepted)
    }

    @Test fun rejectsWrongExtension() {
        val file = File.createTempFile("model", ".bin")
        try {
            writeValidHeader(file)
            assertFalse(GgufModelPolicy.validate(file, 4096L).accepted)
        } finally { file.delete() }
    }

    @Test fun rejectsLowAvailableMemory() {
        val file = File.createTempFile("model", ".gguf")
        try {
            file.writeBytes(ByteArray(128))
            assertFalse(GgufModelPolicy.validate(file, 1024L).accepted)
        } finally { file.delete() }
    }

    @Test fun rejectsInvalidGgufMagic() {
        val file = File.createTempFile("invalid-model", ".gguf")
        try {
            file.writeBytes("NOPE".toByteArray())
            assertFalse(GgufModelPolicy.validate(file, 4096L).accepted)
        } finally { file.delete() }
    }

    @Test fun acceptsSmallReadableGgufForPreflightOnly() {
        val file = File.createTempFile("model", ".gguf")
        try {
            file.writeBytes(ByteArray(128))
            assertTrue(GgufModelPolicy.validate(file, 4096L).accepted)
        } finally { file.delete() }
    }
}
