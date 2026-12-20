package com.automindai

import android.view.View
import android.view.ViewGroup
import android.widget.EditText
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import androidx.test.rule.ActivityTestRule
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MainActivitySmokeTest {
    @get:Rule
    val activityRule = ActivityTestRule(MainActivity::class.java)

    // Inspect and drive the actual view hierarchy on the main thread. Espresso's
    // RootViewPicker requires window focus, which is not guaranteed by the
    // headless GitHub Actions emulator even when the Activity has been created.
    @Test
    fun mainScreenDiagnosticsAndSecureEndpointValidationWorkInOneSession() {
        InstrumentationRegistry.getInstrumentation().runOnMainSync {
            val activity = activityRule.activity
            val views = descendants(activity.window.decorView)

            fun textView(text: String): TextView? =
                views.filterIsInstance<TextView>().firstOrNull { it.text.toString() == text }

            fun editText(hint: String): EditText? =
                views.filterIsInstance<EditText>().firstOrNull { it.hint?.toString() == hint }

            assertNotNull("App title is missing", textView("AutoMindAI"))
            assertNotNull("Connect button is missing", textView("Подключить"))
            assertNotNull("Disconnect button is missing", textView("Отключить"))
            assertNotNull("Composer is missing", editText("Введите сообщение…"))
            assertNotNull("Send button is missing", textView("Отправить"))
            assertNotNull("Speech input button is missing", textView("Голосовой ввод"))

            val diagnosticsToggle = textView("Диагностика устройства  ▾")
            val diagnostics = views.filterIsInstance<TextView>()
                .firstOrNull { it.visibility == View.GONE && it.text.toString().contains("диагностических данных") }
            assertNotNull("Diagnostics toggle is missing", diagnosticsToggle)
            assertNotNull("Diagnostics content is missing", diagnostics)
            assertTrue("Diagnostics toggle did not handle click", diagnosticsToggle!!.performClick())
            assertEquals(View.VISIBLE, diagnostics!!.visibility)
            assertTrue(diagnostics.text.toString().contains("Android API:"))

            val endpoint = editText("wss://адрес-сервера/ws")
            val connect = textView("Подключить")
            // The output TextView is appended last by MainActivity.buildInterface().
            val output = views.filterIsInstance<TextView>().lastOrNull()
            assertNotNull("WebSocket endpoint field is missing", endpoint)
            assertNotNull("Connect button is missing", connect)
            assertNotNull("Output view is missing", output)

            endpoint!!.setText("wss://")
            assertTrue("Connect button did not handle malformed secure URL", connect!!.performClick())
            assertEquals(
                "Ошибка WebSocket:\\nНекорректный WebSocket-адрес. Проверьте адрес сервера.",
                output!!.text.toString()
            )

            endpoint.setText("http://example.invalid/ws")
            assertTrue("Connect button did not handle insecure URL", connect.performClick())
            assertEquals(
                "Для защиты соединения используется только wss://. Настройте TLS на сервере.",
                output.text.toString()
            )
        }
    }

    private fun descendants(root: View): List<View> {
        val result = mutableListOf(root)
        if (root is ViewGroup) {
            for (index in 0 until root.childCount) {
                result += descendants(root.getChildAt(index))
            }
        }
        return result
    }
}
