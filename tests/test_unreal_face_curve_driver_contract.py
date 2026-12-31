from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/FaceCurveDriverComponent.cpp"
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/FaceCurveDriverComponent.h"


class FaceCurveDriverContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp = CPP.read_text(encoding="utf-8")
        cls.header = HEADER.read_text(encoding="utf-8")

    def test_all_eight_emotion_channels_are_declared(self):
        channels = ("joy", "sadness", "surprise", "empathy", "interest",
                    "fatigue", "motivation", "curiosity")
        for channel in channels:
            with self.subTest(channel=channel):
                self.assertIn(f'TEXT("{channel}")', self.cpp)

    def test_uses_current_versioned_host_payload(self):
        self.assertIn('TryGetObjectField(TEXT("payload")', self.cpp)
        self.assertIn('TryGetObjectField(TEXT("emotion")', self.cpp)
        self.assertNotIn('TryGetObjectField(TEXT("emotions")', self.cpp)

    def test_rejects_non_finite_and_clamps_channel_values(self):
        self.assertIn("FMath::IsFinite(Value)", self.cpp)
        self.assertIn("FMath::Clamp(static_cast<float>(Value), 0.0f, 1.0f)", self.cpp)

    def test_smoothing_and_delegate_lifecycle_are_present(self):
        self.assertIn("FMath::FInterpTo", self.cpp)
        self.assertIn("OnAvatarState.AddDynamic", self.cpp)
        self.assertIn("OnAvatarState.RemoveDynamic", self.cpp)

    def test_curve_outputs_are_additive_and_clamped(self):
        self.assertIn("FaceCurves.FindOrAdd(Mapping.CurveName) += Contribution", self.cpp)
        self.assertIn("Curve.Value = FMath::Clamp(Curve.Value, 0.0f, 1.0f)", self.cpp)

    def test_blueprint_and_morph_target_interfaces_exist(self):
        self.assertIn("GetFaceCurves() const", self.header)
        self.assertIn("bApplyAsMorphTargets", self.header)
        self.assertIn("ResetMappingsToSuggestedDefaults", self.header)

    def test_meta_human_curve_path_subscribes_to_speech_events(self):
        self.assertIn("OnSpeechEvent.AddDynamic", self.cpp)
        self.assertIn("OnSpeechEvent.RemoveDynamic", self.cpp)
        end_play = self.cpp.split("void UFaceCurveDriverComponent::EndPlay", 1)[1].split("bool UFaceCurveDriverComponent::ParseEmotionPayload", 1)[0]
        self.assertIn("OnAvatarState.RemoveDynamic", end_play)
        self.assertIn("OnSpeechEvent.RemoveDynamic", end_play)
        self.assertIn("HandleSpeechEvent", self.header)
        self.assertIn("EvaluateSpeechCurves(FaceCurves, DeltaTime)", self.cpp)
        self.assertIn("bApplyAsMorphTargets = false", self.header)

    def test_viseme_batches_are_bounded_and_turn_scoped(self):
        self.assertIn('Type == TEXT("speech.started")', self.cpp)
        self.assertIn('Type == TEXT("speech.ended")', self.cpp)
        self.assertIn('Type != TEXT("speech.visemes")', self.cpp)
        self.assertIn("BatchIndex != LastSpeechBatchIndex + 1", self.cpp)
        self.assertIn("SpeechQueue.Num() + Events->Num() > 512", self.cpp)
        self.assertIn("FMath::FInterpTo(Current, FMath::Clamp(Target.Value", self.cpp)
        self.assertIn("SpeechStartSeconds + static_cast<float>(Offset / 1000.0)", self.cpp)

    def test_expired_speech_visemes_are_pruned_from_bounded_queue(self):
        self.assertIn("SpeechQueue.RemoveAll", self.cpp)
        self.assertIn("return Event.EndSeconds + 0.045f <= Now", self.cpp)

    def test_speech_visemes_map_to_configurable_meta_human_curves(self):
        for name in ("JawOpen", "MouthPucker", "MouthFunnel", "MouthClose", "MouthSmileLeft", "MouthSmileRight"):
            self.assertIn(f"SpeechCurves.{name}", self.cpp)
            self.assertIn(f"FName {name}", self.header)

    def test_russian_visemes_map_to_seven_configurable_meta_human_curves(self):
        channels = {
            "RU_DENTAL": "RussianDental",
            "RU_PALATAL": "RussianPalatal",
            "RU_SIBILANT": "RussianSibilant",
            "RU_POSTALVEOLAR": "RussianPostalveolar",
            "RU_VELAR": "RussianVelar",
            "RU_TRILL": "RussianTrill",
            "RU_LATERAL": "RussianLateral",
        }
        speech = self.cpp.split("void UFaceCurveDriverComponent::EvaluateSpeechCurves", 1)[1]
        for viseme, channel in channels.items():
            with self.subTest(viseme=viseme):
                self.assertIn(f'TEXT("{viseme}")', self.cpp)
                self.assertIn("FName " + channel, self.header)
                self.assertIn("SpeechCurves." + channel, speech)

    def test_test_avatar_rejects_non_finite_emotion_values(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionTestAvatar.cpp").read_text(encoding="utf-8")
        self.assertIn("FMath::IsFinite(N)", source)
        self.assertIn("return 0.0f", source)

    def test_emotion_component_rejects_non_finite_emotion_values(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/EmotionAvatarComponent.cpp").read_text(encoding="utf-8")
        self.assertIn("FMath::IsFinite(V)", source)
        self.assertIn("Out = 0.0f", source)

    def test_body_pose_parameters_are_exposed_for_animation_blueprint(self):
        self.assertIn("FCompanionBodyPoseParameters", self.header)
        self.assertIn("GetBodyPoseParameters() const", self.header)
        for name in ("HeadPitch", "HeadYaw", "HeadRoll", "TorsoLean", "ShoulderLift",
                     "GestureOpenness", "GestureEmphasis", "Attention"):
            self.assertIn(name, self.header)
            self.assertIn(f"BodyPoseParameters.{name}", self.cpp)

    def test_body_pose_is_derived_from_smoothed_emotions_and_bounded(self):
        self.assertIn("void UFaceCurveDriverComponent::EvaluateBodyPose(float DeltaTime)", self.cpp)
        self.assertIn('SmoothedEmotion.FindRef(TEXT("curiosity"))', self.cpp)
        self.assertIn("FMath::Clamp(0.30f * Curiosity", self.cpp)
        self.assertIn("FMath::Min(DeltaTime, 0.1f)", self.cpp)
        self.assertIn("EvaluateBodyPose(DeltaTime)", self.cpp)

    def test_gaze_parameters_are_exposed_and_consumed(self):
        self.assertIn("FCompanionGazeParameters", self.header)
        self.assertIn("GetGazeParameters() const", self.header)
        for name in ("LeftYawDegrees", "LeftPitchDegrees", "RightYawDegrees",
                     "RightPitchDegrees", "BlinkLeft", "BlinkRight", "AmbientLuminance"):
            self.assertIn(name, self.header)
            self.assertIn(f"GazeParameters.{name}", self.cpp)
        self.assertIn('TryGetObjectField(TEXT("gaze")', self.cpp)
        self.assertIn("EvaluateGaze(DeltaTime)", self.cpp)

    def test_gaze_values_are_validated_and_clamped(self):
        for field in ("left_yaw_deg", "left_pitch_deg", "right_yaw_deg",
                      "right_pitch_deg", "blink_left", "blink_right"):
            self.assertIn(f'TEXT("{field}")', self.cpp)
        self.assertIn("Value < Field.Min || Value > Field.Max", self.cpp)
        self.assertIn("Luminance < 0.0 || Luminance > 1.0", self.cpp)
        self.assertIn("FMath::Clamp(GazeParameters.LeftYawDegrees, -25.0f, 25.0f)", self.cpp)

    def test_missing_gaze_targets_neutral_but_malformed_present_gaze_is_rejected(self):
        parser = self.cpp.split("bool UFaceCurveDriverComponent::ParseGazePayload", 1)[1].split(
            "void UFaceCurveDriverComponent::HandleAvatarState", 1)[0]
        self.assertIn('if (!(*Payload)->HasField(TEXT("gaze")))', parser)
        self.assertIn("OutGaze = Parsed", parser)
        self.assertIn('TryGetObjectField(TEXT("gaze"), Gaze)', parser)
        self.assertIn("return false", parser)

    def test_avatar_state_applies_emotion_and_gaze_atomically(self):
        handler = self.cpp.split("void UFaceCurveDriverComponent::HandleAvatarState", 1)[1].split(
            "void UFaceCurveDriverComponent::HandleSpeechEvent", 1)[0]
        self.assertIn("!ParseEmotionPayload(Json, ParsedEmotion) || !ParseGazePayload(Json, ParsedGaze)", handler)
        self.assertIn("TargetEmotion = MoveTemp(ParsedEmotion)", handler)
        self.assertIn("TargetGazeParameters = ParsedGaze", handler)

    def test_gaze_event_is_authenticated_and_dispatched_to_avatar_component(self):
        subsystem = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionClientSubsystem.cpp").read_text(encoding="utf-8")
        header = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/CompanionClientSubsystem.h").read_text(encoding="utf-8")
        self.assertIn('Type == TEXT("avatar.gaze")', subsystem)
        self.assertIn("OnAvatarGaze.Broadcast(Message)", subsystem)
        self.assertIn("FAvatarGazeReceived OnAvatarGaze", header)

    def test_gaze_payload_is_bounded_and_expires_to_neutral(self):
        handler = self.cpp.split("void UFaceCurveDriverComponent::HandleAvatarGaze", 1)[1].split("void UFaceCurveDriverComponent::HandleSpeechEvent", 1)[0]
        for field in ("target_yaw", "target_pitch", "confidence", "ttl_ms"):
            self.assertIn(f'TEXT("{field}")', handler)
        self.assertIn("Yaw < -1.0 || Yaw > 1.0", handler)
        self.assertIn("TtlMs < 100.0 || TtlMs > 5000.0", handler)
        self.assertIn("Now < GazeExpiresAtSeconds ? TargetGazeConfidence : 0.0f", self.cpp)
        self.assertIn("Targets.HeadYaw = FMath::Clamp(0.65f * TargetGazeYaw * GazeWeight", self.cpp)

    def test_gaze_delegate_is_removed_on_end_play(self):
        self.assertIn("OnAvatarGaze.AddDynamic", self.cpp)
        self.assertIn("OnAvatarGaze.RemoveDynamic", self.cpp)
        end_play = self.cpp.split("void UFaceCurveDriverComponent::EndPlay", 1)[1].split("bool UFaceCurveDriverComponent::ParseEmotionPayload", 1)[0]
        self.assertIn("OnAvatarGaze.RemoveDynamic", end_play)

    def test_body_pose_outputs_are_intent_signals_not_hardcoded_bone_rotations(self):
        self.assertIn("not direct bone rotations", self.cpp)
        self.assertIn("AnimBP", self.cpp)

    def test_additive_curve_math(self):
        contributions = (0.8 * 0.75, 0.4 * 0.5, 0.15 * 1.0)
        self.assertAlmostEqual(min(1.0, sum(contributions)), 0.95)
        self.assertEqual(min(1.0, 0.8 + 0.7), 1.0)

    def test_viseme_batches_are_validated_atomically(self):
        batch = self.cpp.split("TArray<FQueuedSpeechViseme> ParsedBatch", 1)[1].split("LastSpeechBatchIndex = BatchIndex", 1)[0]
        self.assertIn("return;", batch)
        self.assertIn("SpeechQueue.Append(MoveTemp(ParsedBatch))", batch)
        self.assertNotIn("continue;", batch)

    def test_viseme_intervals_are_non_overlapping_across_batches(self):
        self.assertIn("double LastSpeechVisemeEndMs = -1.0", self.header)
        batch = self.cpp.split("TArray<FQueuedSpeechViseme> ParsedBatch", 1)[1].split("LastSpeechBatchIndex = BatchIndex", 1)[0]
        self.assertIn("double PreviousEventEndMs = LastSpeechVisemeEndMs", batch)
        self.assertIn("Offset < PreviousEventEndMs", batch)
        self.assertIn("LastSpeechVisemeEndMs = PreviousEventEndMs", batch)

    def test_viseme_queue_overflow_aborts_turn_without_stalling_batch_sequence(self):
        overflow = self.cpp.split("if (SpeechQueue.Num() + Events->Num() > 512)", 1)[1].split("static const TSet<FString> AllowedVisemes", 1)[0]
        self.assertIn("AbortSpeechTurn()", overflow)

    def test_malformed_viseme_batches_abort_active_turn_atomically(self):
        handler = self.cpp.split("void UFaceCurveDriverComponent::HandleSpeechEvent", 1)[1].split("void UFaceCurveDriverComponent::EvaluateSpeechCurves", 1)[0]
        self.assertIn("const auto AbortSpeechTurn = [this]()", handler)
        self.assertIn("AbortSpeechTurn();", handler)
        self.assertIn("if (ExpectedSpeechBatchCount == 0)", handler)
        self.assertIn("ExpectedSpeechBatchCount = BatchCount", handler)

    def test_fatigue_does_not_hold_blink_curve_and_curiosity_is_symmetric(self):
        defaults = self.cpp.split("// Suggested starter map.", 1)[1].split("void UFaceCurveDriverComponent::BeginPlay", 1)[0]
        self.assertNotIn('Add(TEXT("fatigue"), TEXT("CTRL_expressions_eyeBlink', defaults)
        self.assertIn('Add(TEXT("curiosity"), TEXT("CTRL_expressions_browRaiseOuterL")', defaults)
        self.assertIn('Add(TEXT("curiosity"), TEXT("CTRL_expressions_browRaiseOuterR")', defaults)

    def test_emotion_smoothing_clamps_frame_delta_and_speed(self):
        self.assertIn("FMath::Min(DeltaTime, 0.1f), FMath::Clamp(SmoothingSpeed, 0.1f, 30.0f)", self.cpp)

    def test_viseme_coarticulation_uses_bounded_anticipation_and_release(self):
        self.assertIn("Event.StartSeconds - 0.035f", self.cpp)
        self.assertIn("Event.EndSeconds + 0.045f", self.cpp)
        self.assertIn("FMath::SmoothStep", self.cpp)
        self.assertIn("const float W = FMath::Clamp(Event.Weight, 0.f, 1.f) * Envelope", self.cpp)

    def test_viseme_queue_retains_events_through_release_tail(self):
        self.assertIn("Event.EndSeconds + 0.045f <= Now", self.cpp)

    def test_viseme_neutral_gaps_remain_bounded_by_transition_windows(self):
        self.assertIn("Now < EnvelopeStart || Now >= EnvelopeEnd", self.cpp)
        self.assertIn("if (Envelope <= KINDA_SMALL_NUMBER) continue;", self.cpp)

    def test_avatar_face_component_exposes_and_smooths_tongue_morphs(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
        header = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/AvatarFaceAnimationComponent.h").read_text(encoding="utf-8")
        for channel in ("TongueOut", "TongueUp", "TongueDown", "TongueCurl"):
            self.assertIn(f"float {channel} = 0.f", header)
            self.assertIn(f'TEXT("{channel[0].lower() + channel[1:]}")', source)
            self.assertIn(f"TargetInput.{channel}", source)
            self.assertIn(f"CurrentInput.{channel}", source)

    def test_metahuman_speech_curves_expose_configurable_tongue_channels(self):
        for name in ("TongueOut", "TongueUp", "TongueDown", "TongueCurl"):
            self.assertIn(f"FName {name}", self.header)
            self.assertIn(f"SpeechCurves.{name}", self.cpp)
        speech = self.cpp.split("void UFaceCurveDriverComponent::EvaluateSpeechCurves", 1)[1]
        self.assertIn('V == TEXT("TH")', speech)
        self.assertIn('V == TEXT("DD") || V == TEXT("nn")', speech)
        self.assertIn('V == TEXT("RR")', speech)
        self.assertIn("TongueOut = FMath::Max", speech)
        self.assertIn("TongueUp = FMath::Max", speech)
        self.assertIn("TongueCurl = FMath::Max", speech)
        self.assertIn('V == TEXT("aa")', speech)
        self.assertIn("TongueDown = FMath::Max", speech)

    def test_tongue_viseme_mapping_uses_russian_articulation_groups(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
        self.assertIn('V == TEXT("TH")', source)
        self.assertIn('V == TEXT("DD") || V == TEXT("nn")', source)
        self.assertIn('V == TEXT("RR")', source)
        self.assertIn("TongueOut = FMath::Max", source)
        self.assertIn("TongueUp = FMath::Max", source)
        self.assertIn("TongueCurl = FMath::Max", source)


    def test_glb_fatigue_does_not_drive_eye_blink(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
        morph_writer = source.split("void UAvatarFaceAnimationComponent::ApplySmoothedMorphs", 1)[1]
        self.assertNotIn('Add(TEXT("eyeBlinkLeft"), CurrentInput.Fatigue)', morph_writer)
        self.assertNotIn('Add(TEXT("eyeBlinkRight"), CurrentInput.Fatigue)', morph_writer)
        tick = source.split("void UAvatarFaceAnimationComponent::TickComponent", 1)[1].split("void UAvatarFaceAnimationComponent::EvaluateSpeechVisemes", 1)[0]
        self.assertIn("UpdateAutomaticBlink(DeltaTime)", tick)

    def test_glb_speech_uses_shared_scheduled_playback_start(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
        started = source.split('if (Type == TEXT("speech.started"))', 1)[1].split('if (!bSpeechActive', 1)[0]
        self.assertIn('TEXT("playback_start_unix_ms")', started)
        self.assertIn("FDateTime::UtcNow()", started)
        self.assertIn("StartDeltaMs / 1000.0", started)
        self.assertIn("StartDeltaMs >= -1000.0 && StartDeltaMs <= 5000.0", started)

    def test_glb_speech_accepts_russian_articulation_groups(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
        groups = ("RU_DENTAL", "RU_PALATAL", "RU_SIBILANT",
                  "RU_POSTALVEOLAR", "RU_VELAR", "RU_TRILL", "RU_LATERAL")
        for group in groups:
            with self.subTest(group=group):
                self.assertIn(f'TEXT("{group}")', source)
        speech = source.split("void UAvatarFaceAnimationComponent::EvaluateSpeechVisemes", 1)[1]
        self.assertIn("TongueUp = FMath::Max", speech)
        self.assertIn("TongueDown = FMath::Max", speech)
        self.assertIn("TongueCurl = FMath::Max", speech)



if __name__ == "__main__":
    unittest.main()
