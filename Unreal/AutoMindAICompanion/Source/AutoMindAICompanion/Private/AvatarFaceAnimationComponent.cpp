#include "AvatarFaceAnimationComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Logging/LogMacros.h"

namespace
{
    const FName NAME_EyeLookInLeft(TEXT("eyeLookInLeft"));
    const FName NAME_EyeLookOutLeft(TEXT("eyeLookOutLeft"));
    const FName NAME_EyeLookUpLeft(TEXT("eyeLookUpLeft"));
    const FName NAME_EyeLookDownLeft(TEXT("eyeLookDownLeft"));
    const FName NAME_EyeLookInRight(TEXT("eyeLookInRight"));
    const FName NAME_EyeLookOutRight(TEXT("eyeLookOutRight"));
    const FName NAME_EyeLookUpRight(TEXT("eyeLookUpRight"));
    const FName NAME_EyeLookDownRight(TEXT("eyeLookDownRight"));

    float SafeUnit(float Value)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 0.f;
    }

    float SafeSigned(float Value)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, -1.f, 1.f) : 0.f;
    }
}

UAvatarFaceAnimationComponent::UAvatarFaceAnimationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;

    MorphNames.Add(TEXT("eyeBlinkLeft"), TEXT("eyeBlinkLeft"));
    MorphNames.Add(TEXT("eyeBlinkRight"), TEXT("eyeBlinkRight"));
    MorphNames.Add(TEXT("eyeLookInLeft"), NAME_EyeLookInLeft);
    MorphNames.Add(TEXT("eyeLookOutLeft"), NAME_EyeLookOutLeft);
    MorphNames.Add(TEXT("eyeLookUpLeft"), NAME_EyeLookUpLeft);
    MorphNames.Add(TEXT("eyeLookDownLeft"), NAME_EyeLookDownLeft);
    MorphNames.Add(TEXT("eyeLookInRight"), NAME_EyeLookInRight);
    MorphNames.Add(TEXT("eyeLookOutRight"), NAME_EyeLookOutRight);
    MorphNames.Add(TEXT("eyeLookUpRight"), NAME_EyeLookUpRight);
    MorphNames.Add(TEXT("eyeLookDownRight"), NAME_EyeLookDownRight);
    MorphNames.Add(TEXT("cheekPuffLeft"), TEXT("cheekPuffLeft"));
    MorphNames.Add(TEXT("cheekPuffRight"), TEXT("cheekPuffRight"));
    MorphNames.Add(TEXT("jawOpen"), TEXT("jawOpen"));
    MorphNames.Add(TEXT("mouthPucker"), TEXT("mouthPucker"));
    MorphNames.Add(TEXT("mouthFunnel"), TEXT("mouthFunnel"));
    MorphNames.Add(TEXT("mouthClose"), TEXT("mouthClose"));
    MorphNames.Add(TEXT("tongueOut"), TEXT("tongueOut"));
    MorphNames.Add(TEXT("tongueUp"), TEXT("tongueUp"));
    MorphNames.Add(TEXT("tongueDown"), TEXT("tongueDown"));
    MorphNames.Add(TEXT("tongueCurl"), TEXT("tongueCurl"));
    MorphNames.Add(TEXT("mouthSmileLeft"), TEXT("mouthSmileLeft"));
    MorphNames.Add(TEXT("mouthSmileRight"), TEXT("mouthSmileRight"));
    MorphNames.Add(TEXT("mouthFrownLeft"), TEXT("mouthFrownLeft"));
    MorphNames.Add(TEXT("mouthFrownRight"), TEXT("mouthFrownRight"));
    MorphNames.Add(TEXT("browInnerUpLeft"), TEXT("browInnerUpLeft"));
    MorphNames.Add(TEXT("browInnerUpRight"), TEXT("browInnerUpRight"));
    MorphNames.Add(TEXT("browDownLeft"), TEXT("browDownLeft"));
    MorphNames.Add(TEXT("browDownRight"), TEXT("browDownRight"));

    // Official Meta MHR v1.x mapping: face_expr_coeffs[i] -> shape_(45+i).
    MhrExpressionShapeKeyNames.Reserve(72);
    for (int32 Index = 0; Index < 72; ++Index)
    {
        MhrExpressionShapeKeyNames.Add(FName(*FString::Printf(TEXT("shape_%d"), 45 + Index)));
    }
}

void UAvatarFaceAnimationComponent::BeginPlay()
{
    Super::BeginPlay();
    ScheduleNextBlink();
}

