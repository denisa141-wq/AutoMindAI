#include "MhrExpressionRuntimeComponent.h"

#include "AvatarFaceAnimationComponent.h"
#include "FaceCurveDriverComponent.h"
#include "GameFramework/Actor.h"
#include "CompanionClientSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    struct FMhrMorphBinding
    {
        const TCHAR* Name;
        int32 Index;
    };

    // Keep these reviewed indices synchronized with assets/mhr_expression_map_v1.json
    // and src/avatar/mhr_expression_adapter.cpp.
    constexpr FMhrMorphBinding MhrBindings[] = {
        {TEXT("browDownLeft"), 0},
        {TEXT("browDownRight"), 1},
        {TEXT("cheekPuffLeft"), 2},
        {TEXT("cheekPuffRight"), 3},
        {TEXT("eyeBlinkLeft"), 12},
        {TEXT("eyeBlinkRight"), 13},
        {TEXT("browInnerUpLeft"), 22},
        {TEXT("browInnerUpRight"), 23},
        {TEXT("jawOpen"), 24},
        {TEXT("mouthFrownLeft"), 30},
        {TEXT("mouthFrownRight"), 31},
        {TEXT("mouthSmileLeft"), 32},
        {TEXT("mouthSmileRight"), 33}
    };
}

UMhrExpressionRuntimeComponent::UMhrExpressionRuntimeComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UMhrExpressionRuntimeComponent::TickComponent(
    float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bAudio2FaceStreamActive || !GetWorld()) return;

    const float Timeout = FMath::Clamp(Audio2FaceFrameTimeoutSeconds, 0.1f, 3.0f);
    if (GetWorld()->GetTimeSeconds() - LastAudio2FaceFrameSeconds > Timeout)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI Audio2Face: frame stream timed out; releasing curves to neutral and returning control to host."));
        ClearExpression();
    }
}

void UMhrExpressionRuntimeComponent::BeginPlay()
{
    Super::BeginPlay();
    ResolveTargetComponents();

    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Companion = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Companion->OnMhrExpressionFrame.AddDynamic(this,
                    &UMhrExpressionRuntimeComponent::HandleMhrExpressionFrame);
            }
        }
    }
}

void UMhrExpressionRuntimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Companion = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Companion->OnMhrExpressionFrame.RemoveDynamic(this,
                    &UMhrExpressionRuntimeComponent::HandleMhrExpressionFrame);
            }
        }
    }
    ClearExpression();
    Super::EndPlay(EndPlayReason);
}

void UMhrExpressionRuntimeComponent::HandleMhrExpressionFrame(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;

    FString Type;
    if (!Root->TryGetStringField(TEXT("type"), Type)) return;
    if (Type == TEXT("avatar.mhr.expression.cleared"))
    {
        if (!bAudio2FaceStreamActive) ClearExpression();
        return;
    }
    if (Type != TEXT("avatar.mhr.expression")) return;
    // The host remains the fallback source when the Audio2Face stream is inactive.
    if (bAudio2FaceStreamActive) return;

    const TSharedPtr<FJsonObject>* Payload = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid() ||
        !(*Payload)->TryGetArrayField(TEXT("coefficients"), Values) || !Values || Values->Num() != 72)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI MHR: rejected expression frame; expected 72 coefficients."));
        return;
    }

    TArray<float> Coefficients;
    Coefficients.Reserve(72);
    for (const TSharedPtr<FJsonValue>& Value : *Values)
    {
        if (!Value.IsValid() || Value->Type != EJson::Number)
        {
            UE_LOG(LogTemp, Warning, TEXT("AutoMindAI MHR: rejected expression frame with a non-numeric coefficient."));
            return;
        }
        const double Number = Value->AsNumber();
        if (!FMath::IsFinite(Number))
        {
            UE_LOG(LogTemp, Warning, TEXT("AutoMindAI MHR: rejected expression frame with a non-finite coefficient."));
            return;
        }
        Coefficients.Add(static_cast<float>(FMath::Clamp(Number, 0.0, 1.0)));
    }

    SubmitExpressionCoefficients(Coefficients);
}

float UMhrExpressionRuntimeComponent::SafeWeight(float Value)
{
    return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : 0.0f;
}

