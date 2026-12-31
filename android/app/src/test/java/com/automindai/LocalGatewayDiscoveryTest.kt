package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

class LocalGatewayDiscoveryTest {
    private fun record(
        deviceId: String = "automindai-core-01",
        role: String = "gateway",
        protocol: String = "1",
        transport: String = "tls-v1",
        endpointPath: String = LocalGatewayServiceRecordParser.ENDPOINT_PATH,
        fingerprint: String = "a".repeat(64),
        capabilities: String = "chat.exchange,device.presence,agent.collaboration",
        host: String? = "192.168.10.20",
        port: Int = 8766,
        type: String = LocalGatewayServiceRecordParser.SERVICE_TYPE
    ) = LocalGatewayServiceRecordParser.parse(
        serviceType = type,
        serviceName = "AutoMindAI Gateway core-01._automindai._tcp.local.",
        hostAddress = host,
        port = port,
        attributes = mapOf(
            "device_id" to deviceId,
            "role" to role,
            "protocol" to protocol,
            "transport" to transport,
            "endpoint_path" to endpointPath,
            "tls_sha256" to fingerprint,
            "capabilities" to capabilities
        )
    )

    @Test
    fun acceptsTheSharedDnsSdContractAndBuildsWssEndpoint() {
        val candidate = record()
        assertNotNull(candidate)
        assertEquals("automindai-core-01", candidate?.deviceId)
        assertEquals("wss://192.168.10.20:8766/v1/device-gateway/ws", candidate?.endpoint)
        assertEquals(setOf("chat.exchange", "device.presence", "agent.collaboration"), candidate?.capabilities)
    }

    @Test
    fun acceptsTheExplicitLocalDnsSdSuffixToo() {
        assertNotNull(record(type = LocalGatewayServiceRecordParser.SERVICE_TYPE_LOCAL))
    }

    @Test
    fun rejectsInvalidIdentityRoleProtocolAndEndpoint() {
        assertNull(record(deviceId = "../core"))
        assertNull(record(deviceId = ".core"))
        assertNull(record(role = "developer"))
        assertNull(record(protocol = "2"))
        assertNull(record(endpointPath = "/admin"))
        assertNull(record(transport = "ws"))
        assertNull(record(fingerprint = "not-a-fingerprint"))
        assertNull(record(port = 0))
    }

    @Test
    fun rejectsPublicLoopbackLinkLocalAndNonIpv4Addresses() {
        assertNull(record(host = "8.8.8.8"))
        assertNull(record(host = "127.0.0.1"))
        assertNull(record(host = "169.254.1.1"))
        assertNull(record(host = "224.0.0.1"))
        assertNull(record(host = "2001:4860:4860::8888"))
        assertNull(record(host = "gateway.example.com"))
        assertNull(record(host = "192.168.10.example"))
    }

    @Test
    fun rejectsDuplicateAndMalformedCapabilities() {
        assertNull(record(capabilities = "chat.exchange,chat.exchange"))
        assertNull(record(capabilities = "chat.exchange,,device.presence"))
        assertNull(record(capabilities = "../shell.exec"))
        assertNull(record(capabilities = (1..17).joinToString(",") { "cap$it" }))
    }
}
