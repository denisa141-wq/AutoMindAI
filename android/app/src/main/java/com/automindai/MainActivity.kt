package com.automindai

import android.app.Activity
import android.os.Bundle
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import com.automindai.ai.EncryptedAiSettings
import com.automindai.ai.FailoverChatClient
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.selectAndroidRuntimeProfile
import java.util.concurrent.Executors

class MainActivity : Activity() {
    private val executor = Executors.newSingleThreadExecutor()
    private lateinit var cloudUrl: EditText
    private lateinit var cloudModel: EditText
    private lateinit var apiKey: EditText
    private lateinit var localUrl: EditText
    private lateinit var localModel: EditText
    private lateinit var message: EditText
    private lateinit var output: TextView
    private lateinit var settings: EncryptedAiSettings

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = EncryptedAiSettings(this)
        val hardware = AndroidHardwareCollector.collect(this)
        val profile = hardware.selectAndroidRuntimeProfile()

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 32, 32, 32)
        }
        val scroll = ScrollView(this).apply { addView(root) }
        root.addView(TextView(this).apply {
            text = "AutoMindAI — Android AI"
            textSize = 22f
        })
        root.addView(TextView(this).apply {
            text = "API ${android.os.Build.VERSION.SDK_INT} • CPU ${hardware.logicalCpuCores} • RAM ${hardware.availableRamMb}/${hardware.totalRamMb} MB\nПрофиль: ${profile.tier} • Аватар: ${profile.avatarMode}\nGPU inference: не подтверждён"
            textSize = 14f
        })

        cloudUrl = field(root, "Cloud HTTPS URL", "https://api.openai.com/v1")
        cloudModel = field(root, "Cloud model", "gpt-4o-mini")
        apiKey = field(root, "Cloud API key (хранится в Android Keystore)", "")
        apiKey.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        localUrl = field(root, "Local OpenAI-compatible server (loopback only)", "http://127.0.0.1:11434/v1")
        localModel = field(root, "Local model", "qwen2.5:1.5b")
        message = field(root, "Сообщение", "")
        message.minLines = 2
        message.maxLines = 4

        val send = Button(this).apply { text = "Сохранить настройки и отправить" }
        root.addView(send)
        output = TextView(this).apply {
            text = "Облако используется первым. При ошибке выполняется попытка локального сервера. Для локального режима нужен запущенный на телефоне OpenAI-compatible inference server и загруженная модель."
            textSize = 15f
            setPadding(0, 24, 0, 16)
        }
        root.addView(output)
        send.setOnClickListener {
            val text = message.text.toString().trim()
            if (text.isEmpty()) {
                output.text = "Введите сообщение."
                return@setOnClickListener
            }
            send.isEnabled = false
            output.text = "Подключение к облачному ИИ…"
            val cloud = cloudUrl.text.toString().trim()
            val model = cloudModel.text.toString().trim()
            val key = apiKey.text.toString()
            val local = localUrl.text.toString().trim()
            val localName = localModel.text.toString().trim()
            executor.execute {
                val result = runCatching {
                    if (key.isNotBlank()) settings.saveApiKey(key)
                    val savedKey = runCatching { settings.readApiKey() }.getOrDefault("")
                    FailoverChatClient(
                        cloud, model, if (key.isNotBlank()) key else savedKey, local, localName
                    ).reply(text)
                }
                runOnUiThread {
                    send.isEnabled = true
                    output.text = result.fold(
                        { "Backend: ${it.backend}\n\n${it.text}" },
                        { "Оба backend недоступны:\n${it.message ?: "Неизвестная ошибка"}" }
                    )
                }
            }
        }
        setContentView(scroll)
    }

    private fun field(parent: LinearLayout, label: String, value: String): EditText {
        parent.addView(TextView(this).apply { text = label; textSize = 13f })
        return EditText(this).also {
            it.setSingleLine(true)
            it.setText(value)
            parent.addView(it)
        }
    }

    override fun onDestroy() {
        executor.shutdownNow()
        super.onDestroy()
    }
}