void UAvatarFaceAnimationComponent::ApplyAvatarStateJson(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;

    const TSharedPtr<FJsonObject>* Payload = nullptr;
    if (!Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid())
        return;

    // Protocol v1 currently defines gaze as a named target such as "camera".
    // Numeric horizontal/vertical values are also accepted for forward compatibility.
    FString GazeTarget;
    if ((*Payload)->TryGetStringField(TEXT("gaze"), GazeTarget))
    {
        if (GazeTarget.Equals(TEXT("left"), ESearchCase::IgnoreCase))
            SetGaze(-0.75f, 0.f);
        else if (GazeTarget.Equals(TEXT("right"), ESearchCase::IgnoreCase))
            SetGaze(0.75f, 0.f);
        else if (GazeTarget.Equals(TEXT("up"), ESearchCase::IgnoreCase))
            SetGaze(0.f, 0.65f);
        else if (GazeTarget.Equals(TEXT("down"), ESearchCase::IgnoreCase))
            SetGaze(0.f, -0.65f);
        else if (GazeTarget.Equals(TEXT("camera"), ESearchCase::IgnoreCase) ||
                 GazeTarget.Equals(TEXT("center"), ESearchCase::IgnoreCase))
            SetGaze(0.f, 0.f);
    }

    const TSharedPtr<FJsonObject>* GazeObject = nullptr;
    if ((*Payload)->TryGetObjectField(TEXT("gaze"), GazeObject) && GazeObject && GazeObject->IsValid())
    {
        double Horizontal = 0.0;
        double Vertical = 0.0;
        if ((*GazeObject)->TryGetNumberField(TEXT("horizontal"), Horizontal) &&
            (*GazeObject)->TryGetNumberField(TEXT("vertical"), Vertical) &&
            FMath::IsFinite(Horizontal) && FMath::IsFinite(Vertical))
        {
            SetGaze(static_cast<float>(Horizontal), static_cast<float>(Vertical));
        }
    }

    // Emotion channels share this component's morph writer with gaze and speech,
    // preventing separate components from overwriting the same facial targets.
    const TSharedPtr<FJsonObject>* Emotions = nullptr;
    if ((*Payload)->TryGetObjectField(TEXT("emotion"), Emotions) && Emotions && Emotions->IsValid())
    {
        auto ReadEmotion = [&Emotions](const TCHAR* Key)
        {
            double Value = 0.0;
            if (!(*Emotions)->TryGetNumberField(Key, Value) || !FMath::IsFinite(Value)) return 0.f;
            return FMath::Clamp(static_cast<float>(Value), 0.f, 1.f);
        };
        TargetInput.Joy = ReadEmotion(TEXT("joy"));
        TargetInput.Sadness = ReadEmotion(TEXT("sadness"));
        TargetInput.Surprise = ReadEmotion(TEXT("surprise"));
        TargetInput.Empathy = ReadEmotion(TEXT("empathy"));
        TargetInput.Interest = ReadEmotion(TEXT("interest"));
        TargetInput.Fatigue = ReadEmotion(TEXT("fatigue"));
        TargetInput.Motivation = ReadEmotion(TEXT("motivation"));
        TargetInput.Curiosity = ReadEmotion(TEXT("curiosity"));
    }
}

