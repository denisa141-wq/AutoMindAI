package com.automindai.network

import androidx.core.content.edit
import com.automindai.R
import android.app.Activity
import android.os.Bundle
import android.text.InputType
import android.view.Gravity
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import com.automindai.AndroidDeviceIdentity
import com.automindai.AutoMindAIApplication
import com.automindai.DeviceFederationRuntime
import com.automindai.GatewayRoute
import com.automindai.GatewayRouteRole
import com.automindai.ai.EncryptedAiSettings

/** Pairing and route configuration surface for the federated installation network. */
class DeviceNetworkActivity : Activity() {
    private lateinit var identity: AndroidDeviceIdentity
    private lateinit var encryptedSettings: EncryptedAiSettings
    private lateinit var routePreferences: android.content.SharedPreferences
    private lateinit var tokenInput: EditText
    private lateinit var orchestratorEndpoint: EditText
    private lateinit var orchestratorId: EditText
    private lateinit var peerEndpoint: EditText
    private lateinit var peerId: EditText
    private lateinit var relayEndpoint: EditText
    private lateinit var relayId: EditText
    private lateinit var targetDeviceId: EditText
    private lateinit var status: TextView
    private lateinit var federation: DeviceFederationRuntime
    private var statusSubscription: AutoCloseable? = null
    private var errorSubscription: AutoCloseable? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        identity = AndroidDeviceIdentity(this)
        encryptedSettings = EncryptedAiSettings(this)
        routePreferences = getSharedPreferences(DeviceFederationRuntime.ROUTE_PREFERENCES, MODE_PRIVATE)
        federation = (application as AutoMindAIApplication).deviceFederation

