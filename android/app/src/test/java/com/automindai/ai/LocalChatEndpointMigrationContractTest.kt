package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Test

class LocalChatEndpointMigrationContractTest {
    @Test
    fun legacyPrefilledLoopbackEndpointIsCleared() {
        assertEquals("", LocalChatEndpointMigration.normalize(
            "http://127.0.0.1:11434/v1"
        ))
        assertEquals("", LocalChatEndpointMigration.normalize(
            " http://127.0.0.1:11434/v1/ "
        ))
    }

    @Test
    fun explicitUserConfiguredLocalEndpointIsPreserved() {
        assertEquals("http://192.168.1.20:11434/v1", LocalChatEndpointMigration.normalize(
            "http://192.168.1.20:11434/v1/"
        ))
    }
}
