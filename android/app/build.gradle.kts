import java.io.File

plugins {
    id("com.android.application")
}

val autoMindAiVersionName = "0.4.1"
val autoMindAiRoot = rootProject.projectDir.parentFile
val autoMindAiOs = System.getProperty("os.name").lowercase()
val autoMindAiHome = File(System.getProperty("user.home"))
val autoMindAiDefaultRegistry = when {
    autoMindAiOs.contains("win") -> File(System.getenv("APPDATA") ?: File(autoMindAiHome, "AppData/Roaming").path, "AutoMindAI/build-artifacts")
    autoMindAiOs.contains("mac") -> File(autoMindAiHome, "Library/Application Support/AutoMindAI/build-artifacts")
    else -> File(System.getenv("XDG_DATA_HOME") ?: File(autoMindAiHome, ".local/share").path, "automindai/build-artifacts")
}
val autoMindAiRegistryDir = providers.environmentVariable("AUTOMINDAI_ARTIFACT_REGISTRY_DIR")
    .orElse(providers.gradleProperty("automindaiArtifactRegistryDir"))
    .orElse(autoMindAiDefaultRegistry.absolutePath)

fun runAutoMindAiRegistryCommand(arguments: List<String>): String? {
    val script = File(autoMindAiRoot, "tools/artifact_registry.py")
    if (!script.isFile) {
        logger.warn("AutoMindAI artifact registry script is missing: ${script.absolutePath}")
        return null
    }
    return try {
        val python = if (autoMindAiOs.contains("win")) "python" else "python3"
        val command = listOf(python, script.absolutePath, "--registry-dir", autoMindAiRegistryDir.get()) + arguments
        val process = ProcessBuilder(command).directory(autoMindAiRoot).redirectError(ProcessBuilder.Redirect.INHERIT).start()
        val output = process.inputStream.bufferedReader(Charsets.UTF_8).use { it.readText() }
        val exitCode = process.waitFor()
        if (exitCode != 0) {
            logger.warn("AutoMindAI artifact registry command failed with exit code $exitCode")
            null
        } else output.trim()
    } catch (error: Exception) {
        logger.warn("AutoMindAI artifact registry is unavailable: ${error.message}")
        null
    }
}

fun beginAutoMindAiBuild(channel: String): String? {
    val sourceRevision = System.getenv("AUTOMINDAI_SOURCE_REVISION") ?: "workspace"
    val output = runAutoMindAiRegistryCommand(listOf(
        "begin-build", "--platform", "android", "--version", autoMindAiVersionName,
        "--channel", channel, "--source-revision", sourceRevision
    )) ?: return null
    return Regex("\"build_id\"\\s*:\\s*\"([a-f0-9]+)\"").find(output)?.groupValues?.get(1)
        ?: run { logger.warn("AutoMindAI registry returned an invalid build ticket"); null }
}

fun taskProducedOrRestoredOutputs(state: org.gradle.api.tasks.TaskState): Boolean {
    // Gradle labels build-cache restoration as FROM-CACHE; unlike UP-TO-DATE,
    // this invocation materializes outputs in the current build directory.
    val restoredFromCache = state.skipped && !state.upToDate && !state.noSource &&
        state.skipMessage?.contains("FROM-CACHE", ignoreCase = true) == true
    return state.didWork || restoredFromCache
}

fun finishAutoMindAiBuild(buildId: String?, status: String) {
    if (buildId == null) return
    runAutoMindAiRegistryCommand(listOf("finish-build", "--build-id", buildId, "--status", status))
}

fun registerAutoMindAiArtifact(artifact: File, validation: String, channel: String, buildId: String?): Boolean {
    if (buildId == null) {
        logger.warn("Skipping AutoMindAI artifact registration: no build ticket was reserved")
        return false
    }
    if (!artifact.isFile || artifact.length() <= 0L) {
        logger.warn("AutoMindAI artifact is missing or empty: ${artifact.absolutePath}")
        return false
    }
    val sourceRevision = System.getenv("AUTOMINDAI_SOURCE_REVISION") ?: "workspace"
    val command = listOf(
        "register", "--file", artifact.absolutePath, "--platform", "android",
        "--version", autoMindAiVersionName, "--channel", channel,
        "--build-id", buildId, "--source-revision", sourceRevision, "--validation", validation
    )
    return runAutoMindAiRegistryCommand(command) != null
}

val autoMindAiShallowGitCheckout = providers.exec {
    commandLine("git", "rev-parse", "--is-shallow-repository")
}.standardOutput.asText.get().trim() == "true"
check(!autoMindAiShallowGitCheckout) {
    "AutoMindAI Android versionCode requires complete Git history; configure actions/checkout with fetch-depth: 0."
}

