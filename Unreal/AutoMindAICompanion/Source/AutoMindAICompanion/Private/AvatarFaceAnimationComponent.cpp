#include "AvatarFaceAnimationComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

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
    MorphNames.Add(TEXT("jawOpen"), TEXT("jawOpen"));
    MorphNames.Add(TEXT("mouthPucker"), TEXT("mouthPucker"));
    MorphNames.Add(TEXT("mouthFunnel"), TEXT("mouthFunnel"));
    MorphNames.Add(TEXT("mouthClose"), TEXT("mouthClose"));
    MorphNames.Add(TEXT("mouthSmileLeft"), TEXT("mouthSmileLeft"));
    MorphNames.Add(TEXT("mouthSmileRight"), TEXT("mouthSmileRight"));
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
        return;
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
    ManualBlinkLeft = 0.f;
    ManualBlinkRight = 0.f;
    BlinkPhase = 0.f;
    BlinkDirection = 0.f;
    ScheduleNextBlink();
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
    if (!FaceMesh || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) return;

    UpdateAutomaticBlink(DeltaTime);
    ApplySmoothedMorphs(DeltaTime);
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
    Smooth(CurrentInput.Smile, TargetInput.Smile);

    TMap<FName, float> Desired;
    auto Add = [&Desired](const TCHAR* Key, float Weight)
    {
        Desired.Add(FName(Key), FMath::Max(Desired.FindRef(FName(Key)), SafeUnit(Weight)));
    };

    Add(TEXT("eyeBlinkLeft"), CurrentInput.BlinkLeft);
    Add(TEXT("eyeBlinkRight"), CurrentInput.BlinkRight);

    const float H = CurrentInput.GazeHorizontal;
    const float V = CurrentInput.GazeVertical;
    Add(TEXT("eyeLookOutLeft"), FMath::Max(0.f, -H));
    Add(TEXT("eyeLookInLeft"), FMath::Max(0.f, H));
    Add(TEXT("eyeLookOutRight"), FMath::Max(0.f, H));
    Add(TEXT("eyeLookInRight"), FMath::Max(0.f, -H));
    Add(TEXT("eyeLookUpLeft"), FMath::Max(0.f, V));
    Add(TEXT("eyeLookUpRight"), FMath::Max(0.f, V));
    Add(TEXT("eyeLookDownLeft"), FMath::Max(0.f, -V));
    Add(TEXT("eyeLookDownRight"), FMath::Max(0.f, -V));

    Add(TEXT("jawOpen"), CurrentInput.JawOpen);
    Add(TEXT("mouthPucker"), CurrentInput.MouthPucker);
    Add(TEXT("mouthFunnel"), CurrentInput.MouthFunnel);
    Add(TEXT("mouthClose"), CurrentInput.MouthClose);
    Add(TEXT("mouthSmileLeft"), CurrentInput.Smile);
    Add(TEXT("mouthSmileRight"), CurrentInput.Smile);

    for (const TPair<FName, float>& Pair : Desired)
    {
        const FName* MorphName = MorphNames.Find(Pair.Key);
        if (!MorphName || MorphName->IsNone()) continue;
        float& CurrentWeight = CurrentMorphWeights.FindOrAdd(Pair.Key, 0.f);
        CurrentWeight = FMath::FInterpTo(CurrentWeight, Pair.Value,
            FMath::Min(DeltaTime, 0.1f), Speed);
        FaceMesh->SetMorphTarget(*MorphName, SafeUnit(CurrentWeight), false);
    }
}
