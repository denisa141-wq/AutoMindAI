package com.automindai

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ext.SdkExtensions
import java.net.Inet4Address
import java.net.InetAddress
import java.util.ArrayDeque
import java.util.concurrent.Executor
import androidx.annotation.RequiresApi
import androidx.annotation.RequiresExtension

internal data class LocalGatewayCandidate(
    val deviceId: String,
    val hostAddress: String,
    val port: Int,
    val tlsSha256: String,
    val capabilities: Set<String>,
    val endpointPath: String,
    val serviceName: String,
    val identityConflict: Boolean = false
) {
    val endpoint: String
        get() = "wss://$hostAddress:$port$endpointPath"
}

/**
 * Parser for the language-neutral DNS-SD record published by the Device Gateway.
 * Discovery is never treated as pairing or authorization.
 */
internal object LocalGatewayServiceRecordParser {
    const val SERVICE_TYPE = "_automindai._tcp."
    const val SERVICE_TYPE_LOCAL = "_automindai._tcp.local."
    const val ENDPOINT_PATH = "/v1/device-gateway/ws"

    fun parse(
        serviceType: String,
        serviceName: String,
        hostAddress: String?,
        port: Int,
        attributes: Map<String, String>
    ): LocalGatewayCandidate? {
        val normalizedType = serviceType.trimEnd('.')
        if (normalizedType != SERVICE_TYPE.trimEnd('.') &&
            normalizedType != SERVICE_TYPE_LOCAL.trimEnd('.')) return null
        if (!validDeviceId(attributes["device_id"].orEmpty())) return null
        if (attributes["role"] != "gateway" || attributes["protocol"] != "1") return null
        if (attributes["transport"] != "tls-v1" ||
            attributes["endpoint_path"] != ENDPOINT_PATH) return null
        val fingerprint = attributes["tls_sha256"].orEmpty().lowercase()
        if (fingerprint.length != 64 || fingerprint.any { it !in "0123456789abcdef" }) return null
        if (port !in 1..65535 || serviceName.isBlank() || serviceName.length > 255) return null

        val address = hostAddress?.let(::parsePrivateIpv4) ?: return null
        val rawCapabilities = attributes["capabilities"].orEmpty()
        val capabilityList = if (rawCapabilities.isEmpty()) emptyList()
            else rawCapabilities.split(',')
        if (capabilityList.size > 16 || capabilityList.toSet().size != capabilityList.size ||
            capabilityList.any { value ->
                value.length !in 1..32 || value.any {
                    !(it.isLetterOrDigit() && it.code < 128) && it !in "._-"
                }
            }) return null

        return LocalGatewayCandidate(
            deviceId = attributes.getValue("device_id"),
            hostAddress = address,
            port = port,
            tlsSha256 = fingerprint,
            capabilities = capabilityList.toSet(),
            endpointPath = ENDPOINT_PATH,
            serviceName = serviceName
        )
    }

    private fun validDeviceId(value: String): Boolean =
        value.length in 1..64 && value.first().isAsciiAlphaNumeric() &&
            value.all { it.isAsciiAlphaNumeric() || it in "._-" }

    private fun Char.isAsciiAlphaNumeric(): Boolean =
        this in 'a'..'z' || this in 'A'..'Z' || this in '0'..'9'

    private fun parsePrivateIpv4(value: String): String? {
        // Parse a numeric IPv4 literal only; never perform DNS lookup on TXT/service data.
        val parts = value.split('.')
        if (parts.size != 4) return null
        val octets = parts.map { part ->
            if (part.isEmpty() || part.length > 3 || part.any { !it.isDigit() }) return null
            part.toIntOrNull()?.takeIf { it in 0..255 } ?: return null
        }
        val raw = ByteArray(4) { index -> octets[index].toByte() }
        val address = runCatching { InetAddress.getByAddress(raw) }.getOrNull() ?: return null
        if (address !is Inet4Address || address.isAnyLocalAddress ||
            address.isLoopbackAddress || address.isLinkLocalAddress ||
            address.isMulticastAddress || !address.isSiteLocalAddress) return null
        return address.hostAddress
    }
}

