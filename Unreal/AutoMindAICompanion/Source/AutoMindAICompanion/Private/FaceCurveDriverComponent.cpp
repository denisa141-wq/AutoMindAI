#include "FaceCurveDriverComponent.h"

#include "CompanionClientSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/DateTime.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    const FName EmotionChannels[] = {
        TEXT("joy"), TEXT("sadness"), TEXT("surprise"), TEXT("empathy"),
        TEXT("interest"), TEXT("fatigue"), TEXT("motivation"), TEXT("curiosity")
    };
}

UFaceCurveDriverComponent::UFaceCurveDriverComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;

    for (const FName Channel : EmotionChannels)
    {
        TargetEmotion.Add(Channel, 0.0f);
        SmoothedEmotion.Add(Channel, 0.0f);
    }
    ResetMappingsToSuggestedDefaults();
}

void UFaceCurveDriverComponent::ResetMappingsToSuggestedDefaults()
{
    Mappings.Reset();
    auto Add = [this](const TCHAR* Channel, const TCHAR* Curve, float Weight)
    {
        FCompanionFaceCurveMapping Mapping;
        Mapping.EmotionChannel = FName(Channel);
        Mapping.CurveName = FName(Curve);
        Mapping.Weight = Weight;
        Mappings.Add(Mapping);
    };

    // Suggested starter map. Verify curve names against the actual MetaHuman rig.
    Add(TEXT("joy"), TEXT("CTRL_expressions_mouthCornerPullL"), 0.8f);
    Add(TEXT("joy"), TEXT("CTRL_expressions_mouthCornerPullR"), 0.8f);
    Add(TEXT("sadness"), TEXT("CTRL_expressions_mouthCornerDepressL"), 0.7f);
    Add(TEXT("sadness"), TEXT("CTRL_expressions_mouthCornerDepressR"), 0.7f);
    Add(TEXT("surprise"), TEXT("CTRL_expressions_jawOpen"), 0.35f);
    Add(TEXT("surprise"), TEXT("CTRL_expressions_eyeWidenL"), 0.7f);
    Add(TEXT("surprise"), TEXT("CTRL_expressions_eyeWidenR"), 0.7f);
    Add(TEXT("empathy"), TEXT("CTRL_expressions_browRaiseInL"), 0.4f);
    Add(TEXT("empathy"), TEXT("CTRL_expressions_browRaiseInR"), 0.4f);
    Add(TEXT("interest"), TEXT("CTRL_expressions_eyeWidenL"), 0.2f);
    Add(TEXT("interest"), TEXT("CTRL_expressions_eyeWidenR"), 0.2f);
    // Fatigue is intentionally unmapped by default: a sustained blink curve would keep the eyes closed.
    Add(TEXT("motivation"), TEXT("CTRL_expressions_mouthCornerPullL"), 0.4f);
    Add(TEXT("motivation"), TEXT("CTRL_expressions_mouthCornerPullR"), 0.4f);
    Add(TEXT("curiosity"), TEXT("CTRL_expressions_browRaiseOuterL"), 0.5f);
    Add(TEXT("curiosity"), TEXT("CTRL_expressions_browRaiseOuterR"), 0.5f);
}

void UFaceCurveDriverComponent::BeginPlay()
{
    Super::BeginPlay();

    if (AActor* Owner = GetOwner())
    {
        TArray<USkeletalMeshComponent*> Meshes;
        Owner->GetComponents(Meshes);
        for (USkeletalMeshComponent* Mesh : Meshes)
        {
            if (Mesh && Mesh->GetFName() == FaceMeshComponentName)
            {
                FaceMesh = Mesh;
                break;
            }
        }
    }

    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnAvatarState.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleAvatarState);
                Client->OnSpeechEvent.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleSpeechEvent);
                Client->OnAvatarGaze.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleAvatarGaze);
                Client->OnAvatarState.AddDynamic(this, &UFaceCurveDriverComponent::HandleAvatarState);
                Client->OnSpeechEvent.AddDynamic(this, &UFaceCurveDriverComponent::HandleSpeechEvent);
                Client->OnAvatarGaze.AddDynamic(this, &UFaceCurveDriverComponent::HandleAvatarGaze);
            }
        }
    }
}

void UFaceCurveDriverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnAvatarState.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleAvatarState);
                Client->OnSpeechEvent.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleSpeechEvent);
                Client->OnAvatarGaze.RemoveDynamic(this, &UFaceCurveDriverComponent::HandleAvatarGaze);
            }
        }
    }
    Super::EndPlay(EndPlayReason);
}

bool UFaceCurveDriverComponent::ParseEmotionPayload(const FString& Json, TMap<FName, float>& OutEmotion) const
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return false;

    const TSharedPtr<FJsonObject>* Payload = nullptr;
    const TSharedPtr<FJsonObject>* Emotion = nullptr;
    if (!Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid() ||
        !(*Payload)->TryGetObjectField(TEXT("emotion"), Emotion) || !Emotion || !Emotion->IsValid())
        return false;

    TMap<FName, float> Parsed;
    for (const FName Channel : EmotionChannels)
    {
        double Value = 0.0;
        if (!(*Emotion)->TryGetNumberField(Channel.ToString(), Value) || !FMath::IsFinite(Value))
            return false;
        Parsed.Add(Channel, FMath::Clamp(static_cast<float>(Value), 0.0f, 1.0f));
    }
    OutEmotion = MoveTemp(Parsed);
    return true;
}