void UAvatarFaceAnimationComponent::ApplySpeechEventJson(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !GetWorld()) return;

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
        const double UtcNowUnixMs =
            static_cast<double>(UtcNow.GetTicks() - UnixEpochTicks) / 10000.0;
        const double StartDeltaMs = PlaybackStartUnixMs - UtcNowUnixMs;
        // Match the host's scheduled audio start; fall back safely for older clients
        // or clock values outside the accepted synchronization window.
        SpeechStartTime = bHasScheduledStart && FMath::IsFinite(PlaybackStartUnixMs) &&
            StartDeltaMs >= -1000.0 && StartDeltaMs <= 5000.0
            ? static_cast<float>(WorldNow + StartDeltaMs / 1000.0)
            : static_cast<float>(WorldNow);
        QueuedVisemes.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
        bSpeechActive = true;
        SetSpeechPose(0.f, 0.f, 0.f, 0.f, 0.f);
        return;
    }

    if (!bSpeechActive || TurnId != ActiveSpeechTurnId) return;
    if (Type == TEXT("speech.ended"))
    {
        bSpeechActive = false;
        QueuedVisemes.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
        SetSpeechPose(0.f, 0.f, 0.f, 0.f, 0.f);
        return;
    }
    if (Type != TEXT("speech.visemes")) return;

    const auto AbortSpeechTurn = [this]()
    {
        bSpeechActive = false;
        ActiveSpeechTurnId.Reset();
        QueuedVisemes.Reset();
        ExpectedSpeechBatchCount = 0;
        LastSpeechBatchIndex = -1;
        LastSpeechVisemeEndMs = -1.0;
        SetSpeechPose(0.f, 0.f, 0.f, 0.f, 0.f);
    };
    const TArray<TSharedPtr<FJsonValue>>* Events = nullptr;
    if (!(*Payload)->TryGetArrayField(TEXT("events"), Events) ||
        !Events || Events->Num() == 0 || Events->Num() > 64)
    {
        AbortSpeechTurn();
        return;
    }

    double BatchIndexNumber = 0.0;
    double BatchCountNumber = 1.0;
    const bool bHasBatchIndex = (*Payload)->TryGetNumberField(TEXT("batch_index"), BatchIndexNumber);
    const bool bHasBatchCount = (*Payload)->TryGetNumberField(TEXT("batch_count"), BatchCountNumber);
    if (bHasBatchIndex != bHasBatchCount ||
        !FMath::IsFinite(BatchIndexNumber) || !FMath::IsFinite(BatchCountNumber) ||
        FMath::FloorToDouble(BatchIndexNumber) != BatchIndexNumber ||
        FMath::FloorToDouble(BatchCountNumber) != BatchCountNumber ||
        BatchCountNumber < 1.0 || BatchCountNumber > 8.0 ||
        BatchIndexNumber < 0.0 || BatchIndexNumber >= BatchCountNumber) {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI: rejected malformed speech viseme batch metadata."));
        AbortSpeechTurn();
        return;
    }
    const int32 BatchIndex = static_cast<int32>(BatchIndexNumber);
    const int32 BatchCount = static_cast<int32>(BatchCountNumber);
    if ((ExpectedSpeechBatchCount == 0 && BatchIndex != 0) ||
        (ExpectedSpeechBatchCount != 0 && BatchCount != ExpectedSpeechBatchCount) ||
        BatchIndex != LastSpeechBatchIndex + 1) {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI: rejected out-of-order speech viseme batch %d/%d for turn %s."),
            BatchIndex, BatchCount, *TurnId);
        AbortSpeechTurn();
        return;
    }
    if (QueuedVisemes.Num() + Events->Num() > 512) {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI: speech viseme queue limit exceeded for turn %s."), *TurnId);
        AbortSpeechTurn();
        return;
    }
    if (ExpectedSpeechBatchCount == 0) ExpectedSpeechBatchCount = BatchCount;
    const float Now = GetWorld()->GetTimeSeconds();
    static const TSet<FString> AllowedVisemes = {
        TEXT("sil"), TEXT("PP"), TEXT("FF"), TEXT("TH"), TEXT("DD"),
        TEXT("kk"), TEXT("CH"), TEXT("SS"), TEXT("nn"), TEXT("RR"),
        TEXT("aa"), TEXT("E"), TEXT("ih"), TEXT("oh"), TEXT("ou"),
        TEXT("RU_DENTAL"), TEXT("RU_PALATAL"), TEXT("RU_SIBILANT"),
        TEXT("RU_POSTALVEOLAR"), TEXT("RU_VELAR"), TEXT("RU_TRILL"), TEXT("RU_LATERAL")
    };

    TArray<FQueuedVisemeEvent> ParsedBatch;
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
        double OffsetMs = 0.0, DurationMs = 0.0, Weight = 0.0;
        FString Viseme;
        if (!Event->TryGetNumberField(TEXT("offset_ms"), OffsetMs) ||
            !Event->TryGetNumberField(TEXT("duration_ms"), DurationMs) ||
            !Event->TryGetNumberField(TEXT("weight"), Weight) ||
            !Event->TryGetStringField(TEXT("viseme"), Viseme) ||
            !FMath::IsFinite(OffsetMs) || !FMath::IsFinite(DurationMs) || !FMath::IsFinite(Weight) ||
            OffsetMs < 0.0 || OffsetMs > 30000.0 || DurationMs < 1.0 || DurationMs > 2000.0 ||
            Weight < 0.0 || Weight > 1.0 || !AllowedVisemes.Contains(Viseme) ||
            OffsetMs < PreviousEventEndMs)
        {
            AbortSpeechTurn();
            return;
        }

        PreviousEventEndMs = OffsetMs + DurationMs;
        FQueuedVisemeEvent Queued;
        Queued.StartSeconds = SpeechStartTime + static_cast<float>(OffsetMs / 1000.0);
        Queued.EndSeconds = Queued.StartSeconds + static_cast<float>(DurationMs / 1000.0);
        Queued.Viseme = Viseme;
        Queued.Weight = static_cast<float>(Weight);
        if (Queued.EndSeconds > Now) ParsedBatch.Add(MoveTemp(Queued));
    }
    QueuedVisemes.Append(MoveTemp(ParsedBatch));
    QueuedVisemes.Sort([](const FQueuedVisemeEvent& A, const FQueuedVisemeEvent& B)
    { return A.StartSeconds < B.StartSeconds; });
    LastSpeechVisemeEndMs = PreviousEventEndMs;
    LastSpeechBatchIndex = BatchIndex;
}
void UAvatarFaceAnimationComponent::SetGaze(float Horizontal, float Vertical)
{
    TargetInput.GazeHorizontal = SafeSigned(Horizontal);
    TargetInput.GazeVertical = SafeSigned(Vertical);
}

