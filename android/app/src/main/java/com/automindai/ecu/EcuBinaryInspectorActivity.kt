package com.automindai.ecu

import com.automindai.R
import android.app.Activity
import android.content.Intent
import android.database.Cursor
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.io.IOException

/** Read-only ECU BIN inspection screen. It has no write, patch, flash or save operation. */
class EcuBinaryInspectorActivity : Activity() {
    private var primary: EcuBinaryInspector? = null
    private var secondary: EcuBinaryInspector? = null
    private lateinit var status: TextView
    private lateinit var output: TextView
    private lateinit var hexPattern: EditText
    private lateinit var offsetInput: EditText
    private lateinit var identifierPrefix: EditText
    private lateinit var tableColumns: EditText
    private lateinit var tableRows: EditText
    private lateinit var repeatBlockSize: EditText
    private lateinit var tableView: EcuTableView

    companion object {
        private const val OPEN_PRIMARY = 7201
        private const val OPEN_SECONDARY = 7202
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = "ECU BIN — read only"

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 16, 20, 20)
        }
        val scroll = ScrollView(this).apply { addView(root) }
        fun label(text: String, size: Float = 14f) {
            root.addView(TextView(this).apply { this.text = text; textSize = size; setPadding(0, 6, 0, 6) })
        }
        fun button(text: String, action: () -> Unit) {
            root.addView(Button(this).apply {
                this.text = text
                isAllCaps = false
                setOnClickListener { action() }
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        }
        fun field(hintText: String, default: String = ""): EditText {
            return EditText(this).also {
                it.hint = hintText
                it.setText(default)
                it.setSingleLine(true)
                root.addView(it, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
            }
        }

        label("ECU BINARY INSPECTOR • ТОЛЬКО ЧТЕНИЕ", 18f)
        label("Файл не изменяется. Запись, patch, flash и программирование ЭБУ отсутствуют.")
        status = TextView(this).apply { text = getString(R.string.ecu_binary_inspector_activity_12); textSize = 13f }
        root.addView(status)
        button("Открыть BIN / EEPROM") { openDocument(OPEN_PRIMARY) }
        button("Открыть второй BIN для сравнения") { openDocument(OPEN_SECONDARY) }

        label("HEX-поиск (например: 02 81 00)")
        hexPattern = field("HEX-последовательность")
        button("Найти HEX") { runSearch() }

        label("Адрес (десятичный или 0xHEX)")
        offsetInput = field("Смещение", "0")
        button("Показать HEX dump") { showDump() }

        label("Идентификаторы Bosch: 4 цифры префикса")
        identifierPrefix = field("0281 — HW, 1037 — SW", "0281")
        button("Найти идентификаторы") { findIdentifiers() }
        button("Найти ASCII-строки") { findStrings() }
        repeatBlockSize = field("Размер блока для поиска повторов", "16")
        button("Найти повторяющиеся блоки") { findRepeatedBlocks() }

        label("Предварительный просмотр сырых UInt16 Little Endian")
        tableColumns = field("Столбцы 1..32", "8")
        tableRows = field("Строки 1..32", "8")
        button("Показать U16LE таблицу") { showTable() }
        button("Переключить 2D / 3D wireframe") { toggleTableView() }
        button("Сравнить два BIN") { compareFiles() }

        output = TextView(this).apply {
            text = getString(R.string.ecu_binary_inspector_activity_11)
            textSize = 13f
            setTextIsSelectable(true)
            setPadding(0, 18, 0, 18)
        }
        root.addView(output)
        tableView = EcuTableView(this).apply { visibility = View.GONE }
        root.addView(tableView, LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, (260 * resources.displayMetrics.density).toInt()
        ))
        setContentView(scroll)
    }

    private fun openDocument(requestCode: Int) {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        runCatching { startActivityForResult(intent, requestCode) }
            .onFailure { output.text = getString(R.string.ecu_binary_inspector_activity_10, it.message ?: getString(R.string.ecu_binary_inspector_activity_09)) }
    }

    @Deprecated("Deprecated callback retained for minSdk 26")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK || data?.data == null) return
        val uri = data.data ?: return
        runCatching { loadReadOnly(uri) }
            .onSuccess { loaded ->
                if (requestCode == OPEN_PRIMARY) primary = loaded else if (requestCode == OPEN_SECONDARY) secondary = loaded
                refreshStatus()
                output.text = summary(loaded)
            }
            .onFailure { output.text = getString(R.string.ecu_binary_inspector_activity_08, it.message ?: getString(R.string.ecu_binary_inspector_activity_07)) }
    }

    private fun loadReadOnly(uri: Uri): EcuBinaryInspector {
        val name = displayName(uri)
        val input = contentResolver.openInputStream(uri) ?: throw IOException("Не удалось открыть файл для чтения")
        return input.use { stream -> EcuBinaryInspector.read(stream, name) }
    }

    private fun displayName(uri: Uri): String {
        var cursor: Cursor? = null
        return try {
            cursor = contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            if (cursor != null && cursor.moveToFirst()) cursor.getString(0) ?: "ecu.bin" else "ecu.bin"
        } catch (_: Exception) {
            "ecu.bin"
        } finally {
            cursor?.close()
        }
    }

    private fun refreshStatus() {
        val first = primary
        val second = secondary
        status.text = buildString {
            append(if (first == null) "BIN 1: не загружен" else "BIN 1: ${first.sourceName()} • ${first.size()} bytes")
            append("\n")
            append(if (second == null) "BIN 2: не загружен" else "BIN 2: ${second.sourceName()} • ${second.size()} bytes")
        }
    }

    private fun summary(file: EcuBinaryInspector): String = buildString {
        appendLine("Файл: ${file.sourceName()}")
        appendLine("Размер: ${file.size()} байт")
        appendLine("SHA-256: ${file.sha256()}")
        appendLine("Режим: только чтение")
        appendLine("\nПервые байты:")
        append(file.hexDump(0))
    }

    private fun runSearch() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        val offset = parseOffset()
        if (offset == null) return showMessage("Некорректный адрес")
        val pattern = hexPattern.text.toString()
        val found = file.findHex(pattern, offset)
        output.text = if (found >= 0) "Найдено смещение: 0x${found.toString(16).uppercase()} ($found)" else "Последовательность не найдена или HEX некорректен"
    }

    private fun showDump() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        val offset = parseOffset() ?: return showMessage("Некорректный адрес")
        output.text = file.hexDump(offset)
    }

    private fun findIdentifiers() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        runCatching { file.findIdentifiers(identifierPrefix.text.toString().trim()) }
            .onSuccess { output.text = if (it.isEmpty()) "Идентификаторы не найдены" else it.joinToString("\n") }
            .onFailure { output.text = "Префикс должен состоять из четырёх цифр" }
    }

    private fun findStrings() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        val strings = file.findAsciiStrings(4).take(100)
        output.text = if (strings.isEmpty()) "Печатные ASCII-строки не найдены" else strings.joinToString("\n") {
            "0x${it.offset.toString(16).uppercase()}: ${it.value}"
        }
    }

    private fun showTable() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        val offset = parseOffset() ?: return showMessage("Некорректный адрес")
        val columns = tableColumns.text.toString().toIntOrNull() ?: return showMessage("Некорректное число столбцов")
        val rows = tableRows.text.toString().toIntOrNull() ?: return showMessage("Некорректное число строк")
        val table = file.readU16LittleEndian(offset, columns, rows) ?: return showMessage("Таблица выходит за границы файла или размеры вне 1..32")
        tableView.show(table, false)
        tableView.visibility = View.VISIBLE
        output.text = buildString {
            appendLine("Сырой UInt16 LE • offset 0x${offset.toString(16).uppercase()}")
            table.forEach { row -> appendLine(row.joinToString("  ")) }
            append("Не применены factor, offset, signedness или A2L/DAMOS scaling.")
        }
    }

    private fun toggleTableView() {
        if (tableView.visibility != View.VISIBLE) return showMessage("Сначала постройте U16LE таблицу")
        tableView.setSurfaceMode(!tableView.isSurfaceMode)
        output.text = if (tableView.isSurfaceMode) "2D-таблица переключена в 3D wireframe (визуализация сырых значений)."
            else "3D wireframe переключён в 2D heatmap (визуализация сырых значений)."
    }

    private fun findRepeatedBlocks() {
        val file = primary ?: return showMessage("Сначала откройте BIN")
        val size = repeatBlockSize.text.toString().toIntOrNull()
            ?: return showMessage("Некорректный размер блока")
        runCatching { file.repeatedBlocks(size) }
            .onSuccess { result ->
                output.text = buildString {
                    appendLine("Повторяющиеся выровненные блоки по $size байт")
                    result.groups.take(100).forEach { offsets ->
                        appendLine(offsets.joinToString(", ") { "0x${it.toString(16).uppercase()}" })
                    }
                    appendLine("Проверено блоков: ${result.blocksScanned}")
                    if (result.groups.size > 100) appendLine("Показаны первые 100 групп.")
                    if (result.truncated) appendLine("Поиск ограничен защитным лимитом; результат частичный.")
                    if (result.groups.isEmpty()) append("Повторы не найдены.")
                }
            }
            .onFailure { output.text = getString(R.string.ecu_binary_inspector_activity_06) }
    }

    private fun compareFiles() {
        val first = primary ?: return showMessage("Откройте первый BIN")
        val second = secondary ?: return showMessage("Откройте второй BIN")
        val diff = first.compare(second)
        output.text = buildString {
            appendLine("Сравнение: ${first.sourceName()} ↔ ${second.sourceName()}")
            appendLine("Различающихся диапазонов: ${diff.totalRanges}")
            diff.ranges.take(200).forEach { range ->
                appendLine("0x${range.first.toString(16).uppercase()} .. 0x${range.last.toString(16).uppercase()}")
            }
            if (diff.ranges.size > 200) appendLine("Показаны первые 200 диапазонов.")
            if (diff.truncated) appendLine("Результат ограничен защитным лимитом; всего диапазонов: ${diff.totalRanges}")
            if (diff.totalRanges == 0) append("Файлы идентичны побайтно.")
        }
    }

    private fun parseOffset(): Int? {
        val value = offsetInput.text.toString().trim()
        return try {
            if (value.startsWith("0x", true)) value.substring(2).toLong(16)
                .takeIf { it in 0..Int.MAX_VALUE.toLong() }?.toInt()
            else value.toLong().takeIf { it in 0..Int.MAX_VALUE.toLong() }?.toInt()
        } catch (_: NumberFormatException) { null }
    }

    private fun showMessage(message: String) { output.text = message }
}