bool UFaceCurveDriverComponent::ParseGazePayload(const FString& Json, FCompanionGazeParameters& OutGaze) const
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return false;

    const TSharedPtr<FJsonObject>* Payload = nullptr;
    if (!Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid())
        return false;

    // A missing gaze object is a valid legacy state and explicitly targets neutral.
    FCompanionGazeParameters Parsed;
    const TSharedPtr<FJsonObject>* Gaze = nullptr;
    if (!(*Payload)->HasField(TEXT("gaze")))
    {
        OutGaze = Parsed;
        return true;
    }
    // A present but non-object gaze value is malformed, not a legacy omission.
    if (!(*Payload)->TryGetObjectField(TEXT("gaze"), Gaze) || !Gaze || !Gaze->IsValid())
        return false;

    struct FGazeField { const TCHAR* Name; float Min; float Max; float* Destination; };
    FGazeField Fields[] = {
        {TEXT("left_yaw_deg"), -25.0f, 25.0f, &Parsed.LeftYawDegrees},
        {TEXT("left_pitch_deg"), -15.0f, 15.0f, &Parsed.LeftPitchDegrees},
        {TEXT("right_yaw_deg"), -25.0f, 25.0f, &Parsed.RightYawDegrees},
        {TEXT("right_pitch_deg"), -15.0f, 15.0f, &Parsed.RightPitchDegrees},
        {TEXT("blink_left"), 0.0f, 1.0f, &Parsed.BlinkLeft},
        {TEXT("blink_right"), 0.0f, 1.0f, &Parsed.BlinkRight}
    };
    for (FGazeField& Field : Fields)
    {
        double Value = 0.0;
        if (!(*Gaze)->TryGetNumberField(Field.Name, Value) || !FMath::IsFinite(Value) ||
            Value < Field.Min || Value > Field.Max)
            return false;
        *Field.Destination = static_cast<float>(Value);
    }

    if ((*Gaze)->HasField(TEXT("ambient_luminance")))
    {
        double Luminance = 0.0;
        if (!(*Gaze)->TryGetNumberField(TEXT("ambient_luminance"), Luminance) ||
            !FMath::IsFinite(Luminance) || Luminance < 0.0 || Luminance > 1.0)
            return false;
        Parsed.AmbientLuminance = static_cast<float>(Luminance);
        Parsed.bHasAmbientLuminance = true;
    }

    OutGaze = Parsed;
    return true;
}

void UFaceCurveDriverComponent::HandleAvatarState(const FString& Json)
{
    TMap<FName, float> ParsedEmotion;
    FCompanionGazeParameters ParsedGaze;
    // Apply the complete avatar state atomically. A malformed gaze object must
    // not update emotion while leaving the eye state stale (or vice versa).
    if (!ParseEmotionPayload(Json, ParsedEmotion) || !ParseGazePayload(Json, ParsedGaze))
        return;

    TargetEmotion = MoveTemp(ParsedEmotion);
    TargetGazeParameters = ParsedGaze;
}


void UFaceCurveDriverComponent::HandleAvatarGaze(const FString& Json)
{
    if (!GetWorld()) return;
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;

    FString Type;
    const TSharedPtr<FJsonObject>* Payload = nullptr;
    if (!Root->TryGetStringField(TEXT("type"), Type) || Type != TEXT("avatar.gaze") ||
        !Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid()) return;

    double Yaw = 0.0, Pitch = 0.0, Confidence = 0.0, TtlMs = 0.0;
    if (!(*Payload)->TryGetNumberField(TEXT("target_yaw"), Yaw) ||
        !(*Payload)->TryGetNumberField(TEXT("target_pitch"), Pitch) ||
        !(*Payload)->TryGetNumberField(TEXT("confidence"), Confidence) ||
        !(*Payload)->TryGetNumberField(TEXT("ttl_ms"), TtlMs) ||
        !FMath::IsFinite(Yaw) || !FMath::IsFinite(Pitch) ||
        !FMath::IsFinite(Confidence) || !FMath::IsFinite(TtlMs) ||
        Yaw < -1.0 || Yaw > 1.0 || Pitch < -1.0 || Pitch > 1.0 ||
        Confidence < 0.0 || Confidence > 1.0 ||
        FMath::FloorToDouble(TtlMs) != TtlMs || TtlMs < 100.0 || TtlMs > 5000.0) return;

    TargetGazeYaw = static_cast<float>(Yaw);
    TargetGazePitch = static_cast<float>(Pitch);
    TargetGazeConfidence = static_cast<float>(Confidence);
    GazeExpiresAtSeconds = GetWorld()->GetTimeSeconds() + static_cast<float>(TtlMs / 1000.0);
}