/**
 * Bounded application-start discovery. It reports verified record shape only;
 * it never opens a socket, reads a pairing token, or modifies configured routes.
 */
internal class LocalGatewayDiscovery(
    context: Context,
    private val onCandidate: (LocalGatewayCandidate) -> Unit,
    private val onError: (String) -> Unit = {}
) : AutoCloseable {
    private val manager = context.applicationContext.getSystemService(NsdManager::class.java)
    private val handler = Handler(Looper.getMainLooper())
    private val pending = ArrayDeque<NsdServiceInfo>()
    private val queuedNames = mutableSetOf<String>()
    private val serviceInfoCallbacks = mutableMapOf<String, NsdManager.ServiceInfoCallback>()
    private val candidates = mutableMapOf<String, LocalGatewayCandidate>()
    private var activeResolveName: String? = null
    private val callbackExecutor = Executor { command ->
        if (Looper.myLooper() == Looper.getMainLooper()) command.run()
        else handler.post(command)
    }
    @Volatile private var running = false
    @Volatile private var starting = false
    private val stopRunnable = Runnable { stop() }

    private val resolveListener = object : NsdManager.ResolveListener {
        override fun onResolveFailed(serviceInfo: NsdServiceInfo, errorCode: Int) {
            activeResolveName = null
            resolveNext()
        }

        override fun onServiceResolved(serviceInfo: NsdServiceInfo) {
            activeResolveName = null
            consumeServiceInfo(serviceInfo)
            resolveNext()
        }
    }

    private val discoveryListener = object : NsdManager.DiscoveryListener {
        override fun onDiscoveryStarted(serviceType: String) {
            starting = false
            running = true
            resolveNext()
        }

        override fun onServiceFound(serviceInfo: NsdServiceInfo) {
            val name = serviceInfo.serviceName.orEmpty()
            val type = serviceInfo.serviceType.orEmpty().trimEnd('.')
            if (type != LocalGatewayServiceRecordParser.SERVICE_TYPE.trimEnd() ||
                name.isBlank() || queuedNames.contains(name) || queuedNames.size >= MAX_PENDING_SERVICES) return
            queuedNames.add(name)
            if (supportsModernNsdCallbacks()) {
                registerModernServiceInfoCallback(name, serviceInfo)
            } else {
                pending.addLast(serviceInfo)
                resolveNext()
            }
        }

        override fun onServiceLost(serviceInfo: NsdServiceInfo) {
            unregisterServiceInfoCallback(serviceInfo.serviceName.orEmpty())
        }

        override fun onDiscoveryStopped(serviceType: String) {
            running = false
            cleanupServiceInfoCallbacks()
        }

        override fun onStartDiscoveryFailed(serviceType: String, errorCode: Int) {
            starting = false
            running = false
            runCatching { onError("Local AutoMindAI discovery could not start ($errorCode).") }
            runCatching { manager.stopServiceDiscovery(this) }
        }

        override fun onStopDiscoveryFailed(serviceType: String, errorCode: Int) {
            runCatching { onError("Local AutoMindAI discovery could not stop ($errorCode).") }
        }
    }

    fun start() {
        if (running || starting) return
        if (manager == null) {
            onError("Android Network Service Discovery is unavailable.")
            return
        }
        pending.clear()
        queuedNames.clear()
        candidates.clear()
        activeResolveName = null
        starting = true
        runCatching {
            manager.discoverServices(
                LocalGatewayServiceRecordParser.SERVICE_TYPE,
                NsdManager.PROTOCOL_DNS_SD,
                discoveryListener
            )
        }.onFailure {
            starting = false
            running = false
            onError("Local AutoMindAI discovery failed to start.")
            return
        }
        handler.removeCallbacks(stopRunnable)
        handler.postDelayed(stopRunnable, DISCOVERY_WINDOW_MS)
    }

    private fun supportsModernNsdCallbacks(): Boolean =
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE &&
            SdkExtensions.getExtensionVersion(Build.VERSION_CODES.TIRAMISU) >= 7

    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    @RequiresExtension(extension = Build.VERSION_CODES.TIRAMISU, version = 7)
    private fun registerModernServiceInfoCallback(name: String, serviceInfo: NsdServiceInfo) {
        val nsdManager = manager ?: return
        val callback = object : NsdManager.ServiceInfoCallback {
            override fun onServiceUpdated(updatedInfo: NsdServiceInfo) {
                consumeServiceInfo(updatedInfo)
            }

            override fun onServiceLost() {
                unregisterServiceInfoCallback(name)
            }

            override fun onServiceInfoCallbackRegistrationFailed(errorCode: Int) {
                serviceInfoCallbacks.remove(name)
                queuedNames.remove(name)
            }

            override fun onServiceInfoCallbackUnregistered() {
                serviceInfoCallbacks.remove(name)
            }
        }
        serviceInfoCallbacks[name] = callback
        runCatching {
            nsdManager.registerServiceInfoCallback(serviceInfo, callbackExecutor, callback)
        }.onFailure {
            serviceInfoCallbacks.remove(name)
            queuedNames.remove(name)
        }
    }

    private fun unregisterServiceInfoCallback(name: String) {
        queuedNames.remove(name)
        val callback = serviceInfoCallbacks.remove(name) ?: return
        if (supportsModernNsdCallbacks()) {
            unregisterModernServiceInfoCallback(callback)
        }
    }

    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    @RequiresExtension(extension = Build.VERSION_CODES.TIRAMISU, version = 7)
    private fun unregisterModernServiceInfoCallback(callback: NsdManager.ServiceInfoCallback) {
        runCatching { manager?.unregisterServiceInfoCallback(callback) }
    }

    private fun cleanupServiceInfoCallbacks() {
        if (supportsModernNsdCallbacks()) {
            serviceInfoCallbacks.values.toList().forEach(::unregisterModernServiceInfoCallback)
        }
        serviceInfoCallbacks.clear()
        queuedNames.clear()
    }

    private fun consumeServiceInfo(serviceInfo: NsdServiceInfo) {
        val attributes = serviceInfo.attributes.mapValues { (_, bytes) ->
            bytes.toString(Charsets.UTF_8)
        }
        val candidate = LocalGatewayServiceRecordParser.parse(
            serviceType = serviceInfo.serviceType.orEmpty(),
            serviceName = serviceInfo.serviceName.orEmpty(),
            hostAddress = serviceHostAddress(serviceInfo),
            port = serviceInfo.port,
            attributes = attributes
        ) ?: return
        val previous = candidates[candidate.deviceId]
        val conflict = previous != null &&
            (previous.hostAddress != candidate.hostAddress ||
                previous.port != candidate.port ||
                previous.tlsSha256 != candidate.tlsSha256 ||
                previous.capabilities != candidate.capabilities)
        val result = candidate.copy(identityConflict = conflict || previous?.identityConflict == true)
        candidates[candidate.deviceId] = result
        runCatching { onCandidate(result) }
    }

    private fun serviceHostAddress(serviceInfo: NsdServiceInfo): String? {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            modernServiceHostAddress(serviceInfo)
        } else {
            legacyServiceHostAddress(serviceInfo)
        }
    }

    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    private fun modernServiceHostAddress(serviceInfo: NsdServiceInfo): String? =
        serviceInfo.hostAddresses.firstOrNull { it is Inet4Address }?.hostAddress

    @Suppress("DEPRECATION")
    private fun legacyServiceHostAddress(serviceInfo: NsdServiceInfo): String? =
        serviceInfo.host?.hostAddress

    @Suppress("DEPRECATION")
    private fun resolveNext() {
        if (!running || activeResolveName != null || pending.isEmpty() || manager == null) return
        val next = pending.removeFirst()
        activeResolveName = next.serviceName
        runCatching { manager.resolveService(next, resolveListener) }
            .onFailure {
                activeResolveName = null
                resolveNext()
            }
    }

    fun stop() {
        handler.removeCallbacks(stopRunnable)
        if ((!running && !starting) || manager == null) return
        running = false
        starting = false
        pending.clear()
        activeResolveName = null
        runCatching { manager.stopServiceDiscovery(discoveryListener) }
    }

    override fun close() {
        stop()
        queuedNames.clear()
        candidates.clear()
    }

    private companion object {
        const val DISCOVERY_WINDOW_MS = 15_000L
        const val MAX_PENDING_SERVICES = 64
    }
}