void UAvatarFaceAnimationComponent::SetBlink(float Left, float Right)
{
    ManualBlinkLeft = SafeUnit(Left);
    ManualBlinkRight = SafeUnit(Right);
    TargetInput.BlinkLeft = ManualBlinkLeft;
    TargetInput.BlinkRight = ManualBlinkRight;
}

void UAvatarFaceAnimationComponent::SetSpeechPose(float InJawOpen, float InMouthPucker,
    float InMouthFunnel, float InMouthClose, float InSmile)
{
    TargetInput.JawOpen = SafeUnit(InJawOpen);
    TargetInput.MouthPucker = SafeUnit(InMouthPucker);
    TargetInput.MouthFunnel = SafeUnit(InMouthFunnel);
    TargetInput.MouthClose = SafeUnit(InMouthClose);
    TargetInput.Smile = SafeUnit(InSmile);
    // Manual/start/end speech poses must also clear residual tongue articulation.
    TargetInput.TongueOut = 0.f;
    TargetInput.TongueUp = 0.f;
    TargetInput.TongueDown = 0.f;
    TargetInput.TongueCurl = 0.f;
}

void UAvatarFaceAnimationComponent::SetExternalMorphWeights(const TMap<FName, float>& Weights)
{
    ExternalMorphWeights.Reset();
    for (const TPair<FName, float>& Pair : Weights)
    {
        if (!Pair.Key.IsNone())
        {
            ExternalMorphWeights.Add(Pair.Key, SafeUnit(Pair.Value));
        }
    }
}

void UAvatarFaceAnimationComponent::ClearExternalMorphWeights()
{
    ExternalMorphWeights.Reset();
}

bool UAvatarFaceAnimationComponent::SetExternalMhrExpressionCoefficients(
    const TArray<float>& Coefficients)
{
    if (!FaceMesh || !FaceMesh->GetSkeletalMeshAsset())
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR face: native expression input rejected because FaceMesh has no SkeletalMesh asset assigned."));
        return false;
    }
    if (Coefficients.Num() != 72 || MhrExpressionShapeKeyNames.Num() != 72)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR face: expected exactly 72 native expression coefficients."));
        return false;
    }

    TArray<float> Validated;
    Validated.Reserve(72);
    for (const float Value : Coefficients)
    {
        if (!FMath::IsFinite(Value))
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI MHR face: rejected non-finite native expression coefficient."));
            return false;
        }
        Validated.Add(SafeSigned(Value));
    }

    ExternalMhrExpressionCoefficients = MoveTemp(Validated);
    if (CurrentMhrExpressionCoefficients.Num() != 72)
    {
        CurrentMhrExpressionCoefficients.SetNumZeroed(72);
    }
    bMhrExpressionLayerNeedsRelease = true;
    return true;
}

void UAvatarFaceAnimationComponent::ClearExternalMhrExpressionCoefficients()
{
    ExternalMhrExpressionCoefficients.Reset();
    if (CurrentMhrExpressionCoefficients.Num() == 72)
    {
        bMhrExpressionLayerNeedsRelease = true;
    }
}