android {
    namespace = "com.automindai"
    // Android API 37 is published as SDK platform 37.0. Pin the minor API
    // explicitly so AGP resolves platforms/android-37.0 rather than android-37.
    compileSdk {
        version = release(37) {
            minorApiLevel = 0
        }
    }
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "com.automindai"
        minSdk = 26
        targetSdk = 37
        // A PR preview reserves exactly the next mainline number. After squash
        // merge, the main build gets that same versionCode rather than a lower one.
        val gitHead = providers.exec { commandLine("git", "rev-parse", "HEAD") }
            .standardOutput.asText.get().trim()
        val mainHead = providers.exec { commandLine("git", "rev-parse", "--verify", "origin/main^{commit}") }
            .standardOutput.asText.get().trim()
        val versionBase = if (gitHead == mainHead) "HEAD" else "origin/main"
        val versionOffset = if (gitHead == mainHead) 0 else 1
        val mainlineVersionCode = providers.exec {
            commandLine("git", "rev-list", "--count", versionBase)
        }.standardOutput.asText.get().trim().toInt()
        versionCode = mainlineVersionCode + versionOffset
        versionName = autoMindAiVersionName
        versionNameSuffix = "+" + providers.exec { commandLine("git", "rev-parse", "--short", "HEAD") }
            .standardOutput.asText.get().trim()
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        ndk {
            // arm64-v8a is the production device ABI; x86_64 is required by the
            // GitHub Actions Android emulator used for connected instrumentation tests.
            abiFilters += listOf("arm64-v8a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++17", "-O2")
                arguments += listOf("-DANDROID_STL=c++_shared")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    testOptions {
        unitTests.isReturnDefaultValues = true
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.20.0")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.json:json:20261213")
    implementation("com.squareup.okhttp3:okhttp:5.5.1")
    implementation("androidx.documentfile:documentfile:1.1.0")
    // GameActivity 4.4.0 declares AppCompatActivity as its superclass in its AAR,
    // but does not publish AppCompat as a Maven transitive dependency.
    implementation("androidx.appcompat:appcompat:1.8.0")
    // Optional Bevy/Rust avatar preview Activity; the main Kotlin/Filament screen remains the fallback.
    implementation("androidx.games:games-activity:4.4.2")
    // Native Android 3D avatar renderer. The GLB assets keep the canonical
    // Meta MHR skeleton, skin weights and native facial morph targets.
    implementation("com.google.android.filament:filament-android:1.75.0")
    implementation("com.google.android.filament:gltfio-android:1.75.0")
    implementation("com.google.android.filament:filament-utils-android:1.75.0")
// AutoMindAI Stage29 integration: WorkManager runtime
    implementation("androidx.work:work-runtime:2.12.0")
    androidTestImplementation("androidx.test:runner:1.7.0")
    androidTestImplementation("androidx.test.ext:junit:1.3.0")
    androidTestImplementation("androidx.test:rules:1.7.0")
    androidTestImplementation("androidx.test.espresso:espresso-core:3.7.0")
}


// Build tickets are reserved only when Gradle actually executes the assemble task.
// UP-TO-DATE tasks have didWork=false and must never re-register an old output file.
var debugApkBuildId: String? = null
var releaseApkBuildId: String? = null
var releaseAabBuildId: String? = null
var debugPublishBuildId: String? = null
var releaseApkPublishBuildId: String? = null
var releaseAabPublishBuildId: String? = null

val reserveDebugApkBuildTicket = tasks.register("reserveDebugApkBuildTicket") {
    doLast { debugApkBuildId = beginAutoMindAiBuild("debug-apk") }
}
val reserveReleaseApkBuildTicket = tasks.register("reserveReleaseApkBuildTicket") {
    doLast { releaseApkBuildId = beginAutoMindAiBuild("release-apk") }
}
val reserveReleaseAabBuildTicket = tasks.register("reserveReleaseAabBuildTicket") {
    doLast { releaseAabBuildId = beginAutoMindAiBuild("release-aab") }
}

val registerDebugApkArtifact = tasks.register("registerDebugApkArtifact") {
    doLast {
        val packaging = tasks.named("packageDebug").get().state
        if (packaging.failure != null) {
            finishAutoMindAiBuild(debugApkBuildId, "failed")
            logger.warn("Skipping debug APK registration because packageDebug failed; current release is unchanged.")
            return@doLast
        }
        if (!taskProducedOrRestoredOutputs(packaging)) {
            finishAutoMindAiBuild(debugApkBuildId, "cancelled")
            logger.lifecycle("Debug APK registration skipped: packageDebug was UP-TO-DATE or skipped without restored outputs.")
            return@doLast
        }
        registerAutoMindAiArtifact(file("$buildDir/outputs/apk/debug/app-debug.apk"), "pending", "debug-apk", debugApkBuildId)
    }
}
// AGP's assembleDebug is an aggregate DefaultTask with no outputs. Hook the
// packaging task that actually materializes app-debug.apk so its TaskState
// reflects whether this invocation produced or restored the artifact.
tasks.configureEach {
    if (name == "packageDebug") {
        dependsOn(reserveDebugApkBuildTicket)
        finalizedBy(registerDebugApkArtifact)

        // Artifact verification must never relabel a pre-existing APK with the
        // current source revision. Force the packaging task to execute in this
        // invocation and prevent a stale package output from being restored from
        // the Gradle build cache.
        val verifyRequested = gradle.startParameter.taskNames.any {
            it.substringAfterLast(':') == "verifyAndPublishDebugApkArtifact"
        }
        if (verifyRequested) {
            outputs.upToDateWhen { false }
            outputs.cacheIf("Verified debug APKs must be packaged in this invocation") { false }
        }
    }
}

val registerReleaseApkArtifact = tasks.register("registerReleaseApkArtifact") {
    doLast {
        val packaging = tasks.named("packageRelease").get().state
        if (packaging.failure != null) {
            finishAutoMindAiBuild(releaseApkBuildId, "failed")
            logger.warn("Skipping release APK registration because packageRelease failed; current release is unchanged.")
            return@doLast
        }
        if (!taskProducedOrRestoredOutputs(packaging)) {
            finishAutoMindAiBuild(releaseApkBuildId, "cancelled")
            logger.lifecycle("Release APK registration skipped: packageRelease was UP-TO-DATE or skipped without restored outputs.")
            return@doLast
        }
        registerAutoMindAiArtifact(file("$buildDir/outputs/apk/release/app-release.apk"), "pending", "release-apk", releaseApkBuildId)
    }
}
tasks.configureEach {
    if (name == "packageRelease") {
        dependsOn(reserveReleaseApkBuildTicket)
        finalizedBy(registerReleaseApkArtifact)
    }
}

val registerReleaseAabArtifact = tasks.register("registerReleaseAabArtifact") {
    doLast {
        val packaging = tasks.named("packageReleaseBundle").get().state
        if (packaging.failure != null) {
            finishAutoMindAiBuild(releaseAabBuildId, "failed")
            logger.warn("Skipping release AAB registration because packageReleaseBundle failed; current release is unchanged.")
            return@doLast
        }
        if (!taskProducedOrRestoredOutputs(packaging)) {
            finishAutoMindAiBuild(releaseAabBuildId, "cancelled")
            logger.lifecycle("Release AAB registration skipped: packageReleaseBundle was UP-TO-DATE or skipped without restored outputs.")
            return@doLast
        }
        registerAutoMindAiArtifact(file("$buildDir/outputs/bundle/release/app-release.aab"), "pending", "release-aab", releaseAabBuildId)
    }
}
tasks.configureEach {
    if (name == "packageReleaseBundle") {
        dependsOn(reserveReleaseAabBuildTicket)
        finalizedBy(registerReleaseAabArtifact)
    }
}

// Verification tasks reserve their own ticket after all dependencies have passed.
// This also permits an already up-to-date output to be deliberately re-verified
// without pretending that assembleDebug/Release rebuilt it.
tasks.register("verifyAndPublishDebugApkArtifact") {
    group = "verification"
    description = "Run Android unit tests and lint, then publish the verified debug APK to the artifact registry."
    dependsOn("assembleDebug", "testDebugUnitTest", "lintDebug")
    doFirst { debugPublishBuildId = beginAutoMindAiBuild("debug-apk") }
    doLast {
        val packaging = tasks.named("packageDebug").get().state
        if (!taskProducedOrRestoredOutputs(packaging)) {
            finishAutoMindAiBuild(debugPublishBuildId, "failed")
            throw GradleException(
                "Refusing to publish a debug APK: packageDebug did not create an APK in this verification invocation."
            )
        }
        if (!registerAutoMindAiArtifact(file("$buildDir/outputs/apk/debug/app-debug.apk"), "passed", "debug-apk", debugPublishBuildId)) {
            finishAutoMindAiBuild(debugPublishBuildId, "failed")
            throw GradleException("Debug APK passed checks but could not be published to the artifact registry.")
        }
    }
}

tasks.register("verifyAndPublishReleaseApkArtifact") {
    group = "verification"
    description = "Run release unit tests and lint, then publish the verified release APK."
    dependsOn("assembleRelease", "testReleaseUnitTest", "lintRelease")
    doFirst { releaseApkPublishBuildId = beginAutoMindAiBuild("release-apk") }
    doLast {
        registerAutoMindAiArtifact(file("$buildDir/outputs/apk/release/app-release.apk"), "passed", "release-apk", releaseApkPublishBuildId)
    }
}

tasks.register("verifyAndPublishReleaseAabArtifact") {
    group = "verification"
    description = "Run release unit tests and lint, then publish the verified release AAB."
    dependsOn("bundleRelease", "testReleaseUnitTest", "lintRelease")
    doFirst { releaseAabPublishBuildId = beginAutoMindAiBuild("release-aab") }
    doLast {
        registerAutoMindAiArtifact(file("$buildDir/outputs/bundle/release/app-release.aab"), "passed", "release-aab", releaseAabPublishBuildId)
    }
}
