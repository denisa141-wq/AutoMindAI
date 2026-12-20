package com.automindai

import android.app.Instrumentation
import android.content.Intent
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import androidx.test.ext.junit.runners.AndroidJUnit4

@RunWith(AndroidJUnit4::class)
class MainActivitySmokeTest {
    @Test
    fun mainScreenDiagnosticsAndSecureEndpointValidationWorkInOneSession() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val monitor = Instrumentation.ActivityMonitor(MainActivity::class.java.name, null, false)
        instrumentation.addMonitor(monitor)

        var activity: MainActivity? = null
        try {
            // startActivitySync() waits for the main looper to become completely idle.
            // That is unreliable on the headless CI emulator while Android services
            // and hardware telemetry are initializing. The monitor observes Activity
            // creation directly and lets the test proceed without an idle-queue wait.
            val launchIntent = Intent(instrumentation.targetContext, MainActivity::class.java)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            instrumentation.targetContext.startActivity(launchIntent)
            val launched = monitor.waitForActivityWithTimeout(45_000)
            assertNotNull("MainActivity was not created by the emulator", launched)
            activity = launched as MainActivity

            instrumentation.runOnMainSync {
                val current = activity!!
                val views = descendants(current.window.decorView)

                fun textView(text: String): TextView? =
                    views.filterIsInstance<TextView>().firstOrNull { it.text.toString() == text }

                assertNotNull("App title is missing", textView("AutoMindAI"))

                val endpoint = current.findViewById<EditText>(R.id.websocket_endpoint)
                val connect = current.findViewById<Button>(R.id.websocket_connect)
                val disconnect = current.findViewById<Button>(R.id.websocket_disconnect)
                val composer = current.findViewById<EditText>(R.id.composer_input)
                val send = current.findViewById<Button>(R.id.send_message)
                val speech = current.findViewById<Button>(R.id.speech_input)
                val output = current.findViewById<TextView>(R.id.assistant_output)
                val diagnosticsToggle = current.findViewById<Button>(R.id.diagnostics_toggle)
                val diagnostics = current.findViewById<TextView>(R.id.diagnostics_content)

                assertNotNull("WebSocket endpoint field is missing", endpoint)
                assertNotNull("Connect button is missing", connect)
                assertNotNull("Disconnect button is missing", disconnect)
                assertNotNull("Composer input is missing", composer)
                assertEquals("Скажите или введите запрос…", composer.hint.toString())
                assertNotNull("Send button is missing", send)
                assertNotNull("Speech input button is missing", speech)
                assertNotNull("Assistant output is missing", output)
                assertNotNull("Diagnostics toggle is missing", diagnosticsToggle)
                assertNotNull("Diagnostics content is missing", diagnostics)

                assertTrue("Diagnostics toggle did not handle click", diagnosticsToggle.performClick())
                assertEquals(View.VISIBLE, diagnostics.visibility)
                assertTrue("Diagnostics content is empty", diagnostics.text.isNotBlank())

                endpoint.setText("wss://")
                assertTrue("Connect button did not handle malformed secure URL", connect.performClick())
                assertEquals(
                    "Ошибка WebSocket:\nНекорректный WebSocket-адрес. Проверьте адрес сервера.",
                    output.text.toString()
                )

                endpoint.setText("http://example.invalid/ws")
                assertTrue("Connect button did not handle insecure URL", connect.performClick())
                assertEquals(
                    "Для защиты соединения используется только wss://. Настройте TLS на сервере.",
                    output.text.toString()
                )
            }
        } finally {
            instrumentation.removeMonitor(monitor)
            activity?.runOnUiThread { activity?.finish() }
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
