package com.automindai

import android.content.Intent
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.test.platform.app.InstrumentationRegistry
import androidx.test.runner.lifecycle.ActivityLifecycleCallback
import androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry
import androidx.test.runner.lifecycle.Stage
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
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
        val lifecycleMonitor = ActivityLifecycleMonitorRegistry.getInstance()
        val activityReady = CountDownLatch(1)
        val launchedActivity = AtomicReference<MainActivity?>()
        val lifecycleCallback = ActivityLifecycleCallback { candidate, stage ->
            if (candidate is MainActivity && stage in setOf(Stage.CREATED, Stage.STARTED, Stage.RESUMED)) {
                if (launchedActivity.compareAndSet(null, candidate)) {
                    activityReady.countDown()
                }
            }
        }
        lifecycleMonitor.addLifecycleCallback(lifecycleCallback)

        var activity: MainActivity? = null
        try {
            // Observe AndroidX lifecycle events directly. ActivityMonitor can miss
            // starts initiated through targetContext on slow headless/TCG devices:
            // PRE_ON_CREATE is emitted but waitForActivityWithTimeout may still return
            // null even though the Activity is subsequently created and resumed.
            val launchIntent = Intent(instrumentation.targetContext, MainActivity::class.java)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            instrumentation.targetContext.startActivity(launchIntent)
            assertTrue(
                "MainActivity did not reach CREATED/STARTED/RESUMED",
                activityReady.await(90, TimeUnit.SECONDS)
            )
            activity = launchedActivity.get()
            assertNotNull("MainActivity lifecycle callback returned no Activity", activity)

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
                val backgroundVoice = views.filterIsInstance<Button>().firstOrNull {
                    it.text.toString() == "Запустить фоновый голосовой режим"
                }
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
                assertNotNull("Background voice action is missing", backgroundVoice)
                assertTrue("Background voice action must be enabled", backgroundVoice!!.isEnabled)
                val previousOutput = output.text.toString()
                assertTrue("Background voice button did not dispatch its click", backgroundVoice.performClick())
                val pendingField = MainActivity::class.java
                    .getDeclaredField("backgroundVoiceStartPending")
                    .apply { isAccessible = true }
                val startupPending = pendingField.getBoolean(current)
                assertTrue(
                    "Background voice click did not enter its permission/startup flow",
                    startupPending || output.text.toString() != previousOutput
                )
                assertTrue(
                    "Background voice still reports itself disabled",
                    !output.text.toString().contains("временно отключён", ignoreCase = true)
                )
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
            lifecycleMonitor.removeLifecycleCallback(lifecycleCallback)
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
