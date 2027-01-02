from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_android_packages_the_existing_portrait_assets():
    resources = ROOT / "android/app/src/main/res"
    assert (resources / "drawable-nodpi/assistant_portrait.jpg").is_file()
    assert (resources / "drawable-nodpi/assistant_portrait_speaking.jpg").is_file()
    assert (resources / "raw/assistant_portrait_tech.gif").is_file()


def test_android_speaking_sprite_matches_the_canonical_decodable_asset():
    android_sprite = ROOT / "android/app/src/main/res/drawable-nodpi/assistant_portrait_speaking.jpg"
    canonical_sprite = ROOT / "assets/assistant_portrait_speaking.jpg"
    data = android_sprite.read_bytes()

    # Android and Qt must ship the same verified four-frame JPEG. This prevents
    # the previous stale/truncated Android-only copy from silently returning.
    assert data == canonical_sprite.read_bytes()
    assert data.startswith(bytes.fromhex("ffd8")) and data.endswith(bytes.fromhex("ffd9"))
    assert len(data) > 8_000


def test_android_main_activity_uses_local_2d_fallback_and_real_3d_mode_switch():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert "AvatarPortraitView(this)" in source
    assert "MhrAvatar3DView(this" in source
    assert "avatar3DAvailable = true" in source
    assert "val safeActivity = AvatarPortraitMotion.normalizeActivity(activity)" in source
    assert "avatarPortraitView?.setPresentationState(faceState)" in source
    assert "mhrAvatar3DView?.setPresentationState(faceState)" in source
    assert "setPortraitStyle(AvatarPortraitView.Style.CLASSIC)" in source
    assert "avatarModeButton = portraitStyleButton" in source
    assert "manualAvatar3D = false" in source
    assert "manualAvatar3D = true" in source
    assert "mhrAvatar3DView?.setRenderingEnabled(use3D)" in source
    assert "avatarPortraitView?.visibility = if (use3D) View.INVISIBLE else View.VISIBLE" in source
    assert "3D-АВАТАР\\nRELAY НЕ ПОДКЛЮЧЁН" not in source


def test_android_portrait_renderer_uses_real_gif_and_four_frame_sprite():
    source = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitView.kt").read_text(
        encoding="utf-8"
    )
    assert "Movie.decodeStream" in source
    assert "assistant_portrait_speaking" in source
    assert "FRAME_COUNT = 4" in source
    assert "setReducedAnimationRate" in source
    assert "frameIntervalMs" in source


def test_portrait_motion_contract_is_bounded_and_tested():
    source = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitMotion.kt").read_text(
        encoding="utf-8"
    )
    tests = (ROOT / "android/app/src/test/java/com/automindai/AvatarPortraitMotionTest.kt").read_text(
        encoding="utf-8"
    )
    assert '"speaking"' in source
    assert "coerceAtLeast(0L)" in source
    assert "frameIndexRejectsInvalidAnimationParameters" in tests


def test_desktop_avatar_exposes_eye_gaze_state_to_qml():
    header = (ROOT / "src/gui/avatar_presentation_bridge.hpp").read_text(encoding="utf-8")
    implementation = (ROOT / "src/gui/avatar_presentation_bridge.cpp").read_text(encoding="utf-8")
    qml = (ROOT / "qml/Main.qml").read_text(encoding="utf-8")

    for name in ("pupilDilate", "gazeYaw", "gazePitch"):
        assert f"Q_PROPERTY(float {name} READ {name} NOTIFY stateChanged)" in header
        assert f"float AvatarPresentationBridge::{name}() const" in implementation
        assert f'property: "{name}"; value: avatarController.{name}' in qml
    avatar3d = (ROOT / "qml/Avatar3D.qml").read_text(encoding="utf-8")
    assert "47 - root.gazePitch * 4" in avatar3d
    assert "47 + root.gazePitch * 4" not in avatar3d


