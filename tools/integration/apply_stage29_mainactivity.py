#!/usr/bin/env python3
"""Safely splice Stage29 speech/memory controls into PR #513 MainActivity.

This helper deliberately does not replace MainActivity.kt. It applies narrow,
asserted insertions to the Qwen3-hardened version, backs up the original first,
and aborts if the expected upstream shape has drifted.
"""
from __future__ import annotations
import argparse
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

EXPECTED_BASE = "d54e8129c12361fee0062f9aac163c4d454cbb0c"
EXPECTED_BRANCH = "docs/android-qwen3-migration-gate"
FRAGMENTS = {'settings_block': '        label(settingsContent, "Локальный сервер распознавания речи Faster-Whisper", 14f, white, true)\n        speechGatewayUrl = field(settingsContent, "Speech Gateway HTTPS URL", settings.readSpeechGatewayUrl())\n        speechGatewayToken = field(settingsContent, "Speech Gateway bearer token (Android Keystore)", "")\n        speechGatewayToken.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD\n        action(settingsContent, "Сохранить Speech Gateway (Faster-Whisper + Qwen3-TTS)") {\n            val endpoint = speechGatewayUrl.text.toString().trim()\n            val validation = SpeechEngineGateway.validateBaseUrl(endpoint)\n            if (validation != null) {\n                output.text = validation\n            } else {\n                runCatching {\n                    settings.saveSpeechGatewayUrl(endpoint)\n                    val token = speechGatewayToken.text.toString()\n                    if (token.isNotBlank()) settings.saveSpeechGatewayToken(token)\n                    speechGatewayToken.text.clear()\n                }.onSuccess {\n                    output.text = "Speech Gateway сохранён. Токен зашифрован Android Keystore. При наличии Qwen3-TTS на сервере ответы будут озвучиваться его голосом."\n                }.onFailure { output.text = "Не удалось сохранить настройки: ${it.message}" }\n            }\n        }\n        label(\n            settingsContent,\n            "Qwen3-TTS используется автоматически через этот же HTTPS Gateway. Если сервер недоступен или TTS не настроен, приложение переключается на Android TextToSpeech.",\n            12f, muted\n        )\n        label(settingsContent, "Семантическая память PostgreSQL + Qdrant", 14f, white, true)\n        memoryGatewayUrl = field(settingsContent, "Memory Gateway HTTPS URL", settings.readMemoryGatewayUrl())\n        memoryGatewayToken = field(settingsContent, "Memory Gateway bearer token (Android Keystore)", "")\n        memoryGatewayToken.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD\n        action(settingsContent, "Сохранить настройки памяти") {\n            val endpoint = memoryGatewayUrl.text.toString().trim()\n            val validation = RemoteSemanticMemoryGateway.validateBaseUrl(endpoint)\n            if (validation != null) {\n                output.text = validation\n            } else {\n                runCatching {\n                    settings.saveMemoryGatewayUrl(endpoint)\n                    val token = memoryGatewayToken.text.toString()\n                    if (token.isNotBlank()) settings.saveMemoryGatewayToken(token)\n                    memoryGatewayToken.text.clear()\n                }.onSuccess {\n                    if (getSharedPreferences("knowledge_sync", MODE_PRIVATE).getBoolean("enabled", false)) {\n                        MemorySyncWorkScheduler.enqueueNow(applicationContext)\n                    }\n                    output.text = "Настройки семантической памяти сохранены. Токен защищён Android Keystore."\n                }.onFailure { output.text = "Не удалось сохранить настройки памяти: ${it.message}" }\n            }\n        }\n        label(\n            settingsContent,\n            "Локальная SQLite остаётся доступной без интернета. Серверный семантический поиск подключается дополнительно и не блокирует диалог при недоступности сервера.",\n            12f, muted\n        )\n', 'toggle_method': '    private fun toggleFasterWhisperCapture(button: Button) {\n        if (speechCaptureActive.get()) {\n            speechCapture.stop()\n            button.isEnabled = false\n            output.text = "Завершение записи…"\n            return\n        }\n        val endpoint = speechGatewayUrl.text.toString().trim().ifBlank { settings.readSpeechGatewayUrl() }\n        val token = speechGatewayToken.text.toString().ifBlank {\n            runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")\n        }\n        val validation = SpeechEngineGateway.validateBaseUrl(endpoint)\n        if (validation != null || token.isBlank()) {\n            output.text = validation ?: "Сначала сохраните bearer token Faster-Whisper в настройках."\n            return\n        }\n        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {\n            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), FASTER_WHISPER_PERMISSION_REQUEST)\n            return\n        }\n        val audio = ByteArrayOutputStream(AndroidPcmAudioRecorder.MAX_AUDIO_BYTES)\n        if (!speechCaptureActive.compareAndSet(false, true)) return\n        button.text = "Остановить запись"\n        output.text = "Запись идёт. Максимальная длительность — 30 секунд. Нажмите ещё раз для остановки."\n        publishAvatarState("listening")\n        val started = speechCapture.start(\n            onChunk = { chunk -> audio.write(chunk) },\n            onComplete = { totalBytes ->\n                speechCaptureActive.set(false)\n                val pcm = audio.toByteArray()\n                mainHandler.post { button.text = "Запись → Faster-Whisper"; button.isEnabled = true; output.text = "Отправка аудио на Faster-Whisper…" }\n                try {\n                    speechNetworkExecutor.execute {\n                        val result = runCatching { SpeechEngineGateway(endpoint, token).use { it.transcribePcm16(pcm) } }\n                        pcm.fill(0)\n                        mainHandler.post {\n                            publishAvatarState("idle")\n                            result.fold(\n                                { transcript -> message.setText(transcript); output.text = "Распознано локальным Speech Gateway (${totalBytes / 32_000.0} с). Проверьте текст и нажмите «Отправить»." },\n                                { error -> output.text = "Faster-Whisper: ${error.message ?: error.javaClass.simpleName}" }\n                            )\n                        }\n                    }\n                } catch (_: RejectedExecutionException) {\n                    pcm.fill(0)\n                    mainHandler.post { output.text = "Очередь распознавания занята."; publishAvatarState("idle") }\n                }\n            },\n            onCancelled = {\n                speechCaptureActive.set(false)\n                mainHandler.post { button.text = "Запись → Faster-Whisper"; button.isEnabled = true; output.text = "Запись отменена."; publishAvatarState("idle") }\n            },\n            onError = { error ->\n                speechCaptureActive.set(false)\n                mainHandler.post { button.text = "Запись → Faster-Whisper"; button.isEnabled = true; output.text = error; publishAvatarState("error") }\n            }\n        )\n        if (!started) {\n            speechCaptureActive.set(false)\n            button.text = "Запись → Faster-Whisper"\n            button.isEnabled = true\n            output.text = "Не удалось запустить запись микрофона."\n        }\n    }\n', 'speak_method': '    private fun speak(text: String) {\n        if (text.isBlank()) return\n        val endpoint = if (::speechGatewayUrl.isInitialized) {\n            speechGatewayUrl.text.toString().trim().ifBlank { settings.readSpeechGatewayUrl() }\n        } else settings.readSpeechGatewayUrl()\n        val token = if (::speechGatewayToken.isInitialized) {\n            speechGatewayToken.text.toString().ifBlank {\n                runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")\n            }\n        } else runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")\n\n        // Prefer server Qwen3-TTS when a secure gateway is configured.\n        // Fall back to the existing Android TTS engine on any remote failure.\n        if (SpeechEngineGateway.validateBaseUrl(endpoint) == null && token.isNotBlank()) {\n            qwen3TtsPlayback.speak(\n                text = text.take(SpeechEngineGateway.MAX_TEXT_CHARS),\n                baseUrl = endpoint,\n                token = token,\n                onStarted = { publishAvatarState("speaking") },\n                onFinished = { publishAvatarState("idle") },\n                onFailure = {\n                    if (ttsReady && tts != null) voiceOutput.speak(text)\n                    else {\n                        output.text = "Qwen3-TTS недоступен: $it"\n                        publishAvatarState("error")\n                    }\n                }\n            )\n        } else if (ttsReady && tts != null) {\n            voiceOutput.speak(text)\n        }\n    }\n', 'refresh_method': '    private fun refreshQwenDownloadStatus() {\n        if (qwenStatusView == null || !qwenStatusRefreshScheduled.compareAndSet(false, true)) return\n        try {\n            modelLifecycleExecutor.execute {\n                val status = runCatching {\n                    val snapshot = QwenModelDownload.snapshot(applicationContext)\n                    val error = getSharedPreferences(QwenModelDownload.PREFS, MODE_PRIVATE)\n                        .getString(QwenModelDownload.KEY_ERROR, "неизвестна") ?: "неизвестна"\n                    snapshot to error\n                }.getOrNull()\n                mainHandler.post {\n                    qwenStatusRefreshScheduled.set(false)\n                    val statusView = qwenStatusView\n                    if (isFinishing || isDestroyed || statusView == null || status == null) return@post\n                    val (snapshot, error) = status\n                    val presentation = QwenDownloadPresentation.from(snapshot, error)\n                    statusView.text = presentation.statusText\n                    qwenDownloadButton?.apply {\n                        isEnabled = presentation.downloadEnabled\n                        text = presentation.buttonText\n                    }\n                }\n            }\n        } catch (_: RejectedExecutionException) {\n            qwenStatusRefreshScheduled.set(false)\n        }\n    }\n'}