void UFaceCurveDriverComponent::HandleSpeechEvent(const FString& Json)
{
    if (!GetWorld()) return;
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;
    FString Type;
    const TSharedPtr<FJsonObject>* Payload = nullptr;
    if (!Root->TryGetStringField(TEXT("type"), Type) ||
        !Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid()) return;
    FString TurnId;
    if (!(*Payload)->TryGetStringField(TEXT("turn_id"), TurnId) || TurnId.IsEmpty() || TurnId.Len() > 128) return;

    if (Type == TEXT("speech.started"))
    {
        ActiveSpeechTurnId = TurnId;
        const double WorldNow = GetWorld()->GetTimeSeconds();
        double PlaybackStartUnixMs = 0.0;
        const bool bHasScheduledStart = (*Payload)->TryGetNumberField(
            TEXT("playback_start_unix_ms"), PlaybackStartUnixMs);
        const FDateTime UtcNow = FDateTime::UtcNow();
        const int64 UnixEpochTicks = FDateTime(1970, 1, 1).GetTicks();
        const double UtcNowUnixMs = static_cast<double>(UtcNow.GetTicks() - UnixEpochTicks) / 10000.0;
        const double StartDeltaMs = PlaybackStartUnixMs - UtcNowUnixMs;
        // Both the host and Unreal schedule against UTC. A bounded fallback keeps
        // older clients working and rejects malformed or stale clock values.
        SpeechStartSeconds = bHasScheduledStart && FMath::IsFinite(PlaybackStartUnixMs) &&
            StartDeltaMs >= -1000.0 && StartDeltaMs <= 5000.0
            ? static_cast<float>(WorldNow + StartDeltaMs / 1000.0)
            : static_cast<float>(WorldNow);
        SpeechQueue.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
        bSpeechActive = true;
        return;
    }
    if (!bSpeechActive || TurnId != ActiveSpeechTurnId) return;

    // Invalid data for the active turn must not leave the batch sequence half-open.
    // Abort the turn atomically; the next speech.started event can begin cleanly.
    const auto AbortSpeechTurn = [this]()
    {
        bSpeechActive = false;
        ActiveSpeechTurnId.Reset();
        SpeechQueue.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
    };

    if (Type == TEXT("speech.ended"))
    {
        bSpeechActive = false;
        SpeechQueue.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
        return;
    }
    if (Type != TEXT("speech.visemes")) return;

    const TArray<TSharedPtr<FJsonValue>>* Events = nullptr;
    if (!(*Payload)->TryGetArrayField(TEXT("events"), Events) || !Events ||
        Events->Num() == 0 || Events->Num() > 64)
    {
        AbortSpeechTurn();
        return;
    }
    double BatchIndexValue = 0.0, BatchCountValue = 1.0;
    const bool bHasIndex = (*Payload)->TryGetNumberField(TEXT("batch_index"), BatchIndexValue);
    const bool bHasCount = (*Payload)->TryGetNumberField(TEXT("batch_count"), BatchCountValue);
    if (bHasIndex != bHasCount || !FMath::IsFinite(BatchIndexValue) || !FMath::IsFinite(BatchCountValue) ||
        FMath::FloorToDouble(BatchIndexValue) != BatchIndexValue || FMath::FloorToDouble(BatchCountValue) != BatchCountValue ||
        BatchCountValue < 1.0 || BatchCountValue > 8.0 || BatchIndexValue < 0.0 || BatchIndexValue >= BatchCountValue)
    {
        AbortSpeechTurn();
        return;
    }
    const int32 BatchIndex = static_cast<int32>(BatchIndexValue);
    const int32 BatchCount = static_cast<int32>(BatchCountValue);
    if ((ExpectedSpeechBatchCount != 0 && BatchCount != ExpectedSpeechBatchCount) ||
        BatchIndex != LastSpeechBatchIndex + 1)
    {
        AbortSpeechTurn();
        return;
    }

    // Fail closed on queue overflow. Keeping the old batch index would make every
    // subsequent batch look out-of-order and leave the turn stuck indefinitely.
    if (SpeechQueue.Num() + Events->Num() > 512)
    {
        AbortSpeechTurn();
        return;
    }

    static const TSet<FString> AllowedVisemes = {
        TEXT("sil"), TEXT("PP"), TEXT("FF"), TEXT("TH"), TEXT("DD"), TEXT("kk"), TEXT("CH"), TEXT("SS"),
        TEXT("nn"), TEXT("RR"), TEXT("aa"), TEXT("E"), TEXT("ih"), TEXT("oh"), TEXT("ou"),
        TEXT("RU_DENTAL"), TEXT("RU_PALATAL"), TEXT("RU_SIBILANT"), TEXT("RU_POSTALVEOLAR"),
        TEXT("RU_VELAR"), TEXT("RU_TRILL"), TEXT("RU_LATERAL")
    };
    TArray<FQueuedSpeechViseme> ParsedBatch;
    ParsedBatch.Reserve(Events->Num());
    double PreviousEventEndMs = LastSpeechVisemeEndMs;
    for (const TSharedPtr<FJsonValue>& Value : *Events)
    {
        if (!Value.IsValid() || !Value->AsObject().IsValid())
        {
            AbortSpeechTurn();
            return;
        }
        const TSharedPtr<FJsonObject> Event = Value->AsObject();
        double Offset = 0.0, Duration = 0.0, Weight = 0.0;
        FString Viseme;
        if (!Event->TryGetNumberField(TEXT("offset_ms"), Offset) || !Event->TryGetNumberField(TEXT("duration_ms"), Duration) ||
            !Event->TryGetNumberField(TEXT("weight"), Weight) || !Event->TryGetStringField(TEXT("viseme"), Viseme) ||
            !FMath::IsFinite(Offset) || !FMath::IsFinite(Duration) || !FMath::IsFinite(Weight) ||
            Offset < 0.0 || Offset > 30000.0 || Duration < 1.0 || Duration > 2000.0 ||
            Weight < 0.0 || Weight > 1.0 || !AllowedVisemes.Contains(Viseme) ||
            Offset < PreviousEventEndMs)
        {
            AbortSpeechTurn();
            return;
        }
        PreviousEventEndMs = Offset + Duration;
        FQueuedSpeechViseme Queued;
        Queued.StartSeconds = SpeechStartSeconds + static_cast<float>(Offset / 1000.0);
        Queued.EndSeconds = Queued.StartSeconds + static_cast<float>(Duration / 1000.0);
        Queued.Viseme = MoveTemp(Viseme);
        Queued.Weight = static_cast<float>(Weight);
        ParsedBatch.Add(MoveTemp(Queued));
    }

    SpeechQueue.Append(MoveTemp(ParsedBatch));
    SpeechQueue.Sort([](const FQueuedSpeechViseme& A, const FQueuedSpeechViseme& B)
    { return A.StartSeconds < B.StartSeconds; });
    if (ExpectedSpeechBatchCount == 0)
        ExpectedSpeechBatchCount = BatchCount;
    LastSpeechVisemeEndMs = PreviousEventEndMs;
    LastSpeechBatchIndex = BatchIndex;
}