void UAvatarFaceAnimationComponent::SetAutomaticBlinkEnabled(bool bEnabled)
{
    bEnableAutomaticBlink = bEnabled;
    if (!bEnabled)
    {
        BlinkPhase = 0.f;
        BlinkDirection = 0.f;
        ManualBlinkLeft = 0.f;
        ManualBlinkRight = 0.f;
        TargetInput.BlinkLeft = 0.f;
        TargetInput.BlinkRight = 0.f;
    }
    else
    {
        ScheduleNextBlink();
    }
}

void UAvatarFaceAnimationComponent::ResetFacePose()
{
    TargetInput = FCompanionFaceAnimationInput{};
    ExternalMorphWeights.Reset();
    ClearExternalMhrExpressionCoefficients();
    ManualBlinkLeft = 0.f;
    ManualBlinkRight = 0.f;
    BlinkPhase = 0.f;
    BlinkDirection = 0.f;
    ScheduleNextBlink();
}

void UAvatarFaceAnimationComponent::SetQualityUpdateRate(int32 UpdatesPerSecond)
{
    const int32 SafeRate = FMath::Clamp(UpdatesPerSecond, 5, 120);
    if (!bHasQualityTickInterval)
    {
        PreviousQualityTickInterval = PrimaryComponentTick.TickInterval;
        bHasQualityTickInterval = true;
    }
    PrimaryComponentTick.TickInterval = 1.f / static_cast<float>(SafeRate);
}

void UAvatarFaceAnimationComponent::RestoreQualityUpdateRate()
{
    if (!bHasQualityTickInterval) return;
    PrimaryComponentTick.TickInterval = PreviousQualityTickInterval;
    PreviousQualityTickInterval = 0.f;
    bHasQualityTickInterval = false;
}

void UAvatarFaceAnimationComponent::ScheduleNextBlink()
{
    if (!GetWorld()) return;
    const float MinInterval = FMath::Max(1.f, FMath::Min(BlinkIntervalMinSeconds, BlinkIntervalMaxSeconds));
    const float MaxInterval = FMath::Max(MinInterval, FMath::Max(BlinkIntervalMinSeconds, BlinkIntervalMaxSeconds));
    NextBlinkTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(MinInterval, MaxInterval);
}

void UAvatarFaceAnimationComponent::UpdateAutomaticBlink(float DeltaTime)
{
    if (!bEnableAutomaticBlink || !GetWorld()) return;

    if (BlinkDirection == 0.f && GetWorld()->GetTimeSeconds() >= NextBlinkTime)
        BlinkDirection = 1.f;

    if (BlinkDirection != 0.f)
    {
        BlinkPhase = FMath::Clamp(BlinkPhase + BlinkDirection * DeltaTime * 7.5f, 0.f, 1.f);
        if (BlinkPhase >= 1.f) BlinkDirection = -1.f;
        if (BlinkPhase <= 0.f && BlinkDirection < 0.f)
        {
            BlinkDirection = 0.f;
            ScheduleNextBlink();
        }
    }

    TargetInput.BlinkLeft = FMath::Max(ManualBlinkLeft, BlinkPhase);
    TargetInput.BlinkRight = FMath::Max(ManualBlinkRight, BlinkPhase);
}

void UAvatarFaceAnimationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    // A component pointer can exist while its SkeletalMesh asset is still
    // unassigned in a test actor/Blueprint. Do not silently run morph writes
    // against an empty component.
    if (!FaceMesh || !FaceMesh->GetSkeletalMeshAsset() ||
        !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) return;

    UpdateAutomaticBlink(DeltaTime);
    EvaluateSpeechVisemes();
    ApplySmoothedMorphs(DeltaTime);
}