def test_compact_dock_3d_avatar_receives_the_same_face_and_tongue_channels():
    qml = (ROOT / "qml/Main.qml").read_text(encoding="utf-8")
    start = qml.index('id: dockAvatarLoader')
    end = qml.index('AvatarPreview {', start)
    dock = qml[start:end]

    required = (
        "eyeBlinkLeft", "eyeBlinkRight", "pupilDilate", "gazeYaw", "gazePitch",
        "browDownLeft", "browDownRight", "browInnerUpLeft", "browInnerUpRight",
        "mouthSmileLeft", "mouthSmileRight", "mouthFrownLeft", "mouthFrownRight",
        "jawOpen", "mouthPucker", "cheekPuffLeft", "cheekPuffRight",
        "tongueOut", "tongueUp", "tongueDown", "tongueCurl",
    )
    for channel in required:
        assert f'property: "{channel}"' in dock, f"dock avatar is missing {channel}"


def test_android_avatar_renderers_honour_runtime_reduced_animation_policy():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    portrait = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitView.kt").read_text(
        encoding="utf-8"
    )
    motion = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitMotion.kt").read_text(
        encoding="utf-8"
    )
    filament = (ROOT / "android/app/src/main/java/com/automindai/avatar/MhrAvatar3DView.java").read_text(
        encoding="utf-8"
    )

    assert "mhrAvatar3DView?.setReducedFrameRate(profile.reduceAnimationRate)" in activity
    assert "avatarPortraitView?.setReducedAnimationRate(profile.reduceAnimationRate)" in activity
    assert "REDUCED_FRAMES_PER_SECOND = 4" in motion
    assert "frameIntervalNanos = reduced ? REDUCED_FRAME_INTERVAL_NANOS : FRAME_INTERVAL_NANOS" in filament
    assert "frameTimeNanos - lastFrameNanos >= frameIntervalNanos" in filament
    assert "boolean renderDue" in filament
    assert "renderDue && AvatarLifecyclePolicy.shouldRunFrameLoop(" in filament
    assert "postInvalidateDelayed(if (reducedAnimationRate) 67L else 33L)" in portrait


def test_android_runtime_labels_do_not_claim_full_mhr_lipsync_or_facial_animation():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert "jaw shape_69" in activity
    assert "фонемная viseme-синхронизация не подключена" in activity
    assert "тестовый morph челюсти" not in activity


def test_android_voice_conversation_recovers_after_errors_and_preserves_manual_review():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    listener_start = activity.index("private val voiceRecognitionListener")
    listener_end = activity.index("private val moodAnalyzer", listener_start)
    listener = activity[listener_start:listener_end]
    send_start = activity.index("private fun sendToAi")
    send_end = activity.index("private fun buildMemoryContext", send_start)
    send = activity[send_start:send_end]
    one_shot_start = activity.index("private fun toggleFasterWhisperCapture")
    one_shot_end = activity.index("private fun startSpeechInput", one_shot_start)
    one_shot = activity[one_shot_start:one_shot_end]
    result_start = activity.index("override fun onActivityResult")
    result_end = activity.index("override fun onInit", result_start)
    one_phrase = activity[result_start:result_end]

    assert "voiceConversationFailures = 0" not in listener.split("override fun onResults")[0]
    assert "SpeechRecognizer.ERROR_NO_MATCH" in listener
    assert "SpeechRecognizer.ERROR_SPEECH_TIMEOUT" in listener
    assert "voiceConversationAwaitingReply) return" in listener
    assert "onVoiceAssistantPlaybackFinished()" in send
    assert "scheduleVoiceRecognitionRestart(1_000L)" not in send
    assert "R.string.speech_gateway_transcript_review" in one_shot
    voice_strings = (ROOT / "android/app/src/main/res/values/strings.xml").read_text(
        encoding="utf-8"
    )
    assert "Проверьте текст и нажмите «Отправить»" in voice_strings
    assert "sendMessageButton?.let(::sendToAi)" not in one_shot
    assert "Проверьте текст и нажмите «Отправить»" in one_phrase
    assert "sendMessageButton?.let(::sendToAi)" not in one_phrase


