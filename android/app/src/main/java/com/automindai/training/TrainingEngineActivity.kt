package com.automindai.training

import android.app.Activity
import android.os.Bundle
import android.view.Gravity
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView
import com.automindai.ai.EncryptedAiSettings
import org.json.JSONObject
import java.util.concurrent.Executors

/** User-facing dataset, SFT/DPO job and model-registry view for the optional gateway. */
class TrainingEngineActivity : Activity() {
    private val worker = Executors.newSingleThreadExecutor()
    private lateinit var endpoint: EditText
    private lateinit var token: EditText
    private lateinit var datasetPicker: Spinner
    private lateinit var status: TextView
    private lateinit var registry: TextView
    private lateinit var jobStatus: TextView
    private lateinit var startTrainingButton: Button
    private lateinit var refreshJobButton: Button
    private lateinit var settings: EncryptedAiSettings
    private val statePreferences by lazy {
        getSharedPreferences(STATE_PREFERENCES, MODE_PRIVATE)
    }
    private var datasets: List<TrainingDataset> = emptyList()
    private var latestHealth: JSONObject? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = EncryptedAiSettings(this)
        val primary = getColor(com.automindai.R.color.automind_text_primary)
        val secondary = getColor(com.automindai.R.color.automind_text_secondary)
        val accent = getColor(com.automindai.R.color.automind_accent_bright)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(22, 24, 22, 24)
            setBackgroundColor(getColor(com.automindai.R.color.automind_background))
        }
        fun label(value: String, size: Float = 14f) {
            root.addView(TextView(this).apply {
                text = value
                textSize = size
                setTextColor(primary)
                setPadding(0, 8, 0, 8)
            })
        }
        label("Training Engine · SFT / DPO", 23f)
        label("Gateway выполняет обучение на отдельном сервере. Телефон не передаёт историю диалогов и не загружает веса модели.")
        endpoint = EditText(this).apply {
            hint = "https://training.example.com"
            setSingleLine(true)
            setText(settings.readTrainingGatewayUrl())
            setTextColor(primary)
        }
        root.addView(endpoint)
        token = EditText(this).apply {
            hint = "Training API key (хранится в Android Keystore)"
            setSingleLine(true)
            inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
            setTextColor(primary)
        }
        root.addView(token)
        root.addView(Button(this).apply {
            text = "Сохранить подключение"
            isAllCaps = false
            setOnClickListener {
                val value = endpoint.text.toString().trim()
                val error = TrainingEngineEndpointPolicy.validateBaseUrl(value)
                if (error != null) {
                    status.text = error
                    return@setOnClickListener
                }
                settings.saveTrainingGatewayUrl(value)
                if (token.text.isNotEmpty()) settings.saveTrainingGatewayToken(token.text.toString())
                token.text.clear()
                status.text = "Настройки сохранены. Нажмите «Обновить данные»."
            }
        })

        label("Проверенные наборы данных")
        datasetPicker = Spinner(this)
        root.addView(datasetPicker)
        startTrainingButton = Button(this).apply {
            text = "Запустить SFT / DPO"
            isAllCaps = false
            isEnabled = false
            setOnClickListener { startTraining() }
        }
        root.addView(startTrainingButton)

        root.addView(Button(this).apply {
            text = "Обновить gateway и реестр моделей"
            isAllCaps = false
            setOnClickListener { refreshGateway() }
        })
        refreshJobButton = Button(this).apply {
            text = "Проверить последнюю задачу"
            isAllCaps = false
            isEnabled = statePreferences.getString(KEY_LAST_JOB, null).orEmpty().isNotBlank()
            setOnClickListener { refreshLastJob() }
        }
        root.addView(refreshJobButton)

        status = TextView(this).apply {
            text = "Состояние ещё не проверено."
            textSize = 14f
            setTextColor(accent)
            setPadding(0, 16, 0, 12)
        }
        root.addView(status)
        registry = TextView(this).apply {
            text = "Реестр моделей: нет данных."
            textSize = 13f
            setTextColor(secondary)
        }
        root.addView(registry)
        jobStatus = TextView(this).apply {
            text = "Последняя задача: нет данных."
            textSize = 13f
            setTextColor(secondary)
            setPadding(0, 14, 0, 12)
        }
        root.addView(jobStatus)
        root.addView(TextView(this).apply {
            text = "Доступны только серверные synthetic-наборы, прошедшие проверку происхождения и SHA-256; eval.jsonl скрыт и используется только как независимая проверка. Успешная SFT/DPO-задача создаёт кандидата, но не активирует веса автоматически. Для активации требуется отдельная подпись владельца."
            textSize = 12f
            setTextColor(secondary)
            setPadding(0, 18, 0, 12)
        })
        root.addView(Button(this).apply {
            text = "Назад"
            isAllCaps = false
            gravity = Gravity.CENTER
            setOnClickListener { finish() }
        })
        setContentView(ScrollView(this).apply { addView(root) })
        if (settings.readTrainingGatewayUrl().isNotBlank()) refreshGateway()
    }

    private fun createClient(): TrainingEngineClient =
        TrainingEngineClient(settings.readTrainingGatewayUrl(), settings.readTrainingGatewayToken())

    private fun refreshGateway() {
        val base = settings.readTrainingGatewayUrl()
        if (base.isBlank()) {
            status.text = "Сначала укажите и сохраните URL Training Gateway."
            return
        }
        status.text = "Проверка Training Gateway…"
        worker.execute {
            try {
                val client = createClient()
                val health = client.health()
                val datasetResult = runCatching { client.datasets() }
                val versionResult = runCatching { client.versions() }
                val lastJobId = statePreferences.getString(KEY_LAST_JOB, null).orEmpty()
                val lastJob = if (lastJobId.isNotBlank()) runCatching { client.job(lastJobId) }.getOrNull() else null
                val lines = buildString {
                    append("Gateway: ").append(if (health.optBoolean("ok")) "доступен" else "ошибка").append('\n')
                    append("SFT CPU: ").append(if (health.optBoolean("cpu_training_enabled")) "готов" else "не готов").append('\n')
                    append("DPO CPU: ").append(if (health.optBoolean("dpo_cpu_training_enabled")) "готов" else "не готов").append('\n')
                    append("QLoRA: ").append(if (health.optBoolean("qlora_enabled")) "готов" else "не готов").append('\n')
                    append("Причина: ").append(health.optString("reason", "не указана"))
                    datasetResult.exceptionOrNull()?.let {
                        append("\nНаборы данных: недоступны (").append(it.message ?: "ошибка").append(')')
                    }
                }
                val registryText = buildString {
                    val versions = versionResult.getOrNull()?.optJSONArray("versions")
                    append("Версии в реестре: ").append(versions?.length() ?: 0)
                    if (versions != null) for (index in 0 until versions.length()) {
                        append("\n• ").append(versions.optString(index))
                    }
                    versionResult.exceptionOrNull()?.let {
                        append("\nРеестр недоступен: ").append(it.message ?: "ошибка")
                    }
                }
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        latestHealth = health
                        status.text = lines
                        registry.text = registryText
                        renderDatasets(datasetResult.getOrDefault(emptyList()))
                        if (lastJob != null) renderJob(lastJob)
                        updateTrainingButton()
                    }
                }
            } catch (error: Exception) {
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        latestHealth = null
                        startTrainingButton.isEnabled = false
                        status.text = "Проверка не пройдена: ${error.message ?: error.javaClass.simpleName}"
                        registry.text = "Реестр недоступен."
                    }
                }
            }
        }
    }

    private fun renderDatasets(nextDatasets: List<TrainingDataset>) {
        datasets = nextDatasets
        val labels = if (datasets.isEmpty()) {
            listOf("Нет проверенных synthetic-наборов данных")
        } else {
            datasets.map(TrainingDataset::displayLabel)
        }
        datasetPicker.adapter = ArrayAdapter(
            this,
            android.R.layout.simple_spinner_item,
            labels
        ).also { it.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item) }
        datasetPicker.isEnabled = datasets.isNotEmpty()
        updateTrainingButton()
    }

    private fun updateTrainingButton() {
        val selected = datasets.getOrNull(datasetPicker.selectedItemPosition)
        val health = latestHealth
        val ready = when (selected?.type) {
            "sft" -> health?.optBoolean("cpu_training_enabled") == true
            "dpo" -> health?.optBoolean("dpo_cpu_training_enabled") == true
            else -> false
        }
        startTrainingButton.isEnabled = selected != null && ready
    }

    private fun startTraining() {
        val dataset = datasets.getOrNull(datasetPicker.selectedItemPosition)
        if (dataset == null) {
            status.text = "Нет проверенного набора данных для обучения."
            return
        }
        startTrainingButton.isEnabled = false
        status.text = "Отправка задания ${dataset.type.uppercase()}…"
        worker.execute {
            try {
                val client = createClient()
                val jobId = client.startTraining(dataset)
                statePreferences.edit().putString(KEY_LAST_JOB, jobId).apply()
                val job = runCatching { client.job(jobId) }.getOrNull()
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        refreshJobButton.isEnabled = true
                        status.text = "Задание создано: $jobId"
                        if (job != null) renderJob(job) else jobStatus.text = "Задача $jobId создана; обновите её статус."
                        updateTrainingButton()
                    }
                }
            } catch (error: Exception) {
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        status.text = "Задание не запущено: ${error.message ?: error.javaClass.simpleName}"
                        updateTrainingButton()
                    }
                }
            }
        }
    }

    private fun refreshLastJob() {
        val jobId = statePreferences.getString(KEY_LAST_JOB, null).orEmpty()
        if (jobId.isBlank()) {
            jobStatus.text = "Последняя задача не найдена."
            refreshJobButton.isEnabled = false
            return
        }
        refreshJobButton.isEnabled = false
        jobStatus.text = "Проверка задачи $jobId…"
        worker.execute {
            try {
                val job = createClient().job(jobId)
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        renderJob(job)
                        refreshJobButton.isEnabled = true
                    }
                }
            } catch (error: Exception) {
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        jobStatus.text = "Статус задачи недоступен: ${error.message ?: error.javaClass.simpleName}"
                        refreshJobButton.isEnabled = true
                    }
                }
            }
        }
    }

    private fun renderJob(job: JSONObject) {
        val id = job.optString("job_id", "unknown")
        val state = job.optString("status", "unknown")
        val progress = job.optInt("progress", -1)
        jobStatus.text = buildString {
            append("Задача: ").append(id)
            append("\nСостояние: ").append(state)
            if (progress in 0..100) append("\nПрогресс: ").append(progress).append('%')
            val version = job.optString("version", "")
            if (version.isNotBlank()) {
                append("\nКандидат: ").append(version)
                append("\nHoldout: ").append(if (job.optBoolean("holdout_passed")) "пройден" else "не подтверждён")
                append("\nАктивация: требуется подпись владельца")
            }
            val error = job.optString("error", "")
            if (error.isNotBlank()) append("\nОшибка: ").append(error.take(240))
        }
    }

    override fun onDestroy() {
        worker.shutdownNow()
        super.onDestroy()
    }

    companion object {
        private const val STATE_PREFERENCES = "training_engine_state"
        private const val KEY_LAST_JOB = "last_job_id"
    }
}