def run_git(root: Path, *args: str) -> str:
    return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()


def add_after(text: str, anchor: str, addition: str, label: str) -> str:
    count = text.count(anchor)
    if count != 1:
        raise RuntimeError(f"Expected exactly one anchor for {label}; found {count}")
    return text.replace(anchor, anchor + addition, 1)


def replace_once(text: str, old: str, new: str, label: str) -> str:
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"Expected exactly one block for {label}; found {count}")
    return text.replace(old, new, 1)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    root = args.repo_root.resolve()
    target = root / "android/app/src/main/java/com/automindai/MainActivity.kt"
    if not target.is_file():
        raise SystemExit(f"MainActivity.kt not found under {root}")
    branch = run_git(root, "branch", "--show-current")
    head = run_git(root, "rev-parse", "HEAD")
    if branch != EXPECTED_BRANCH:
        raise SystemExit(f"Refusing unexpected branch {branch!r}; expected {EXPECTED_BRANCH!r}")
    ancestor = subprocess.run(
        ["git", "-C", str(root), "merge-base", "--is-ancestor", EXPECTED_BASE, head],
        check=False,
    )
    if ancestor.returncode != 0:
        raise SystemExit(f"HEAD {head} is not based on verified PR #513 head {EXPECTED_BASE}")

    content = target.read_text(encoding="utf-8")
    marker = "// AutoMindAI Stage29 integration"
    if marker in content:
        print("Stage29 MainActivity integration is already present; no changes made.")
        return 0

    # Build the complete result in memory; no disk writes occur until all anchors pass.
    imports = [
        "import java.io.ByteArrayOutputStream",
        "import com.automindai.speech.SpeechEngineGateway",
        "import com.automindai.speech.Qwen3TtsPlayback",
        "import com.automindai.knowledge.RemoteSemanticMemoryGateway",
        "import com.automindai.knowledge.MemorySyncWorkScheduler",
        "import java.util.concurrent.RejectedExecutionException",
        "import java.util.concurrent.atomic.AtomicBoolean",
    ]
    import_anchor = "import com.automindai.runtime.AndroidRuntimeMonitor\n"
    if import_anchor not in content:
        raise RuntimeError("AndroidRuntimeMonitor import anchor not found")
    missing_imports = [f"{item}\n" for item in imports if f"{item}\n" not in content]
    content = add_after(content, import_anchor, "".join(missing_imports), "imports") if missing_imports else content

    content = add_after(
        content,
        "    private val ttsExecutor = Executors.newSingleThreadExecutor()\n",
        "    " + marker + "\n"
        "    private val speechCapture = AndroidPcmAudioRecorder()\n"
        "    private val speechNetworkExecutor = Executors.newSingleThreadExecutor()\n"
        "    private lateinit var qwen3TtsPlayback: Qwen3TtsPlayback\n"
        "    private val speechCaptureActive = AtomicBoolean(false)\n"
        "    private val qwenStatusRefreshScheduled = AtomicBoolean(false)\n",
        "speech lifecycle fields",
    )
    content = add_after(
        content,
        "    private lateinit var localModel: EditText\n",
        "    private lateinit var speechGatewayUrl: EditText\n"
        "    private lateinit var speechGatewayToken: EditText\n"
        "    private lateinit var memoryGatewayUrl: EditText\n"
        "    private lateinit var memoryGatewayToken: EditText\n",
        "gateway settings fields",
    )
    content = add_after(
        content,
        "    private var qwenDownloadButton: Button? = null\n",
        "    private var fasterWhisperButton: Button? = null\n",
        "Faster-Whisper button field",
    )
    content = add_after(
        content,
        "        private const val SPEECH_REQUEST = 411\n",
        "        private const val FASTER_WHISPER_PERMISSION_REQUEST = 412\n",
        "Faster-Whisper permission request code",
    )
    content = add_after(
        content,
        "        settings = EncryptedAiSettings(this)\n",
        "        qwen3TtsPlayback = Qwen3TtsPlayback(this)\n",
        "Qwen3 TTS initialization",
    )
    content = add_after(
        content,
        '        action(composer, "Голосовой ввод") { startSpeechInput() }.id = R.id.speech_input\n',
        '        fasterWhisperButton = action(composer, "Запись → Faster-Whisper") { }\n'
        '        fasterWhisperButton?.setOnClickListener { button ->\n'
        '            (button as? Button)?.let { toggleFasterWhisperCapture(it) }\n'
        '        }\n',
        "Faster-Whisper composer button",
    )

    # Insert gateway controls after the local-model field, before Qwen3 model controls.
    import re
    matches = list(re.finditer(r"(?m)^        localModel = field\(settingsContent,.*\n", content))
    if len(matches) != 1:
        raise RuntimeError(f"Expected one localModel settings field; found {len(matches)}")
    m = matches[0]
    content = content[:m.end()] + FRAGMENTS["settings_block"] + content[m.end():]

    content = add_after(
        content,
        "    private fun startSpeechInput() {\n",
        FRAGMENTS["toggle_method"],
        "Faster-Whisper capture method",
    ) if "private fun toggleFasterWhisperCapture(button: Button)" not in content else content

    old_permission = (
        "        if (requestCode == AUDIO_PERMISSION_REQUEST &&\n"
        "            grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {\n"
        "            startSpeechInput()\n"
        "        }\n"
    )
    new_permission = (
        "        if (requestCode == AUDIO_PERMISSION_REQUEST &&\n"
        "            grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {\n"
        "            startSpeechInput()\n"
        "        } else if (requestCode == FASTER_WHISPER_PERMISSION_REQUEST &&\n"
        "            grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {\n"
        "            fasterWhisperButton?.let { toggleFasterWhisperCapture(it) }\n"
        "        }\n"
    )
    content = replace_once(content, old_permission, new_permission, "permission callback")

    speak_start = "    private fun speak(text: String) {\n"
    update_start = "    private fun updateHardwareInfo(\n"
    if content.count(speak_start) != 1 or content.count(update_start) != 1:
        raise RuntimeError("Could not locate the single speak()/updateHardwareInfo() boundary")
    start = content.index(speak_start)
    end = content.index(update_start, start)
    content = content[:start] + FRAGMENTS["speak_method"] + content[end:]

    refresh_start = "    private fun refreshQwenDownloadStatus() {\n"
    field_start = "    private fun field(parent: LinearLayout, label: String, value: String): EditText {\n"
    if content.count(refresh_start) != 1 or content.count(field_start) != 1:
        raise RuntimeError("Could not locate the single Qwen status method boundary")
    start = content.index(refresh_start)
    end = content.index(field_start, start)
    content = content[:start] + FRAGMENTS["refresh_method"] + content[end:]

    content = add_after(
        content,
        "        voiceOutput.close()\n",
        "        if (::qwen3TtsPlayback.isInitialized) qwen3TtsPlayback.close()\n",
        "Qwen3 TTS lifecycle cleanup",
    )
    content = add_after(
        content,
        "        ttsExecutor.shutdownNow()\n",
        "        speechCapture.close()\n"
        "        speechNetworkExecutor.shutdownNow()\n",
        "speech lifecycle cleanup",
    )

    # Retain the PR #513 Qwen3 hardening anchors.
    for required in ("QwenModelDownload.isInstalled(this)", "qwen3-0.6b-q8_0.gguf"):
        if required not in content:
            raise RuntimeError(f"Expected PR #513 Qwen3 marker missing after splice: {required}")

    backup_root = root / ".local-backups/stage29-mainactivity"
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    backup = backup_root / stamp / "MainActivity.kt"
    backup.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(target, backup)
    target.write_text(content, encoding="utf-8", newline="\n")
    print(f"Updated {target}")
    print(f"Backup: {backup}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"INTEGRATION ABORTED: {exc}", file=sys.stderr)
        raise SystemExit(2)