def test_android_chat_system_prompts_keep_automotive_expertise_and_general_chat():
    sources = (
        ROOT / "android/app/src/main/java/com/automindai/ai/FailoverChatClient.kt",
        ROOT / "android/app/src/main/java/com/automindai/ai/QwenChatPrompt.kt",
        ROOT / "android/app/src/main/cpp/automindai_llama_jni.cpp",
    )
    for path in sources:
        source = path.read_text(encoding="utf-8")
        assert "автомобильной диагностике" in source, path
        assert "подтверждённые измерения" in source, path
        assert "Помогай и по другим темам" in source, path


def test_android_conversation_history_sanitizes_line_breaks_before_prompt_insertion():
    prompt = (ROOT / "android/app/src/main/java/com/automindai/ai/ConversationPrompt.kt").read_text(
        encoding="utf-8"
    )
    tests = (ROOT / "android/app/src/test/java/com/automindai/ai/ConversationPromptTest.kt").read_text(
        encoding="utf-8"
    )
    assert "flattenHistoryText()" in prompt
    assert "replace(\"\\r\\n\", \" \")" in prompt
    assert "flattensLineBreaksInsideHistorySoTheyCannotInjectSpeakerLines" in tests


def test_android_emotion_mapping_uses_only_explicit_mhr_catalog_indices():
    import json
    import re

    state = (
        ROOT / "android/app/src/main/java/com/automindai/avatar/AvatarPresentationState.kt"
    ).read_text(encoding="utf-8")
    expression_map = json.loads(
        (ROOT / "assets/mhr_expression_map_v1.json").read_text(encoding="utf-8")
    )
    face_catalog = json.loads(
        (ROOT / "assets/mhr_face_expression_catalog_v1.json").read_text(encoding="utf-8")
    )
    approved = {
        index
        for channel in expression_map["channels"].values()
        for index in channel.get("indices", [])
    }
    catalog_indices = {
        channel["coefficient_index"] for channel in face_catalog["channels"]
    }
    assert approved <= catalog_indices, "Semantic map contains an index absent from the full MHR catalog"
    assert set(range(14, 22)) <= approved, "Both-eye gaze directions must be explicitly mapped"
    expected_gaze = {
        "eyeLookDown": [14, 15],
        "eyeLookLeft": [16, 17],
        "eyeLookRight": [18, 19],
        "eyeLookUp": [20, 21],
    }
    for name, indices in expected_gaze.items():
        assert expression_map["channels"][name]["indices"] == indices
    block = state.split("fun fromEmotion(", 1)[1].split("return AvatarPresentationState(", 1)[0]
    assigned = {int(value) for value in re.findall(r"coefficients\[(\d+)\]\s*=", block)}
    assert assigned <= approved, f"Unmapped MHR expression indices: {sorted(assigned - approved)}"
    assert assigned, "Expected explicit MHR channels to remain mapped"


def test_android_mhr_frame_loop_stops_with_activity_and_resumes_model_upload():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    filament = (ROOT / "android/app/src/main/java/com/automindai/avatar/MhrAvatar3DView.java").read_text(
        encoding="utf-8"
    )
    policy = (ROOT / "android/app/src/main/java/com/automindai/avatar/AvatarLifecyclePolicy.java").read_text(
        encoding="utf-8"
    )
    tests = (ROOT / "android/app/src/test/java/com/automindai/avatar/AvatarLifecyclePolicyTest.kt").read_text(
        encoding="utf-8"
    )

    assert "mhrAvatar3DView?.setLifecycleActive(true)" in activity
    assert "mhrAvatar3DView?.setLifecycleActive(false)" in activity
    assert "lifecycleActive && (!modelReady || renderingEnabled)" in policy
    assert "AvatarLifecyclePolicy.shouldRunFrameLoop(" in filament
    assert "active == null || failed || !lifecycleActive" in filament
    assert "loadPausedAtNanos" in filament
    assert "stoppedActivityNeverSchedulesOrRunsFrames" in tests
    assert "activeActivityContinuesAsynchronousUploadBeforeModelIsReady" in tests
    assert "readyModelRendersOnlyWhenSelected" in tests
    assert "activityStartedNanos == 0L" in filament
    assert "AvatarPresentationPolicy.resolveGazeX" in filament
    assert "AvatarPresentationPolicy.resolveGazeY" in filament


