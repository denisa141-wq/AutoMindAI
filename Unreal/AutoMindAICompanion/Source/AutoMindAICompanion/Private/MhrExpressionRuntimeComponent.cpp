#include "MhrExpressionRuntimeComponent.h"

#include "AvatarFaceAnimationComponent.h"
#include "Components/SkeletalMeshComponent.h"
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

    struct FA2FToMhrBinding
    {
        const TCHAR* ArkitName;
        int32 TargetCount;
        int32 TargetIndices[4];
    };

    // Keep these reviewed indices synchronized with assets/mhr_expression_map_v1.json
    // and src/avatar/mhr_expression_adapter.cpp.
    constexpr FMhrMorphBinding MhrBindings[] = {
        {TEXT("browDownLeft"), 0}, {TEXT("browDownRight"), 1},
        {TEXT("cheekPuffLeft"), 2}, {TEXT("cheekPuffRight"), 3},
        {TEXT("eyeBlinkLeft"), 12}, {TEXT("eyeBlinkRight"), 13},
        {TEXT("browInnerUpLeft"), 22}, {TEXT("browInnerUpRight"), 23},
        {TEXT("jawOpen"), 24},
        {TEXT("mouthFrownLeft"), 30}, {TEXT("mouthFrownRight"), 31},
        {TEXT("mouthSmileLeft"), 32}, {TEXT("mouthSmileRight"), 33}
    };

    // Reviewed direct/symmetric ARKit -> MHR v1.x face_expr_coeffs mappings.
    // Approximate cheekSquint, tongue, roll/shrug and other unverified channels
    // are intentionally excluded; see assets/a2f_arkit_to_mhr_v1.json.
    constexpr FA2FToMhrBinding A2FToMhrBindings[] = {
        {TEXT("browDownLeft"), 1, {0, -1, -1, -1}},
        {TEXT("browDownRight"), 1, {1, -1, -1, -1}},
        {TEXT("cheekPuff"), 2, {2, 3, -1, -1}},
        {TEXT("eyeBlinkLeft"), 1, {12, -1, -1, -1}},
        {TEXT("eyeBlinkRight"), 1, {13, -1, -1, -1}},
        {TEXT("eyeLookDownLeft"), 1, {14, -1, -1, -1}},
        {TEXT("eyeLookDownRight"), 1, {15, -1, -1, -1}},
        {TEXT("eyeLookOutLeft"), 1, {16, -1, -1, -1}},
        {TEXT("eyeLookInRight"), 1, {17, -1, -1, -1}},
        {TEXT("eyeLookInLeft"), 1, {18, -1, -1, -1}},
        {TEXT("eyeLookOutRight"), 1, {19, -1, -1, -1}},
        {TEXT("eyeLookUpLeft"), 1, {20, -1, -1, -1}},
        {TEXT("eyeLookUpRight"), 1, {21, -1, -1, -1}},
        {TEXT("browInnerUp"), 2, {22, 23, -1, -1}},
        {TEXT("jawOpen"), 1, {24, -1, -1, -1}},
        {TEXT("jawLeft"), 1, {25, -1, -1, -1}},
        {TEXT("jawRight"), 1, {26, -1, -1, -1}},
        {TEXT("jawForward"), 1, {27, -1, -1, -1}},
        {TEXT("eyeSquintLeft"), 1, {28, -1, -1, -1}},
        {TEXT("eyeSquintRight"), 1, {29, -1, -1, -1}},
        {TEXT("mouthFrownLeft"), 1, {30, -1, -1, -1}},
        {TEXT("mouthFrownRight"), 1, {31, -1, -1, -1}},
        {TEXT("mouthSmileLeft"), 1, {32, -1, -1, -1}},
        {TEXT("mouthSmileRight"), 1, {33, -1, -1, -1}},
        {TEXT("mouthFunnel"), 4, {34, 35, 36, 37}},
        {TEXT("mouthPressLeft"), 1, {38, -1, -1, -1}},
        {TEXT("mouthPressRight"), 1, {39, -1, -1, -1}},
        {TEXT("mouthPucker"), 2, {40, 41, -1, -1}},
        {TEXT("mouthStretchLeft"), 1, {42, -1, -1, -1}},
        {TEXT("mouthStretchRight"), 1, {43, -1, -1, -1}},
        {TEXT("mouthDimpleLeft"), 1, {10, -1, -1, -1}},
        {TEXT("mouthDimpleRight"), 1, {11, -1, -1, -1}},
        {TEXT("mouthLowerDownLeft"), 1, {54, -1, -1, -1}},
        {TEXT("mouthLowerDownRight"), 1, {55, -1, -1, -1}},
        {TEXT("mouthLeft"), 1, {56, -1, -1, -1}},
        {TEXT("mouthRight"), 1, {57, -1, -1, -1}},
        {TEXT("noseSneerLeft"), 1, {60, -1, -1, -1}},
        {TEXT("noseSneerRight"), 1, {61, -1, -1, -1}},
        {TEXT("browOuterUpLeft"), 1, {66, -1, -1, -1}},
        {TEXT("browOuterUpRight"), 1, {67, -1, -1, -1}},
        {TEXT("eyeWideLeft"), 1, {68, -1, -1, -1}},
        {TEXT("eyeWideRight"), 1, {69, -1, -1, -1}},
        {TEXT("mouthUpperUpLeft"), 1, {70, -1, -1, -1}},
        {TEXT("mouthUpperUpRight"), 1, {71, -1, -1, -1}}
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
            TEXT("AutoMindAI Audio2Face: frame stream timed out; releasing curves to neutral and falling back to the host provider."));
        ClearExpression();
        InputProvider = EMhrExpressionInput::CompanionMhr72;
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
    if (InputProvider != EMhrExpressionInput::CompanionMhr72)
    {
        return;
    }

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
        if (OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
        {
            if (Number < -1.0 || Number > 1.0)
            {
                UE_LOG(LogTemp, Warning, TEXT("AutoMindAI MHR: native face coefficient is outside [-1,1]."));
                return;
            }
            Coefficients.Add(static_cast<float>(Number));
        }
        else
        {
            Coefficients.Add(static_cast<float>(FMath::Clamp(Number, 0.0, 1.0)));
        }
    }

    SubmitExpressionCoefficients(Coefficients);
}