void UAvatarFaceAnimationComponent::EvaluateSpeechVisemes()
{
    if (!bSpeechActive || !GetWorld()) return;
    const float Now = GetWorld()->GetTimeSeconds();
    float Jaw = 0.f, Pucker = 0.f, Funnel = 0.f, Close = 0.f, Smile = 0.f;
    float TongueOut = 0.f, TongueUp = 0.f, TongueDown = 0.f, TongueCurl = 0.f;
    for (int32 Index = QueuedVisemes.Num() - 1; Index >= 0; --Index)
    {
        const FQueuedVisemeEvent& Event = QueuedVisemes[Index];
        if (Event.EndSeconds <= Now) { QueuedVisemes.RemoveAt(Index, 1, EAllowShrinking::No); continue; }
        if (Now < Event.StartSeconds) continue;
        const float W = SafeUnit(Event.Weight);
        const FString& V = Event.Viseme;
        if (V == TEXT("PP")) Close = FMath::Max(Close, W);
        else if (V == TEXT("FF")) { Pucker = FMath::Max(Pucker, 0.25f * W); Funnel = FMath::Max(Funnel, 0.2f * W); Jaw = FMath::Max(Jaw, 0.1f * W); }
        else if (V == TEXT("TH")) { Jaw = FMath::Max(Jaw, 0.18f * W); Close = FMath::Max(Close, 0.08f * W); TongueOut = FMath::Max(TongueOut, 0.28f * W); }
        else if (V == TEXT("DD") || V == TEXT("nn")) { Jaw = FMath::Max(Jaw, (V == TEXT("DD") ? 0.28f : 0.18f) * W); TongueUp = FMath::Max(TongueUp, 0.62f * W); }
        else if (V == TEXT("kk")) Jaw = FMath::Max(Jaw, 0.32f * W);
        else if (V == TEXT("CH")) { Jaw = FMath::Max(Jaw, 0.2f * W); Pucker = FMath::Max(Pucker, 0.18f * W); Funnel = FMath::Max(Funnel, 0.32f * W); }
        else if (V == TEXT("SS")) Jaw = FMath::Max(Jaw, 0.12f * W);
        else if (V == TEXT("RR")) { Jaw = FMath::Max(Jaw, 0.22f * W); Pucker = FMath::Max(Pucker, 0.35f * W); TongueCurl = FMath::Max(TongueCurl, 0.55f * W); }
        else if (V == TEXT("aa")) Jaw = FMath::Max(Jaw, 0.88f * W);
        else if (V == TEXT("E")) { Jaw = FMath::Max(Jaw, 0.36f * W); Smile = FMath::Max(Smile, 0.24f * W); }
        else if (V == TEXT("ih")) { Jaw = FMath::Max(Jaw, 0.25f * W); Smile = FMath::Max(Smile, 0.14f * W); }
        else if (V == TEXT("oh")) { Jaw = FMath::Max(Jaw, 0.46f * W); Funnel = FMath::Max(Funnel, 0.78f * W); }
        else if (V == TEXT("ou")) { Jaw = FMath::Max(Jaw, 0.25f * W); Pucker = FMath::Max(Pucker, 0.86f * W); }
        // Russian articulation groups use the available generic tongue morphs.
        // They are intentionally approximate; the MetaHuman path has dedicated
        // tongue-control curves for these seven groups.
        else if (V == TEXT("RU_DENTAL")) { Jaw = FMath::Max(Jaw, 0.16f * W); TongueUp = FMath::Max(TongueUp, 0.62f * W); }
        else if (V == TEXT("RU_PALATAL")) { Jaw = FMath::Max(Jaw, 0.18f * W); TongueUp = FMath::Max(TongueUp, 0.48f * W); TongueOut = FMath::Max(TongueOut, 0.12f * W); }
        else if (V == TEXT("RU_SIBILANT")) { Jaw = FMath::Max(Jaw, 0.12f * W); TongueCurl = FMath::Max(TongueCurl, 0.12f * W); }
        else if (V == TEXT("RU_POSTALVEOLAR")) { Jaw = FMath::Max(Jaw, 0.20f * W); Pucker = FMath::Max(Pucker, 0.16f * W); Funnel = FMath::Max(Funnel, 0.12f * W); TongueUp = FMath::Max(TongueUp, 0.22f * W); }
        else if (V == TEXT("RU_VELAR")) { Jaw = FMath::Max(Jaw, 0.24f * W); TongueDown = FMath::Max(TongueDown, 0.12f * W); }
        else if (V == TEXT("RU_TRILL")) { Jaw = FMath::Max(Jaw, 0.20f * W); TongueCurl = FMath::Max(TongueCurl, 0.50f * W); }
        else if (V == TEXT("RU_LATERAL")) { Jaw = FMath::Max(Jaw, 0.16f * W); TongueOut = FMath::Max(TongueOut, 0.12f * W); TongueCurl = FMath::Max(TongueCurl, 0.15f * W); }
    }
    TargetInput.JawOpen = Jaw;
    TargetInput.MouthPucker = Pucker;
    TargetInput.MouthFunnel = Funnel;
    TargetInput.MouthClose = Close;
    TargetInput.Smile = Smile;
    TargetInput.TongueOut = TongueOut;
    TargetInput.TongueUp = TongueUp;
    TargetInput.TongueDown = TongueDown;
    TargetInput.TongueCurl = TongueCurl;
}
void UAvatarFaceAnimationComponent::ApplySmoothedMorphs(float DeltaTime)
{
    const float Speed = FMath::Clamp(MorphSmoothingSpeed, 0.1f, 30.f);
    auto Smooth = [Speed, DeltaTime](float& Current, float Target)
    {
        Current = FMath::FInterpTo(Current, Target, FMath::Min(DeltaTime, 0.1f), Speed);
    };

    Smooth(CurrentInput.GazeHorizontal, TargetInput.GazeHorizontal);
    Smooth(CurrentInput.GazeVertical, TargetInput.GazeVertical);
    Smooth(CurrentInput.BlinkLeft, TargetInput.BlinkLeft);
    Smooth(CurrentInput.BlinkRight, TargetInput.BlinkRight);
    Smooth(CurrentInput.JawOpen, TargetInput.JawOpen);
    Smooth(CurrentInput.MouthPucker, TargetInput.MouthPucker);
    Smooth(CurrentInput.MouthFunnel, TargetInput.MouthFunnel);
    Smooth(CurrentInput.MouthClose, TargetInput.MouthClose);
    Smooth(CurrentInput.TongueOut, TargetInput.TongueOut);
    Smooth(CurrentInput.TongueUp, TargetInput.TongueUp);
    Smooth(CurrentInput.TongueDown, TargetInput.TongueDown);
    Smooth(CurrentInput.TongueCurl, TargetInput.TongueCurl);
    Smooth(CurrentInput.Smile, TargetInput.Smile);
    Smooth(CurrentInput.Joy, TargetInput.Joy);
    Smooth(CurrentInput.Sadness, TargetInput.Sadness);
    Smooth(CurrentInput.Surprise, TargetInput.Surprise);
    Smooth(CurrentInput.Empathy, TargetInput.Empathy);
    Smooth(CurrentInput.Interest, TargetInput.Interest);
    Smooth(CurrentInput.Fatigue, TargetInput.Fatigue);
    Smooth(CurrentInput.Motivation, TargetInput.Motivation);
    Smooth(CurrentInput.Curiosity, TargetInput.Curiosity);

    TMap<FName, float> Desired;
    auto Add = [&Desired](const TCHAR* Key, float Weight)
    {
        Desired.Add(FName(Key), FMath::Max(Desired.FindRef(FName(Key)), SafeUnit(Weight)));
    };

    Add(TEXT("eyeBlinkLeft"), CurrentInput.BlinkLeft);
    Add(TEXT("eyeBlinkRight"), CurrentInput.BlinkRight);

    // Positive horizontal gaze means screen-right: the left eye abducts
    // (looks out) and the right eye adducts (looks in). Native MHR frames
    // already drive shape_59..shape_66, so do not also write semantic gaze
    // morphs while that layer is active or being released.
    const bool bNativeMhrOwnsGaze =
        ExternalMhrExpressionCoefficients.Num() == 72 || bMhrExpressionLayerNeedsRelease;
    if (!bNativeMhrOwnsGaze)
    {
        const float H = CurrentInput.GazeHorizontal;
        const float V = CurrentInput.GazeVertical;
        Add(TEXT("eyeLookOutLeft"), FMath::Max(0.f, H));
        Add(TEXT("eyeLookInLeft"), FMath::Max(0.f, -H));
        Add(TEXT("eyeLookOutRight"), FMath::Max(0.f, -H));
        Add(TEXT("eyeLookInRight"), FMath::Max(0.f, H));
        Add(TEXT("eyeLookUpLeft"), FMath::Max(0.f, V));
        Add(TEXT("eyeLookUpRight"), FMath::Max(0.f, V));
        Add(TEXT("eyeLookDownLeft"), FMath::Max(0.f, -V));
        Add(TEXT("eyeLookDownRight"), FMath::Max(0.f, -V));
    }

    Add(TEXT("jawOpen"), CurrentInput.JawOpen);
    Add(TEXT("mouthPucker"), CurrentInput.MouthPucker);
    Add(TEXT("mouthFunnel"), CurrentInput.MouthFunnel);
    Add(TEXT("mouthClose"), CurrentInput.MouthClose);
    Add(TEXT("tongueOut"), CurrentInput.TongueOut);
    Add(TEXT("tongueUp"), CurrentInput.TongueUp);
    Add(TEXT("tongueDown"), CurrentInput.TongueDown);
    Add(TEXT("tongueCurl"), CurrentInput.TongueCurl);
    Add(TEXT("mouthSmileLeft"), FMath::Max(CurrentInput.Smile, CurrentInput.Joy));
    Add(TEXT("mouthSmileRight"), FMath::Max(CurrentInput.Smile, CurrentInput.Joy));
    Add(TEXT("mouthFrownLeft"), CurrentInput.Sadness);
    Add(TEXT("mouthFrownRight"), CurrentInput.Sadness);
    Add(TEXT("jawOpen"), CurrentInput.Surprise);
    Add(TEXT("browInnerUpLeft"), FMath::Max(CurrentInput.Surprise, FMath::Max(CurrentInput.Empathy, CurrentInput.Interest)));
    Add(TEXT("browInnerUpRight"), FMath::Max3(CurrentInput.Surprise, CurrentInput.Empathy, CurrentInput.Interest));
    // Fatigue must not drive the blink morph as a sustained value.
    // Blinking is owned exclusively by the automatic/manual blink controller.
    Add(TEXT("browDownLeft"), CurrentInput.Motivation);
    Add(TEXT("browDownRight"), CurrentInput.Motivation);
    Add(TEXT("mouthPucker"), CurrentInput.Curiosity);

    // External expression inputs share the same smoothing and morph writer.
    // Max-composition prevents MHR from destructively replacing emotion/speech.
    for (const TPair<FName, float>& Pair : ExternalMorphWeights)
    {
        float& DesiredWeight = Desired.FindOrAdd(Pair.Key);
        DesiredWeight = FMath::Max(DesiredWeight, SafeUnit(Pair.Value));
    }

    for (const TPair<FName, float>& Pair : Desired)
    {
        const FName* MorphName = MorphNames.Find(Pair.Key);
        if (!MorphName || MorphName->IsNone()) continue;
        float& CurrentWeight = CurrentMorphWeights.FindOrAdd(Pair.Key, 0.f);
        CurrentWeight = FMath::FInterpTo(CurrentWeight, Pair.Value,
            FMath::Min(DeltaTime, 0.1f), Speed);
        FaceMesh->SetMorphTarget(*MorphName, SafeUnit(CurrentWeight), false);
    }

    // Targets that were supplied only by the external layer (for example cheek
    // puff) must also return to neutral after that layer is cleared.
    for (TPair<FName, float>& Current : CurrentMorphWeights)
    {
        if (Desired.Contains(Current.Key)) continue;
        Current.Value = FMath::FInterpTo(Current.Value, 0.0f,
            FMath::Min(DeltaTime, 0.1f), Speed);
        const FName* MorphName = MorphNames.Find(Current.Key);
        if (MorphName && !MorphName->IsNone())
        {
            FaceMesh->SetMorphTarget(*MorphName, SafeUnit(Current.Value), false);
        }
    }

    // Native MHR facial blendshapes are a distinct signed layer: coefficient i
    // drives shape_(45+i). They do not overwrite the semantic speech/emotion layer.
    if (bMhrExpressionLayerNeedsRelease && MhrExpressionShapeKeyNames.Num() == 72)
    {
        if (CurrentMhrExpressionCoefficients.Num() != 72)
        {
            CurrentMhrExpressionCoefficients.SetNumZeroed(72);
        }
        const bool bHasTargetFrame = ExternalMhrExpressionCoefficients.Num() == 72;
        bool bHasResidual = false;
        for (int32 Index = 0; Index < 72; ++Index)
        {
            const float Target = bHasTargetFrame
                ? SafeSigned(ExternalMhrExpressionCoefficients[Index]) : 0.0f;
            float& Current = CurrentMhrExpressionCoefficients[Index];
            Current = FMath::FInterpTo(Current, Target,
                FMath::Min(DeltaTime, 0.1f), Speed);
            bHasResidual |= FMath::Abs(Current) > 0.001f;
            FaceMesh->SetMorphTarget(MhrExpressionShapeKeyNames[Index], SafeSigned(Current), false);
        }
        if (!bHasTargetFrame && !bHasResidual)
        {
            for (int32 Index = 0; Index < 72; ++Index)
            {
                FaceMesh->SetMorphTarget(MhrExpressionShapeKeyNames[Index], 0.0f, false);
            }
            CurrentMhrExpressionCoefficients.Reset();
            bMhrExpressionLayerNeedsRelease = false;
        }
    }
}