def test_android_voice_conversation_recovers_when_tts_reports_an_error():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    listener_start = activity.index("private val voiceOutput = VoiceOutput")
    listener_end = activity.index("    @Volatile private var tts:", listener_start)
    listener = activity[listener_start:listener_end]
    error_start = listener.index("override fun onError(message: String)")
    error_end = listener.index("\n        }", error_start)
    error_callback = listener[error_start:error_end]
    finish_start = activity.index("private fun finishAssistantSpeechTurn()")
    finish_end = activity.index("private fun stopVoiceConversation(", finish_start)
    finish = activity[finish_start:finish_end]

    assert "mainHandler.post" in error_callback
    assert "finishAssistantSpeechTurn()" in error_callback
    assert "onVoiceAssistantPlaybackFinished()" in finish
    assert "avatarRelay.sendSpeechEnded(it)" in finish


def test_android_2d_expressive_rig_uses_the_shared_face_packet():
    view = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitView.kt").read_text(
        encoding="utf-8"
    )
    policy = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitRigPolicy.kt").read_text(
        encoding="utf-8"
    )
    tests = (ROOT / "android/app/src/test/java/com/automindai/AvatarPortraitRigPolicyTest.kt").read_text(
        encoding="utf-8"
    )
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )

    assert "Style.EXPRESSIVE" in view
    assert "drawExpressiveFace(canvas, elapsed)" in view
    assert "drawRigEye(canvas" in view
    assert "drawRigMouth(canvas" in view
    assert "fun blinkWeight" in policy
    assert "AvatarPortraitRigPolicy.eyeOpening" in view
    assert "AvatarPortraitRigPolicy.eyeOffsetX" in view
    assert "AvatarPortraitRigPolicy.eyeOffsetY" in view
    assert "AvatarPresentationPolicy.resolveGazeX" in policy
    assert "AvatarPresentationPolicy.resolveGazeY" in policy
    assert "AvatarPortraitRigPolicy.smile" in view
    assert "AvatarPortraitRigPolicy.frown" in view
    assert "AvatarPortraitRigPolicy.mouthOpen" in view
    assert "AvatarPresentationPolicy.blinkAt" in policy
    assert "AvatarPresentationPolicy.speechMouthOpen" in policy
    assert "gazeX" in policy and "gazeY" in policy
    assert "gazeOffsetsAreBoundedAndMoveBothAxes" in tests
    assert "explicitBlinkOverridesTheDeterministicIdleBlinkEnvelope" in tests
    assert "mouthOpeningUsesTypedVisemePresetsAndSpeechEnvelope" in tests
    assert "Style.CLASSIC -> AvatarPortraitView.Style.EXPRESSIVE" in activity
    assert "2D режим: живая мимика" in activity


def test_android_admits_only_complete_mhr_lod3_and_releases_renderer_under_pressure():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    policy = (ROOT / "android/app/src/main/java/com/automindai/avatar/MhrAvatarModelPolicy.kt").read_text(
        encoding="utf-8"
    )
    assert "MhrAvatarModelPolicy.selectAsset(" in activity
    assert "avatar3DHardwareAdmitted" in activity
    assert "mhrAvatar3DView?.releaseRenderer()" in activity
    assert "!renderer.isRendererAvailable() && avatar3DLoadError.isBlank()" in activity
    assert "avatar3DLoadError = \"\"" in activity
    assert "thermalState != AndroidHardwareCollector.THERMAL_NORMAL" in activity
    assert "profile.avatarMode == AndroidAvatarMode.THREE_DIMENSIONAL" in activity
    assert "fun selectAsset(" in policy and ") : String? = if (" in policy or "): String? = if (" in policy
    assert "else null" in policy
    assert "LOD6_ASSET" not in policy
