package com.automindai

import android.app.Activity
import android.os.Bundle
import android.view.Gravity
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/**
 * Honest feature information screen for modules that do not yet have a complete workflow.
 * This prevents navigation from silently landing on a placeholder or claiming a feature works.
 */
class AndroidModuleInfoActivity : Activity() {

    companion object {
        const val EXTRA_MODULE_ID = "com.automindai.extra.MODULE_ID"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val moduleId = intent.getStringExtra(EXTRA_MODULE_ID).orEmpty()
        val module = AndroidModuleRegistry.find(moduleId)

        val background = getColor(R.color.automind_background)
        val surface = getColor(R.color.automind_surface)
        val primary = getColor(R.color.automind_text_primary)
        val secondary = getColor(R.color.automind_text_secondary)
        val accent = getColor(R.color.automind_accent_bright)
        val stateColor = when (module?.state) {
            AndroidModuleState.READY -> getColor(R.color.automind_success)
            AndroidModuleState.PARTIAL -> accent
            AndroidModuleState.INTEGRATION_REQUIRED -> getColor(R.color.automind_warning)
            AndroidModuleState.PLANNED, null -> secondary
        }

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(22, 24, 22, 24)
            setBackgroundColor(background)
        }
        val title = TextView(this).apply {
            text = module?.title ?: "Раздел не найден"
            textSize = 24f
            setTextColor(primary)
            setTypeface(typeface, android.graphics.Typeface.BOLD)
        }
        content.addView(title)

        val state = TextView(this).apply {
            text = module?.let { AndroidModuleRegistry.stateLabel(it.state) } ?: "НЕИЗВЕСТНЫЙ МОДУЛЬ"
            textSize = 12f
            setTextColor(stateColor)
            setPadding(0, 12, 0, 16)
        }
        content.addView(state)

        val description = TextView(this).apply {
            text = module?.description
                ?: "Запрошенный модуль отсутствует в реестре Android-приложения."
            textSize = 16f
            setTextColor(primary)
            setPadding(0, 0, 0, 18)
        }
        content.addView(description)

        val explanation = TextView(this).apply {
            text = when (module?.state) {
                AndroidModuleState.READY -> "Основной пользовательский сценарий этого раздела доступен."
                AndroidModuleState.PARTIAL -> "Часть функций уже реализована. Остальные будут подключаться без удаления существующих модулей."
                AndroidModuleState.INTEGRATION_REQUIRED -> "Требуется подключить backend, хранилище или защищённый транспорт. Функция пока не считается готовой."
                AndroidModuleState.PLANNED, null -> "Рабочий экран ещё не реализован. Этот статус не означает, что функция уже работает."
            }
            textSize = 14f
            setTextColor(secondary)
        }
        content.addView(explanation)

        val close = TextView(this).apply {
            text = "Назад"
            textSize = 16f
            gravity = Gravity.CENTER
            setTextColor(primary)
            setPadding(16, 14, 16, 14)
            setBackground(android.graphics.drawable.GradientDrawable().apply {
                setColor(surface)
                setStroke(1, accent)
                cornerRadius = 18f
            })
            setOnClickListener { finish() }
        }
        content.addView(close, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply { topMargin = 24 })

        setContentView(ScrollView(this).apply {
            isFillViewport = true
            addView(content)
        })
    }
}