void UMhrExpressionRuntimeComponent::ResolveTargetComponents()
{
    if (!bAutoFindTargetComponent || !GetOwner())
    {
        return;
    }

    if (OutputMode == EMhrExpressionOutput::AvatarMorphTargets && !AvatarFaceComponent)
    {
        AvatarFaceComponent = GetOwner()->FindComponentByClass<UAvatarFaceAnimationComponent>();
    }
    else if (OutputMode == EMhrExpressionOutput::MetaHumanFaceCurves && !FaceCurveDriver)
    {
        FaceCurveDriver = GetOwner()->FindComponentByClass<UFaceCurveDriverComponent>();
    }
}

bool UMhrExpressionRuntimeComponent::SubmitExpressionCoefficients(const TArray<float>& Coefficients)
{
    if (bAudio2FaceStreamActive)
    {
        return false;
    }
    if (Coefficients.Num() != 72)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR: expected exactly 72 expression coefficients, received %d."),
            Coefficients.Num());
        return false;
    }

    ResolveTargetComponents();

    TMap<FName, float> MorphWeights;
    MorphWeights.Reserve(14);
    for (const FMhrMorphBinding& Binding : MhrBindings)
    {
        MorphWeights.Add(FName(Binding.Name), SafeWeight(Coefficients[Binding.Index]));
    }

    // MHR exposes bilateral pucker channels. The canonical AutoMindAI contract
    // uses one symmetric channel, so combine them by arithmetic mean.
    MorphWeights.Add(TEXT("mouthPucker"),
        (SafeWeight(Coefficients[40]) + SafeWeight(Coefficients[41])) * 0.5f);

    if (OutputMode == EMhrExpressionOutput::AvatarMorphTargets)
    {
        if (!AvatarFaceComponent)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI MHR: AvatarFaceAnimationComponent is not available."));
            return false;
        }
        if (!AvatarFaceComponent->FaceMesh)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI MHR: AvatarFaceAnimationComponent has no FaceMesh assigned."));
            return false;
        }
        AvatarFaceComponent->SetExternalMorphWeights(MorphWeights);
        return true;
    }

    if (!FaceCurveDriver)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR: FaceCurveDriverComponent is not available."));
        return false;
    }

    TMap<FName, float> FaceCurves;
    FaceCurves.Reserve(MorphWeights.Num());
    for (const TPair<FName, float>& Morph : MorphWeights)
    {
        const FName* CurveName = MetaHumanCurveNames.Find(Morph.Key);
        if (!CurveName || CurveName->IsNone())
        {
            continue;
        }
        FaceCurves.Add(*CurveName, Morph.Value);
    }

    if (FaceCurves.IsEmpty())
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR: no MetaHuman curve names are configured for the reviewed expression channels."));
        return false;
    }
    FaceCurveDriver->SetExternalFaceCurves(FaceCurves);
    return true;
}

bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame(
    const TMap<FName, float>& BlendshapeWeights, int64 TimestampMicroseconds)
{
    if (InputProvider != EMhrExpressionInput::NvidiaAudio2FaceArkit52 ||
        OutputMode != EMhrExpressionOutput::MetaHumanFaceCurves ||
        TimestampMicroseconds < 0 ||
        TimestampMicroseconds <= LastAudio2FaceTimestampMicroseconds)
    {
        return false;
    }

    ResolveTargetComponents();
    if (!FaceCurveDriver || FaceCurveDriver->bApplyAsMorphTargets ||
        Audio2FaceToMetaHumanCurveNames.IsEmpty())
    {
        return false;
    }

    TMap<FName, float> Curves;
    TSet<FName> UsedTargets;
    for (const TPair<FName, FName>& Mapping : Audio2FaceToMetaHumanCurveNames)
    {
        if (Mapping.Key.IsNone() || Mapping.Value.IsNone() || UsedTargets.Contains(Mapping.Value))
        {
            return false;
        }
        UsedTargets.Add(Mapping.Value);

        const float* Weight = BlendshapeWeights.Find(Mapping.Key);
        if (!Weight)
        {
            return false; // Require a complete configured frame; never clear curves from a partial update.
        }
        if (!FMath::IsFinite(*Weight) || *Weight < 0.0f || *Weight > 1.0f)
        {
            return false;
        }
        Curves.Add(Mapping.Value, *Weight);
    }

    if (Curves.IsEmpty())
    {
        return false;
    }

    FaceCurveDriver->SetExternalFaceCurves(Curves);
    LastAudio2FaceTimestampMicroseconds = TimestampMicroseconds;
    LastAudio2FaceFrameSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
    bAudio2FaceStreamActive = true;
    return true;
}