void UFaceCurveDriverComponent::EvaluateSpeechCurves(TMap<FName, float>& InOutCurves, float DeltaTime)
{
    const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

    // Keep events until their coarticulation release tail has fully elapsed.
    SpeechQueue.RemoveAll([Now](const FQueuedSpeechViseme& Event)
    {
        return Event.EndSeconds + 0.045f <= Now;
    });

    float Jaw = 0.f, Pucker = 0.f, Funnel = 0.f, Close = 0.f, Smile = 0.f;
    float TongueOut = 0.f, TongueUp = 0.f, TongueDown = 0.f, TongueCurl = 0.f;
    float Dental = 0.f, Palatal = 0.f, Sibilant = 0.f, Postalveolar = 0.f;
    float Velar = 0.f, Trill = 0.f, Lateral = 0.f;
    for (const FQueuedSpeechViseme& Event : SpeechQueue)
    {
        // Anticipate the next shape slightly and retain the previous shape briefly.
        // Overlapping envelopes produce coarticulation instead of hard mouth-shape cuts.
        const float EnvelopeStart = Event.StartSeconds - 0.035f;
        const float EnvelopeEnd = Event.EndSeconds + 0.045f;
        if (Now < EnvelopeStart || Now >= EnvelopeEnd) continue;
        const float Attack = FMath::SmoothStep(0.0f, 0.035f, Now - EnvelopeStart);
        const float Release = 1.0f - FMath::SmoothStep(Event.EndSeconds, EnvelopeEnd, Now);
        const float Envelope = FMath::Clamp(FMath::Min(Attack, Release), 0.0f, 1.0f);
        if (Envelope <= KINDA_SMALL_NUMBER) continue;
        const float W = FMath::Clamp(Event.Weight, 0.f, 1.f) * Envelope;
        const FString& V = Event.Viseme;
        if (V == TEXT("PP")) Close = FMath::Max(Close, W);
        else if (V == TEXT("FF")) { Pucker = FMath::Max(Pucker, 0.25f * W); Funnel = FMath::Max(Funnel, 0.2f * W); Jaw = FMath::Max(Jaw, 0.1f * W); }
        else if (V == TEXT("TH")) { Jaw = FMath::Max(Jaw, 0.18f * W); Close = FMath::Max(Close, 0.08f * W); TongueOut = FMath::Max(TongueOut, 0.28f * W); }
        else if (V == TEXT("DD") || V == TEXT("nn")) { Jaw = FMath::Max(Jaw, (V == TEXT("DD") ? 0.28f : 0.18f) * W); TongueUp = FMath::Max(TongueUp, 0.62f * W); }
        else if (V == TEXT("kk")) Jaw = FMath::Max(Jaw, 0.32f * W);
        else if (V == TEXT("CH")) { Jaw = FMath::Max(Jaw, 0.2f * W); Pucker = FMath::Max(Pucker, 0.18f * W); Funnel = FMath::Max(Funnel, 0.32f * W); }
        else if (V == TEXT("SS")) Jaw = FMath::Max(Jaw, 0.12f * W);
        else if (V == TEXT("RR")) { Jaw = FMath::Max(Jaw, 0.22f * W); Pucker = FMath::Max(Pucker, 0.35f * W); TongueCurl = FMath::Max(TongueCurl, 0.55f * W); }
        else if (V == TEXT("aa")) { Jaw = FMath::Max(Jaw, 0.88f * W); TongueDown = FMath::Max(TongueDown, 0.30f * W); }
        else if (V == TEXT("E")) { Jaw = FMath::Max(Jaw, 0.36f * W); Smile = FMath::Max(Smile, 0.24f * W); }
        else if (V == TEXT("ih")) { Jaw = FMath::Max(Jaw, 0.25f * W); Smile = FMath::Max(Smile, 0.14f * W); }
        else if (V == TEXT("oh")) { Jaw = FMath::Max(Jaw, 0.46f * W); Funnel = FMath::Max(Funnel, 0.78f * W); }
        else if (V == TEXT("ou")) { Jaw = FMath::Max(Jaw, 0.25f * W); Pucker = FMath::Max(Pucker, 0.86f * W); }
        else if (V == TEXT("RU_DENTAL")) { Jaw = FMath::Max(Jaw, 0.16f * W); Dental = FMath::Max(Dental, 0.82f * W); TongueUp = FMath::Max(TongueUp, 0.62f * W); }
        else if (V == TEXT("RU_PALATAL")) { Jaw = FMath::Max(Jaw, 0.18f * W); Palatal = FMath::Max(Palatal, 0.88f * W); TongueUp = FMath::Max(TongueUp, 0.48f * W); }
        else if (V == TEXT("RU_SIBILANT")) { Jaw = FMath::Max(Jaw, 0.12f * W); Sibilant = FMath::Max(Sibilant, 0.9f * W); }
        else if (V == TEXT("RU_POSTALVEOLAR")) { Jaw = FMath::Max(Jaw, 0.2f * W); Pucker = FMath::Max(Pucker, 0.16f * W); Postalveolar = FMath::Max(Postalveolar, 0.88f * W); }
        else if (V == TEXT("RU_VELAR")) { Jaw = FMath::Max(Jaw, 0.24f * W); Velar = FMath::Max(Velar, 0.9f * W); TongueDown = FMath::Max(TongueDown, 0.12f * W); }
        else if (V == TEXT("RU_TRILL")) { Jaw = FMath::Max(Jaw, 0.2f * W); Trill = FMath::Max(Trill, 0.9f * W); TongueCurl = FMath::Max(TongueCurl, 0.5f * W); }
        else if (V == TEXT("RU_LATERAL")) { Jaw = FMath::Max(Jaw, 0.16f * W); Lateral = FMath::Max(Lateral, 0.88f * W); }
    }
    const TPair<FName, float> Targets[] = {
        {SpeechCurves.JawOpen, Jaw}, {SpeechCurves.MouthPucker, Pucker},
        {SpeechCurves.MouthFunnel, Funnel}, {SpeechCurves.MouthClose, Close},
        {SpeechCurves.MouthSmileLeft, Smile}, {SpeechCurves.MouthSmileRight, Smile},
        {SpeechCurves.TongueOut, TongueOut}, {SpeechCurves.TongueUp, TongueUp},
        {SpeechCurves.TongueDown, TongueDown}, {SpeechCurves.TongueCurl, TongueCurl},
        {SpeechCurves.RussianDental, Dental}, {SpeechCurves.RussianPalatal, Palatal},
        {SpeechCurves.RussianSibilant, Sibilant}, {SpeechCurves.RussianPostalveolar, Postalveolar},
        {SpeechCurves.RussianVelar, Velar}, {SpeechCurves.RussianTrill, Trill},
        {SpeechCurves.RussianLateral, Lateral}
    };
    for (const TPair<FName, float>& Target : Targets)
    {
        if (Target.Key.IsNone()) continue;
        float& Current = SmoothedSpeechCurves.FindOrAdd(Target.Key, 0.f);
        Current = FMath::FInterpTo(Current, FMath::Clamp(Target.Value, 0.f, 1.f),
            FMath::Min(DeltaTime, 0.1f), FMath::Clamp(SmoothingSpeed, 0.1f, 30.f));
        InOutCurves.FindOrAdd(Target.Key) += Current;
    }
}

