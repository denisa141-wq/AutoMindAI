#include "MhrExpressionRuntimeComponent.h"

#include "AvatarFaceAnimationComponent.h"
#include "FaceCurveDriverComponent.h"
#include "GameFramework/Actor.h"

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
    PrimaryComponentTick.bCanEverTick = false;
}

void UMhrExpressionRuntimeComponent::BeginPlay()
{
    Super::BeginPlay();
    ResolveTargetComponents();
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

void UMhrExpressionRuntimeComponent::ClearExpression()
{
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