void UMhrExpressionRuntimeComponent::ClearExpression()
{
    LastAudio2FaceTimestampMicroseconds = -1;
    bAudio2FaceStreamActive = false;
    LastAudio2FaceFrameSeconds = 0.0f;
    ResolveTargetComponents();
    if (OutputMode == EMhrExpressionOutput::AvatarMorphTargets)
    {
        if (AvatarFaceComponent)
        {
            AvatarFaceComponent->ClearExternalMorphWeights();
        }
        return;
    }

    if (FaceCurveDriver)
    {
        FaceCurveDriver->ClearExternalFaceCurves();
    }
}

TArray<FString> UMhrExpressionRuntimeComponent::GetMetaHumanCurveInventoryWarnings(
    const TArray<FName>& AvailableCurveNames) const
{
    TArray<FString> Warnings;
    if (InputProvider == EMhrExpressionInput::NvidiaAudio2FaceArkit52)
    {
        if (AvailableCurveNames.IsEmpty())
        {
            Warnings.Add(TEXT("No MetaHuman curve inventory was supplied; Audio2Face targets remain unverified."));
            return Warnings;
        }
        TSet<FName> Available;
        for (const FName CurveName : AvailableCurveNames)
        {
            if (!CurveName.IsNone()) Available.Add(CurveName);
        }
        TSet<FName> Targets;
        for (const TPair<FName, FName>& Mapping : Audio2FaceToMetaHumanCurveNames)
        {
            if (Mapping.Key.IsNone() || Mapping.Value.IsNone())
            {
                Warnings.Add(TEXT("Audio2Face mapping contains an empty source or target name."));
                continue;
            }
            if (Targets.Contains(Mapping.Value))
                Warnings.Add(FString::Printf(TEXT("Multiple Audio2Face sources target MetaHuman curve '%s'."), *Mapping.Value.ToString()));
            Targets.Add(Mapping.Value);
            if (!Available.Contains(Mapping.Value))
                Warnings.Add(FString::Printf(TEXT("Audio2Face target curve '%s' is absent from the supplied rig inventory."), *Mapping.Value.ToString()));
        }
        return Warnings;
    }

    if (AvailableCurveNames.IsEmpty())
    {
        Warnings.Add(TEXT("No MetaHuman curve inventory was supplied; MHR curve mappings remain unvalidated."));
        return Warnings;
    }

    TSet<FName> Available;
    for (const FName CurveName : AvailableCurveNames)
    {
        if (!CurveName.IsNone())
        {
            Available.Add(CurveName);
        }
    }

    for (const FMhrMorphBinding& Binding : MhrBindings)
    {
        const FName MorphName(Binding.Name);
        const FName* CurveName = MetaHumanCurveNames.Find(MorphName);
        if (!CurveName || CurveName->IsNone())
        {
            Warnings.Add(FString::Printf(
                TEXT("MHR morph '%s' has no configured MetaHuman curve."), Binding.Name));
            continue;
        }
        if (!Available.Contains(*CurveName))
        {
            Warnings.Add(FString::Printf(
                TEXT("MHR curve '%s' for morph '%s' is absent from the supplied rig inventory."),
                *CurveName->ToString(), Binding.Name));
        }
    }

    const FName* PuckerCurve = MetaHumanCurveNames.Find(FName(TEXT("mouthPucker")));
    if (!PuckerCurve || PuckerCurve->IsNone())
    {
        Warnings.Add(TEXT("MHR morph 'mouthPucker' has no configured MetaHuman curve."));
    }
    else if (!Available.Contains(*PuckerCurve))
    {
        Warnings.Add(FString::Printf(
            TEXT("MHR curve '%s' for morph 'mouthPucker' is absent from the supplied rig inventory."),
            *PuckerCurve->ToString()));
    }

    return Warnings;
}