void UFaceCurveDriverComponent::SetExternalFaceCurves(const TMap<FName, float>& Curves)
{
    ExternalFaceCurves.Reset();
    for (const TPair<FName, float>& Pair : Curves)
    {
        if (Pair.Key.IsNone())
        {
            continue;
        }
        const float SafeValue = FMath::IsFinite(Pair.Value)
            ? FMath::Clamp(Pair.Value, 0.0f, 1.0f)
            : 0.0f;
        ExternalFaceCurves.Add(Pair.Key, SafeValue);
    }
}

void UFaceCurveDriverComponent::ClearExternalFaceCurves()
{
    ExternalFaceCurves.Reset();
}

void UFaceCurveDriverComponent::SetExternalMhrGaze(float Horizontal, float Vertical)
{
    ExternalMhrGazeHorizontal = FMath::IsFinite(Horizontal)
        ? FMath::Clamp(Horizontal, -1.0f, 1.0f) : 0.0f;
    ExternalMhrGazeVertical = FMath::IsFinite(Vertical)
        ? FMath::Clamp(Vertical, -1.0f, 1.0f) : 0.0f;
    bExternalMhrGazeActive = true;
}

void UFaceCurveDriverComponent::ClearExternalMhrGaze()
{
    ExternalMhrGazeHorizontal = 0.0f;
    ExternalMhrGazeVertical = 0.0f;
    bExternalMhrGazeActive = false;
}

