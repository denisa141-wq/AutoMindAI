#include "FaceCurveDriverComponent.h"

#include "CompanionClientSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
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
    Add(TEXT("fatigue"), TEXT("CTRL_expressions_eyeBlinkL"), 0.35f);
    Add(TEXT("fatigue"), TEXT("CTRL_expressions_eyeBlinkR"), 0.35f);
    Add(TEXT("motivation"), TEXT("CTRL_expressions_mouthCornerPullL"), 0.4f);
    Add(TEXT("motivation"), TEXT("CTRL_expressions_mouthCornerPullR"), 0.4f);
    Add(TEXT("curiosity"), TEXT("CTRL_expressions_browRaiseOuterL"), 0.5f);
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
                Client->OnAvatarState.AddDynamic(this, &UFaceCurveDriverComponent::HandleAvatarState);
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

void UFaceCurveDriverComponent::HandleAvatarState(const FString& Json)
{
    TMap<FName, float> Parsed;
    if (ParseEmotionPayload(Json, Parsed))
    {
        TargetEmotion = MoveTemp(Parsed);
    }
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
        SmoothedEmotion.Add(Channel, FMath::FInterpTo(Current, Target, DeltaTime, SmoothingSpeed));
    }
    ApplyCurrentCurves();
}

void UFaceCurveDriverComponent::ApplyCurrentCurves()
{
    FaceCurves.Reset();
    for (const FCompanionFaceCurveMapping& Mapping : Mappings)
    {
        if (Mapping.CurveName.IsNone() || !TargetEmotion.Contains(Mapping.EmotionChannel)) continue;
        const float Contribution = GetSmoothedEmotion(Mapping.EmotionChannel) *
            FMath::Clamp(Mapping.Weight, 0.0f, 1.0f);
        FaceCurves.FindOrAdd(Mapping.CurveName) += Contribution;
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
