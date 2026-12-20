package com.automindai

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.rule.ActivityTestRule
import androidx.test.espresso.Espresso.onView
import androidx.test.espresso.action.ViewActions.click
import androidx.test.espresso.action.ViewActions.closeSoftKeyboard
import androidx.test.espresso.action.ViewActions.replaceText
import androidx.test.espresso.action.ViewActions.scrollTo
import androidx.test.espresso.assertion.ViewAssertions.matches
import androidx.test.espresso.matcher.ViewMatchers.isDisplayed
import androidx.test.espresso.matcher.ViewMatchers.withHint
import androidx.test.espresso.matcher.ViewMatchers.withText
import org.hamcrest.Matchers.containsString
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MainActivitySmokeTest {
    @get:Rule
    val activityRule = ActivityTestRule(MainActivity::class.java)

    // Keep the smoke journey in one Activity launch. The hosted headless AVD
    // intermittently loses window focus while ActivityTestRule tears down and
    // recreates the Activity between separate @Test methods.
    @Test
    fun mainScreenDiagnosticsAndSecureEndpointValidationWorkInOneSession() {
        onView(withText("AutoMindAI")).check(matches(isDisplayed()))
        onView(withText("Подключить")).check(matches(isDisplayed()))
        onView(withText("Отключить")).check(matches(isDisplayed()))
        onView(withHint("Введите сообщение…")).check(matches(isDisplayed()))
        onView(withText("Отправить")).check(matches(isDisplayed()))
        onView(withText("Голосовой ввод")).check(matches(isDisplayed()))

        onView(withText("Диагностика устройства  ▾"))
            .perform(scrollTo())
            .check(matches(isDisplayed()))
            .perform(click())
        onView(withText(containsString("Android API:")))
            .perform(scrollTo())
            .check(matches(isDisplayed()))

        onView(withHint("wss://адрес-сервера/ws"))
            .perform(scrollTo(), replaceText("wss://"), closeSoftKeyboard())
        onView(withText("Подключить")).perform(scrollTo(), click())
        onView(withText(containsString("Некорректный WebSocket-адрес. Проверьте адрес сервера.")))
            .perform(scrollTo())
            .check(matches(isDisplayed()))

        onView(withHint("wss://адрес-сервера/ws"))
            .perform(scrollTo(), replaceText("http://example.invalid/ws"), closeSoftKeyboard())
        onView(withText("Подключить")).perform(scrollTo(), click())
        onView(withText(containsString("Для защиты соединения используется только wss://")))
            .perform(scrollTo())
            .check(matches(isDisplayed()))
    }
}
