package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidModuleRegistryTest {
    @Test
    fun moduleIdsAreUniqueAndNonBlank() {
        val ids = AndroidModuleRegistry.modules.map { it.id }
        assertTrue(ids.all { it.isNotBlank() })
        assertEquals(ids.size, ids.toSet().size)
    }

    @Test
    fun everyModuleHasTitleDescriptionAndEntryPoint() {
        AndroidModuleRegistry.modules.forEach { module ->
            assertTrue(module.title.isNotBlank())
            assertTrue(module.description.isNotBlank())
            assertNotNull(module.entryPoint)
        }
    }

    @Test
    fun lookupReturnsTheRegisteredModule() {
        val module = AndroidModuleRegistry.find("ecu")
        assertNotNull(module)
        assertEquals(AndroidModuleEntryPoint.ECU_BINARY_INSPECTOR, module?.entryPoint)
    }

    @Test
    fun incompleteFeaturesAreNotReportedAsReady() {
        assertEquals(
            AndroidModuleState.PARTIAL,
            AndroidModuleRegistry.find("avatar")?.state
        )
        assertEquals(
            AndroidModuleEntryPoint.AVATAR,
            AndroidModuleRegistry.find("avatar")?.entryPoint
        )
        assertEquals(
            AndroidModuleState.PARTIAL,
            AndroidModuleRegistry.find("sync")?.state
        )
        assertEquals(
            AndroidModuleEntryPoint.DEVICE_NETWORK,
            AndroidModuleRegistry.find("sync")?.entryPoint
        )
        assertEquals(
            AndroidModuleState.PARTIAL,
            AndroidModuleRegistry.find("phone_storage")?.state
        )
        assertEquals(
            AndroidModuleEntryPoint.PHONE_STORAGE,
            AndroidModuleRegistry.find("phone_storage")?.entryPoint
        )
        assertEquals(AndroidModuleState.PARTIAL, AndroidModuleRegistry.find("devagent")?.state)
        assertEquals(AndroidModuleEntryPoint.DEV_AGENT, AndroidModuleRegistry.find("devagent")?.entryPoint)
        assertEquals(
            AndroidModuleState.PARTIAL,
            AndroidModuleRegistry.find("knowledge")?.state
        )
        assertEquals(
            AndroidModuleEntryPoint.KNOWLEDGE_LIBRARY,
            AndroidModuleRegistry.find("knowledge")?.entryPoint
        )
        assertEquals(
            AndroidModuleState.PARTIAL,
            AndroidModuleRegistry.find("voice")?.state
        )
        assertEquals(
            AndroidModuleEntryPoint.VOICE_INPUT,
            AndroidModuleRegistry.find("voice")?.entryPoint
        )
    }

    @Test
    fun registryContainsAllTopLevelNavigationSections() {
        val ids = AndroidModuleRegistry.modules.map { it.id }.toSet()
        assertTrue(ids.containsAll(setOf(
            "home", "diagnostics", "ecu", "chat", "knowledge", "voice",
            "avatar", "sync", "settings", "maps", "damos", "tuning",
            "learning", "devagent", "media", "system", "backups"
        )))
        assertTrue(ids.all { it == it.trim() && it.isNotBlank() })
    }

    @Test
    fun unknownModuleLookupReturnsNull() {
        assertEquals(null, AndroidModuleRegistry.find("not-a-real-module"))
    }

    @Test
    fun stateLabelsAreExplicit() {
        assertEquals("ДОСТУПНО", AndroidModuleRegistry.stateLabel(AndroidModuleState.READY))
        assertEquals("ЧАСТИЧНО", AndroidModuleRegistry.stateLabel(AndroidModuleState.PARTIAL))
        assertEquals("ТРЕБУЕТ ИНТЕГРАЦИИ", AndroidModuleRegistry.stateLabel(AndroidModuleState.INTEGRATION_REQUIRED))
        assertEquals("В ПЛАНЕ", AndroidModuleRegistry.stateLabel(AndroidModuleState.PLANNED))
    }
}