float UMhrExpressionRuntimeComponent::SafeWeight(float Value)
{
    return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : 0.0f;
}

float UMhrExpressionRuntimeComponent::SafeSignedWeight(float Value)
{
    return FMath::IsFinite(Value) ? FMath::Clamp(Value, -1.0f, 1.0f) : 0.0f;
}

void UMhrExpressionRuntimeComponent::ResolveTargetComponents()
{
    if (!bAutoFindTargetComponent || !GetOwner())
    {
        return;
    }

    if ((OutputMode == EMhrExpressionOutput::AvatarMorphTargets ||
         OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys) && !AvatarFaceComponent)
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
    if (InputProvider != EMhrExpressionInput::CompanionMhr72 || bAudio2FaceStreamActive)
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

    if (OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
    {
        if (!AvatarFaceComponent || !AvatarFaceComponent->FaceMesh ||
            !AvatarFaceComponent->FaceMesh->GetSkeletalMeshAsset())
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI MHR: native shape-key mode requires an imported MHR SkeletalMesh asset assigned to AvatarFaceAnimationComponent.FaceMesh."));
            return false;
        }
        TArray<float> SignedCoefficients;
        SignedCoefficients.Reserve(72);
        for (const float Value : Coefficients)
        {
            if (!FMath::IsFinite(Value) || Value < -1.0f || Value > 1.0f)
            {
                UE_LOG(LogTemp, Warning,
                    TEXT("AutoMindAI MHR: native face coefficients must be finite and within [-1,1]."));
                return false;
            }
            SignedCoefficients.Add(SafeSignedWeight(Value));
        }
        return AvatarFaceComponent->SetExternalMhrExpressionCoefficients(SignedCoefficients);
    }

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
        if (!AvatarFaceComponent->FaceMesh ||
            !AvatarFaceComponent->FaceMesh->GetSkeletalMeshAsset())
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI MHR: AvatarFaceAnimationComponent.FaceMesh has no SkeletalMesh asset assigned."));
            return false;
        }
        // Route MHR gaze through the existing AvatarFaceAnimationComponent
        // writer. Positive horizontal is screen-right, matching SetGaze().
        // MHR order: 14/15 down L/R, 16/17 left L/R, 18/19 right L/R,
        // 20/21 up L/R. Average both eyes to avoid asymmetric drift.
        const float Horizontal = FMath::Clamp(
            ((SafeSignedWeight(Coefficients[16]) + SafeSignedWeight(Coefficients[17])) -
             (SafeSignedWeight(Coefficients[18]) + SafeSignedWeight(Coefficients[19]))) * 0.5f,
            -1.0f, 1.0f);
        const float Vertical = FMath::Clamp(
            ((SafeSignedWeight(Coefficients[20]) + SafeSignedWeight(Coefficients[21])) -
             (SafeSignedWeight(Coefficients[14]) + SafeSignedWeight(Coefficients[15]))) * 0.5f,
            -1.0f, 1.0f);
        AvatarFaceComponent->SetGaze(Horizontal, Vertical);
        AvatarFaceComponent->SetExternalMorphWeights(MorphWeights);
        return true;
    }

    if (!FaceCurveDriver)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR: FaceCurveDriverComponent is not available."));
        return false;
    }

    // MetaHuman gaze is exposed through FaceCurveDriver's existing AnimBP-facing
    // gaze parameters; no guessed Control Rig curve names or second writer.
    const float Horizontal = FMath::Clamp(
        ((SafeSignedWeight(Coefficients[16]) + SafeSignedWeight(Coefficients[17])) -
         (SafeSignedWeight(Coefficients[18]) + SafeSignedWeight(Coefficients[19]))) * 0.5f,
        -1.0f, 1.0f);
    const float Vertical = FMath::Clamp(
        ((SafeSignedWeight(Coefficients[20]) + SafeSignedWeight(Coefficients[21])) -
         (SafeSignedWeight(Coefficients[14]) + SafeSignedWeight(Coefficients[15]))) * 0.5f,
        -1.0f, 1.0f);
    FaceCurveDriver->SetExternalMhrGaze(Horizontal, Vertical);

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

    if (!FaceCurves.IsEmpty())
    {
        FaceCurveDriver->SetExternalFaceCurves(FaceCurves);
    }
    else
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AutoMindAI MHR: no MetaHuman facial curve names are configured; gaze remains active through the AnimBP gaze interface."));
    }
    return true;
}

bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame(
    const TMap<FName, float>& BlendshapeWeights, int64 TimestampMicroseconds)
{
    if (InputProvider != EMhrExpressionInput::NvidiaAudio2FaceArkit52 ||
        TimestampMicroseconds < 0 ||
        TimestampMicroseconds <= LastAudio2FaceTimestampMicroseconds)
    {
        return false;
    }

    ResolveTargetComponents();

    if (OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
    {
        if (!AvatarFaceComponent || !AvatarFaceComponent->FaceMesh ||
            !AvatarFaceComponent->FaceMesh->GetSkeletalMeshAsset())
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AutoMindAI Audio2Face: native MHR output requires an imported SkeletalMesh asset on AvatarFaceComponent.FaceMesh."));
            return false;
        }
        TArray<float> Coefficients;
        Coefficients.SetNumZeroed(72);
        for (const FA2FToMhrBinding& Binding : A2FToMhrBindings)
        {
            const float* Weight = BlendshapeWeights.Find(FName(Binding.ArkitName));
            if (!Weight || !FMath::IsFinite(*Weight) || *Weight < 0.0f || *Weight > 1.0f)
            {
                return false; // Require a complete validated frame; do not partially overwrite the native face.
            }
            for (int32 Target = 0; Target < Binding.TargetCount; ++Target)
            {
                const int32 Index = Binding.TargetIndices[Target];
                if (Index < 0 || Index >= 72) return false;
                Coefficients[Index] = *Weight;
            }
        }
        if (!AvatarFaceComponent->SetExternalMhrExpressionCoefficients(Coefficients))
        {
            return false;
        }
        LastAudio2FaceTimestampMicroseconds = TimestampMicroseconds;
        LastAudio2FaceFrameSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
        bAudio2FaceStreamActive = true;
        return true;
    }

    if (OutputMode != EMhrExpressionOutput::MetaHumanFaceCurves ||
        !FaceCurveDriver || FaceCurveDriver->bApplyAsMorphTargets ||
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
            AvatarFaceComponent->SetGaze(0.0f, 0.0f);
        }
        return;
    }
    if (OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
    {
        if (AvatarFaceComponent) AvatarFaceComponent->ClearExternalMhrExpressionCoefficients();
        return;
    }

    if (FaceCurveDriver)
    {
        FaceCurveDriver->ClearExternalFaceCurves();
        FaceCurveDriver->ClearExternalMhrGaze();
    }
}

TArray<FString> UMhrExpressionRuntimeComponent::GetMetaHumanCurveInventoryWarnings(
    const TArray<FName>& AvailableCurveNames) const
{
    TArray<FString> Warnings;
    if (InputProvider == EMhrExpressionInput::NvidiaAudio2FaceArkit52 &&
        OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
    {
        return Warnings;
    }
    if (InputProvider == EMhrExpressionInput::NvidiaAudio2FaceArkit52 &&
        OutputMode == EMhrExpressionOutput::MetaHumanFaceCurves)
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

    if (OutputMode == EMhrExpressionOutput::MhrNativeShapeKeys)
    {
        if (!AvatarFaceComponent)
        {
            Warnings.Add(TEXT("Native MHR output requires AvatarFaceAnimationComponent."));
        }
        else if (!AvatarFaceComponent->FaceMesh ||
                 !AvatarFaceComponent->FaceMesh->GetSkeletalMeshAsset())
        {
            Warnings.Add(TEXT("Native MHR output requires an imported SkeletalMesh asset assigned to FaceMesh; an empty component is not a valid face target."));
        }
        if (InputProvider != EMhrExpressionInput::CompanionMhr72 &&
            InputProvider != EMhrExpressionInput::NvidiaAudio2FaceArkit52)
        {
            Warnings.Add(TEXT("Native MHR shape-key output requires a supported MHR 72 or Audio2Face input provider."));
        }
        return Warnings;
    }

    if (InputProvider == EMhrExpressionInput::NvidiaAudio2FaceArkit52)
    {
        if (OutputMode != EMhrExpressionOutput::MetaHumanFaceCurves)
            Warnings.Add(TEXT("NVIDIA Audio2Face input requires MhrNativeShapeKeys or MetaHumanFaceCurves output mode."));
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
        else if (!AvatarFaceComponent->FaceMesh ||
                 !AvatarFaceComponent->FaceMesh->GetSkeletalMeshAsset())
        {
            Warnings.Add(TEXT("AvatarFaceAnimationComponent.FaceMesh exists but has no SkeletalMesh asset assigned."));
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