TArray<FString> UFaceCurveDriverComponent::GetConfigurationWarnings() const
{
    TArray<FString> Warnings;
    TSet<FName> ValidChannels;
    for (const FName Channel : EmotionChannels)
    {
        ValidChannels.Add(Channel);
    }

    if (Mappings.IsEmpty())
    {
        Warnings.Add(TEXT("No emotion-to-face-curve mappings are configured."));
    }

    TSet<FString> SeenEmotionMappings;
    for (int32 Index = 0; Index < Mappings.Num(); ++Index)
    {
        const FCompanionFaceCurveMapping& Mapping = Mappings[Index];
        if (Mapping.EmotionChannel.IsNone() || !ValidChannels.Contains(Mapping.EmotionChannel))
        {
            Warnings.Add(FString::Printf(
                TEXT("Emotion mapping %d uses an unsupported channel '%s'."),
                Index, *Mapping.EmotionChannel.ToString()));
        }
        if (Mapping.CurveName.IsNone())
        {
            Warnings.Add(FString::Printf(TEXT("Emotion mapping %d has an empty curve name."), Index));
        }
        if (!FMath::IsFinite(Mapping.Weight) || Mapping.Weight < 0.0f || Mapping.Weight > 1.0f)
        {
            Warnings.Add(FString::Printf(
                TEXT("Emotion mapping %d has a weight outside the finite [0, 1] range."), Index));
        }

        const FString Key = Mapping.EmotionChannel.ToString() + TEXT("->") + Mapping.CurveName.ToString();
        if (SeenEmotionMappings.Contains(Key))
        {
            Warnings.Add(FString::Printf(TEXT("Emotion mapping %d duplicates channel/curve pair '%s'."), Index, *Key));
        }
        SeenEmotionMappings.Add(Key);
    }

    const TPair<const TCHAR*, FName> SpeechTargets[] = {
        {TEXT("JawOpen"), SpeechCurves.JawOpen},
        {TEXT("MouthPucker"), SpeechCurves.MouthPucker},
        {TEXT("MouthFunnel"), SpeechCurves.MouthFunnel},
        {TEXT("MouthClose"), SpeechCurves.MouthClose},
        {TEXT("MouthSmileLeft"), SpeechCurves.MouthSmileLeft},
        {TEXT("MouthSmileRight"), SpeechCurves.MouthSmileRight},
        {TEXT("TongueOut"), SpeechCurves.TongueOut},
        {TEXT("TongueUp"), SpeechCurves.TongueUp},
        {TEXT("TongueDown"), SpeechCurves.TongueDown},
        {TEXT("TongueCurl"), SpeechCurves.TongueCurl},
        {TEXT("RussianDental"), SpeechCurves.RussianDental},
        {TEXT("RussianPalatal"), SpeechCurves.RussianPalatal},
        {TEXT("RussianSibilant"), SpeechCurves.RussianSibilant},
        {TEXT("RussianPostalveolar"), SpeechCurves.RussianPostalveolar},
        {TEXT("RussianVelar"), SpeechCurves.RussianVelar},
        {TEXT("RussianTrill"), SpeechCurves.RussianTrill},
        {TEXT("RussianLateral"), SpeechCurves.RussianLateral}
    };
    TMap<FName, FString> SeenSpeechTargets;
    for (const TPair<const TCHAR*, FName>& Target : SpeechTargets)
    {
        if (Target.Value.IsNone()) continue; // Optional rig capability.
        if (const FString* Previous = SeenSpeechTargets.Find(Target.Value))
        {
            Warnings.Add(FString::Printf(
                TEXT("Speech targets '%s' and '%s' share curve '%s'."),
                **Previous, Target.Key, *Target.Value.ToString()));
        }
        else
        {
            SeenSpeechTargets.Add(Target.Value, Target.Key);
        }
    }

    if (bApplyAsMorphTargets && !FaceMesh.IsValid())
    {
        Warnings.Add(TEXT("Morph-target output is enabled, but the configured face mesh was not found."));
    }

    return Warnings;
}


TArray<FString> UFaceCurveDriverComponent::GetCurveInventoryWarnings(
    const TArray<FName>& AvailableCurveNames) const
{
    TArray<FString> Warnings;
    if (AvailableCurveNames.IsEmpty())
    {
        Warnings.Add(TEXT("No curve inventory was supplied; the selected rig cannot be validated."));
        return Warnings;
    }

    TSet<FName> AvailableCurves;
    for (const FName CurveName : AvailableCurveNames)
    {
        if (!CurveName.IsNone())
        {
            AvailableCurves.Add(CurveName);
        }
    }

    TSet<FName> CheckedCurves;
    auto CheckConfiguredCurve = [&Warnings, &AvailableCurves, &CheckedCurves](FName CurveName, const TCHAR* Source)
    {
        if (CurveName.IsNone() || CheckedCurves.Contains(CurveName))
        {
            return;
        }
        CheckedCurves.Add(CurveName);
        if (!AvailableCurves.Contains(CurveName))
        {
            Warnings.Add(FString::Printf(
                TEXT("%s curve '%s' is not present in the supplied rig curve inventory."),
                Source, *CurveName.ToString()));
        }
    };

    for (const FCompanionFaceCurveMapping& Mapping : Mappings)
    {
        CheckConfiguredCurve(Mapping.CurveName, TEXT("Emotion"));
    }

    const FName SpeechTargets[] = {
        SpeechCurves.JawOpen, SpeechCurves.MouthPucker, SpeechCurves.MouthFunnel,
        SpeechCurves.MouthClose, SpeechCurves.MouthSmileLeft, SpeechCurves.MouthSmileRight,
        SpeechCurves.TongueOut, SpeechCurves.TongueUp, SpeechCurves.TongueDown,
        SpeechCurves.TongueCurl, SpeechCurves.RussianDental, SpeechCurves.RussianPalatal,
        SpeechCurves.RussianSibilant, SpeechCurves.RussianPostalveolar,
        SpeechCurves.RussianVelar, SpeechCurves.RussianTrill, SpeechCurves.RussianLateral
    };
    for (const FName CurveName : SpeechTargets)
    {
        CheckConfiguredCurve(CurveName, TEXT("Speech"));
    }

    return Warnings;
}

