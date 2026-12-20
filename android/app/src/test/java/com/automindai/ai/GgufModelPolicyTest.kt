package com.automindai.ai

import java.io.File
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class GgufModelPolicyTest {
    @Test fun rejectsMissingFile() {
        val file = File.createTempFile("missing-model", ".gguf")
        file.delete()
        assertFalse(GgufModelPolicy.validate(file, 4096L).accepted)
    }

    @Test fun rejectsWrongExtension() {
        val file = File.createTempFile("model", ".bin")
        try {
            file.writeBytes(ByteArray(128))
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

    @Test fun acceptsSmallReadableGgufForPreflightOnly() {
        val file = File.createTempFile("model", ".gguf")
        try {
            file.writeBytes(ByteArray(128))
            assertTrue(GgufModelPolicy.validate(file, 4096L).accepted)
        } finally { file.delete() }
    }
}