        val scroll = ScrollView(this)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 24, 24, 24)
            setBackgroundColor(0xff101722.toInt())
        }
        scroll.addView(root)
        setContentView(scroll)

        text(root, "Сеть установок AutoMindAI", 24f, true)
        text(root, "Идентификатор этой установки", 13f, false)
        text(root, identity.getOrCreate(), 14f, true)
        text(root, "Маршруты подключения. Приоритет: DevAgent → прямой узел → relay.", 14f, false)
        text(
            root,
            "Автоматический поиск локальных шлюзов уже включён при запуске приложения. Обнаружение не выполняет pairing и не добавляет доверенные маршруты.",
            12f,
            false
        )
        val discover = Button(this).apply {
            text = getString(R.string.device_network_activity_05)
            isAllCaps = false
        }
        root.addView(discover, params())
        discover.setOnClickListener {
            status.text = getString(R.string.device_network_activity_04)
            federation.startLocalDiscovery()
        }

        orchestratorEndpoint = field(
            root, "WSS DevAgent / основной Gateway", "orchestrator_endpoint",
            "wss://host:port/device-gateway/ws", uri = true
        )
        orchestratorId = field(
            root, "Gateway Node ID основного узла", "orchestrator_id", "например, devagent-main"
        )
        peerEndpoint = field(
            root, "WSS прямого узла (резерв)", "peer_endpoint",
            "wss://host:port/device-gateway/ws", uri = true
        )
        peerId = field(
            root, "Gateway Node ID прямого узла", "peer_id", "например, desktop-peer"
        )
        relayEndpoint = field(
            root, "WSS резервного relay", "relay_endpoint",
            "wss://host:port/device-gateway/ws", uri = true
        )
        relayId = field(
            root, "Gateway Node ID relay", DeviceFederationRuntime.KEY_RELAY_ID,
            "например, relay-eu"
        )
        targetDeviceId = field(
            root, "Device ID целевого устройства для модулей",
            DeviceFederationRuntime.KEY_TARGET_DEVICE_ID, "например, desktop-office"
        )
        text(root, "Токен будет отправлен только на введённые WSS-адреса. Указывайте только доверенные Gateway.", 12f, false)
        tokenInput = EditText(this).apply {
            hint = "Bearer token от доверенного identity provider"
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            setTextColor(0xffffffff.toInt())
            setHintTextColor(0xff91a0b2.toInt())
        }
        root.addView(tokenInput, params())

        val save = Button(this).apply { text = "Сохранить настройки" }
        root.addView(save, params())
        save.setOnClickListener { saveSettings(); status.text = getString(R.string.device_network_activity_03) }

        val connect = Button(this).apply { text = "Подключиться к сети" }
        root.addView(connect, params())
        connect.setOnClickListener {
            saveSettings()
            val routes = configuredRoutes()
            val token = tokenInput.text.toString().ifBlank { encryptedSettings.readDeviceGatewayToken() }
            federation.connect(routes, token, identity.getOrCreate())
        }
        val disconnect = Button(this).apply { text = "Отключиться" }
        root.addView(disconnect, params())
        disconnect.setOnClickListener { federation.disconnect() }

        status = TextView(this).apply {
            text = getString(R.string.device_network_activity_02)
            textSize = 13f
            setTextColor(0xff91c7ff.toInt())
            setPadding(0, 20, 0, 12)
        }
        root.addView(status, params())
        statusSubscription = federation.observeStatus { value ->
            if (::status.isInitialized) status.text = value
        }
        errorSubscription = federation.observeErrors { value ->
            if (::status.isInitialized) status.text = getString(R.string.device_network_activity_01, value)
        }
    }

    private fun field(
        root: LinearLayout,
        label: String,
        key: String,
        hint: String,
        uri: Boolean = false
    ): EditText {
        text(root, label, 13f, false)
        return EditText(this).apply {
            this.hint = hint
            setText(routePreferences.getString(key, ""))
            setTextColor(0xffffffff.toInt())
            setHintTextColor(0xff91a0b2.toInt())
            inputType = if (uri) {
                InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            } else {
                InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_NORMAL
            }
            root.addView(this, params())
        }
    }

    private fun saveSettings() {
        routePreferences.edit {
            putString("orchestrator_endpoint", orchestratorEndpoint.text.toString().trim())
            putString("orchestrator_id", orchestratorId.text.toString().trim())
            putString("peer_endpoint", peerEndpoint.text.toString().trim())
            putString("peer_id", peerId.text.toString().trim())
            putString("relay_endpoint", relayEndpoint.text.toString().trim())
            putString("relay_id", relayId.text.toString().trim())
            putString(DeviceFederationRuntime.KEY_TARGET_DEVICE_ID, targetDeviceId.text.toString().trim())
        }
        tokenInput.text.toString().takeIf { it.isNotBlank() }?.let(encryptedSettings::saveDeviceGatewayToken)
        tokenInput.text.clear()
    }

    private fun configuredRoutes(): List<GatewayRoute> {
        val commonCapabilities = setOf("device.presence")
        return buildList {
            addRoute(orchestratorEndpoint, orchestratorId, GatewayRouteRole.ORCHESTRATOR, commonCapabilities)
            addRoute(peerEndpoint, peerId, GatewayRouteRole.DIRECT_PEER, commonCapabilities)
            addRoute(relayEndpoint, relayId, GatewayRouteRole.RELAY, commonCapabilities)
        }
    }

    private fun MutableList<GatewayRoute>.addRoute(
        endpoint: EditText, device: EditText, role: GatewayRouteRole, capabilities: Set<String>
    ) {
        val url = endpoint.text.toString().trim()
        val id = device.text.toString().trim()
        if (url.isNotBlank() && id.isNotBlank()) {
            // Explicitly configured endpoints plus a server-issued pairing token are required.
            add(GatewayRoute(url, role, id, trusted = true, healthy = true, capabilities = capabilities))
        }
    }

    private fun text(root: LinearLayout, value: String, size: Float, bold: Boolean) {
        root.addView(TextView(this).apply {
            text = value
            textSize = size
            setTextColor(0xffffffff.toInt())
            if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
            setPadding(0, 8, 0, 8)
        }, params())
    }

    private fun params() = LinearLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT
    ).apply { bottomMargin = 8 }

    override fun onDestroy() {
        statusSubscription?.close()
        errorSubscription?.close()
        super.onDestroy()
    }
}