float UFaceCurveDriverComponent::GetSmoothedEmotion(FName Channel) const
{
    return SmoothedEmotion.FindRef(Channel);
}

void UFaceCurveDriverComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    for (const FName Channel : EmotionChannels)
    {
        const float Current = SmoothedEmotion.FindRef(Channel);
        const float Target = TargetEmotion.FindRef(Channel);
        SmoothedEmotion.Add(Channel, FMath::FInterpTo(Current, Target, FMath::Min(DeltaTime, 0.1f), FMath::Clamp(SmoothingSpeed, 0.1f, 30.0f)));
    }
    EvaluateGaze(DeltaTime);
    ApplyCurrentCurves(DeltaTime);
}

void UFaceCurveDriverComponent::EvaluateGaze(float DeltaTime)
{
    const float Dt = FMath::Min(FMath::Max(DeltaTime, 0.0f), 0.1f);
    const float Speed = FMath::Clamp(SmoothingSpeed, 0.1f, 30.0f);
    auto Smooth = [Dt, Speed](float& Current, float Target)
    {
        Current = FMath::FInterpTo(Current, Target, Dt, Speed);
    };

    // MHR gaze is an additive normalized layer. The host gaze protocol remains
    // the base target; this component remains the sole smoothed gaze output.
    const float MhrYawDegrees = bExternalMhrGazeActive ? ExternalMhrGazeHorizontal * 25.0f : 0.0f;
    const float MhrPitchDegrees = bExternalMhrGazeActive ? ExternalMhrGazeVertical * 15.0f : 0.0f;
    Smooth(GazeParameters.LeftYawDegrees, TargetGazeParameters.LeftYawDegrees + MhrYawDegrees);
    Smooth(GazeParameters.LeftPitchDegrees, TargetGazeParameters.LeftPitchDegrees + MhrPitchDegrees);
    Smooth(GazeParameters.RightYawDegrees, TargetGazeParameters.RightYawDegrees + MhrYawDegrees);
    Smooth(GazeParameters.RightPitchDegrees, TargetGazeParameters.RightPitchDegrees + MhrPitchDegrees);
    Smooth(GazeParameters.BlinkLeft, TargetGazeParameters.BlinkLeft);
    Smooth(GazeParameters.BlinkRight, TargetGazeParameters.BlinkRight);
    Smooth(GazeParameters.AmbientLuminance, TargetGazeParameters.AmbientLuminance);
    GazeParameters.LeftYawDegrees = FMath::Clamp(GazeParameters.LeftYawDegrees, -25.0f, 25.0f);
    GazeParameters.LeftPitchDegrees = FMath::Clamp(GazeParameters.LeftPitchDegrees, -15.0f, 15.0f);
    GazeParameters.RightYawDegrees = FMath::Clamp(GazeParameters.RightYawDegrees, -25.0f, 25.0f);
    GazeParameters.RightPitchDegrees = FMath::Clamp(GazeParameters.RightPitchDegrees, -15.0f, 15.0f);
    GazeParameters.BlinkLeft = FMath::Clamp(GazeParameters.BlinkLeft, 0.0f, 1.0f);
    GazeParameters.BlinkRight = FMath::Clamp(GazeParameters.BlinkRight, 0.0f, 1.0f);
    GazeParameters.AmbientLuminance = FMath::Clamp(GazeParameters.AmbientLuminance, 0.0f, 1.0f);
    GazeParameters.bHasAmbientLuminance = TargetGazeParameters.bHasAmbientLuminance;
}

