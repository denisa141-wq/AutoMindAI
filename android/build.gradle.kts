buildscript {
    repositories {
        google()
        mavenCentral()
    }
    dependencies {
        // Pin the latest stable Kotlin Gradle Plugin used by AGP built-in Kotlin.
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.5.0")
    }
}

plugins {
    id("com.android.application") version "9.5.3" apply false
}