TArray<FString> UMhrExpressionRuntimeComponent::GetValidationWarnings() const
{
    TArray<FString> Warnings;

    if (InputProvider == EMhrExpressionInput::NvidiaAudio2FaceArkit52)
    {
        if (OutputMode != EMhrExpressionOutput::MetaHumanFaceCurves)
            Warnings.Add(TEXT("NVIDIA Audio2Face input requires MetaHumanFaceCurves output mode."));
        if (!FaceCurveDriver)
            Warnings.Add(TEXT("NVIDIA Audio2Face input requires FaceCurveDriverComponent."));
        else if (FaceCurveDriver->bApplyAsMorphTargets)
            Warnings.Add(TEXT("NVIDIA Audio2Face input requires FaceCurveDriverComponent.bApplyAsMorphTargets=false."));
        if (Audio2FaceToMetaHumanCurveNames.IsEmpty())
            Warnings.Add(TEXT("No explicit Audio2Face ARKit-to-MetaHuman curve mapping is configured."));
        for (const TPair<FName, FName>& Mapping : Audio2FaceToMetaHumanCurveNames)
        {
            if (Mapping.Key.IsNone() || Mapping.Value.IsNone())
                Warnings.Add(TEXT("Audio2Face mapping contains an empty source or target name."));
        }
        return Warnings;
    }

    if (OutputMode == EMhrExpressionOutput::AvatarMorphTargets)
    {
        if (!AvatarFaceComponent)
        {
            Warnings.Add(TEXT("AvatarMorphTargets mode requires AvatarFaceAnimationComponent."));
        }
        else if (!AvatarFaceComponent->FaceMesh)
        {
            Warnings.Add(TEXT("AvatarFaceAnimationComponent has no FaceMesh assigned."));
        }
        if (FaceCurveDriver)
        {
            Warnings.Add(TEXT("FaceCurveDriverComponent is also assigned; ensure it is not independently writing to the same face mesh."));
        }
        if (AvatarFaceComponent)
        {
            for (const FMhrMorphBinding& Binding : MhrBindings)
            {
                const FName MorphName(Binding.Name);
                const FName* TargetName = AvatarFaceComponent->MorphNames.Find(MorphName);
                if (!TargetName || TargetName->IsNone())
                {
                    Warnings.Add(FString::Printf(
                        TEXT("Avatar morph mapping for MHR channel '%s' is not configured."), Binding.Name));
                }
            }
            const FName* PuckerTarget = AvatarFaceComponent->MorphNames.Find(FName(TEXT("mouthPucker")));
            if (!PuckerTarget || PuckerTarget->IsNone())
            {
                Warnings.Add(TEXT("Avatar morph mapping for MHR channel 'mouthPucker' is not configured."));
            }
        }
        return Warnings;
    }

    if (!FaceCurveDriver)
    {
        Warnings.Add(TEXT("MetaHumanFaceCurves mode requires FaceCurveDriverComponent."));
    }
    else if (FaceCurveDriver->bApplyAsMorphTargets)
    {
        Warnings.Add(TEXT("MetaHumanFaceCurves mode expects FaceCurveDriverComponent.bApplyAsMorphTargets to be false."));
    }
    if (AvatarFaceComponent)
    {
        Warnings.Add(TEXT("AvatarFaceAnimationComponent is also assigned; ensure it is not independently writing to the same face mesh."));
    }

    for (const FMhrMorphBinding& Binding : MhrBindings)
    {
        const FName MorphName(Binding.Name);
        const FName* CurveName = MetaHumanCurveNames.Find(MorphName);
        if (!CurveName || CurveName->IsNone())
        {
            Warnings.Add(FString::Printf(
                TEXT("MetaHuman curve mapping for '%s' is not configured."), Binding.Name));
        }
    }
    const FName PuckerCurve = MetaHumanCurveNames.FindRef(FName(TEXT("mouthPucker")));
    if (PuckerCurve.IsNone())
    {
        Warnings.Add(TEXT("MetaHuman curve mapping for 'mouthPucker' is not configured."));
    }

    return Warnings;
}