void UFaceCurveDriverComponent::EvaluateBodyPose(float DeltaTime)
{
    const float Joy = SmoothedEmotion.FindRef(TEXT("joy"));
    const float Sadness = SmoothedEmotion.FindRef(TEXT("sadness"));
    const float Surprise = SmoothedEmotion.FindRef(TEXT("surprise"));
    const float Empathy = SmoothedEmotion.FindRef(TEXT("empathy"));
    const float Interest = SmoothedEmotion.FindRef(TEXT("interest"));
    const float Fatigue = SmoothedEmotion.FindRef(TEXT("fatigue"));
    const float Motivation = SmoothedEmotion.FindRef(TEXT("motivation"));
    const float Curiosity = SmoothedEmotion.FindRef(TEXT("curiosity"));

    // Normalized intent signals, not direct bone rotations. The AnimBP owns
    // rig-specific degrees, additive layering, limits and locomotion blending.
    FCompanionBodyPoseParameters Targets;
    const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
    const float GazeWeight = Now < GazeExpiresAtSeconds ? TargetGazeConfidence : 0.0f;
    Targets.HeadPitch = FMath::Clamp(0.30f * Curiosity + 0.18f * Interest - 0.22f * Fatigue + 0.10f * Sadness + 0.28f * TargetGazePitch * GazeWeight, -1.0f, 1.0f);
    Targets.HeadYaw = FMath::Clamp(0.65f * TargetGazeYaw * GazeWeight, -1.0f, 1.0f);
    Targets.HeadRoll = FMath::Clamp(0.22f * Empathy + 0.12f * Curiosity - 0.10f * Fatigue, -1.0f, 1.0f);
    Targets.TorsoLean = FMath::Clamp(0.28f * Interest + 0.24f * Motivation + 0.10f * Empathy - 0.25f * Fatigue - 0.12f * Sadness, -1.0f, 1.0f);
    Targets.ShoulderLift = FMath::Clamp(0.42f * Surprise + 0.10f * Joy - 0.18f * Fatigue, -1.0f, 1.0f);
    Targets.GestureOpenness = FMath::Clamp(0.42f * Joy + 0.32f * Empathy + 0.25f * Motivation - 0.22f * Sadness, 0.0f, 1.0f);
    Targets.GestureEmphasis = FMath::Clamp(0.55f * Motivation + 0.20f * Surprise + 0.15f * Joy, 0.0f, 1.0f);
    Targets.Attention = FMath::Max(FMath::Clamp(0.40f * Interest + 0.38f * Curiosity + 0.18f * Empathy - 0.20f * Fatigue, 0.0f, 1.0f), GazeWeight);

    const float Dt = FMath::Min(DeltaTime, 0.1f);
    const float Speed = FMath::Clamp(SmoothingSpeed, 0.1f, 30.0f);
    auto Smooth = [Dt, Speed](float& Current, float Target)
    {
        Current = FMath::FInterpTo(Current, Target, Dt, Speed);
    };
    Smooth(BodyPoseParameters.HeadPitch, Targets.HeadPitch);
    Smooth(BodyPoseParameters.HeadYaw, Targets.HeadYaw);
    Smooth(BodyPoseParameters.HeadRoll, Targets.HeadRoll);
    Smooth(BodyPoseParameters.TorsoLean, Targets.TorsoLean);
    Smooth(BodyPoseParameters.ShoulderLift, Targets.ShoulderLift);
    Smooth(BodyPoseParameters.GestureOpenness, Targets.GestureOpenness);
    Smooth(BodyPoseParameters.GestureEmphasis, Targets.GestureEmphasis);
    Smooth(BodyPoseParameters.Attention, Targets.Attention);
}

void UFaceCurveDriverComponent::ApplyCurrentCurves(float DeltaTime)
{
    EvaluateBodyPose(DeltaTime);
    FaceCurves.Reset();
    for (const FCompanionFaceCurveMapping& Mapping : Mappings)
    {
        if (Mapping.CurveName.IsNone() || !TargetEmotion.Contains(Mapping.EmotionChannel)) continue;
        const float Contribution = GetSmoothedEmotion(Mapping.EmotionChannel) *
            FMath::Clamp(Mapping.Weight, 0.0f, 1.0f);
        FaceCurves.FindOrAdd(Mapping.CurveName) += Contribution;
    }

    EvaluateSpeechCurves(FaceCurves, DeltaTime);

    // MHR expression weights are smoothed independently, then composed into
    // the same output map as emotion and speech. Clearing the target map releases
    // the previous expression smoothly instead of leaving a stale face pose.
    const float ExternalSpeed = FMath::Clamp(SmoothingSpeed, 0.1f, 30.0f);
    for (const TPair<FName, float>& ExternalCurve : ExternalFaceCurves)
    {
        SmoothedExternalFaceCurves.FindOrAdd(ExternalCurve.Key);
    }
    for (TPair<FName, float>& ExternalCurve : SmoothedExternalFaceCurves)
    {
        const float Target = ExternalFaceCurves.FindRef(ExternalCurve.Key);
        ExternalCurve.Value = FMath::FInterpTo(ExternalCurve.Value,
            FMath::Clamp(Target, 0.0f, 1.0f), FMath::Min(DeltaTime, 0.1f), ExternalSpeed);
    }
    for (const TPair<FName, float>& ExternalCurve : SmoothedExternalFaceCurves)
    {
        if (ExternalCurve.Value <= KINDA_SMALL_NUMBER) continue;
        float& Combined = FaceCurves.FindOrAdd(ExternalCurve.Key);
        Combined = FMath::Max(Combined, ExternalCurve.Value);
    }

    for (TPair<FName, float>& Curve : FaceCurves)
    {
        Curve.Value = FMath::Clamp(Curve.Value, 0.0f, 1.0f);
    }

    if (bApplyAsMorphTargets && FaceMesh.IsValid())
    {
        for (const TPair<FName, float>& Curve : FaceCurves)
        {
            FaceMesh->SetMorphTarget(Curve.Key, Curve.Value, false);
        }
    }
}
