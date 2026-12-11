#include "EyeOpticsMaterialComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    constexpr float DefaultPupil = 0.55f;
    constexpr float MinLuminance = 0.0f;
    constexpr float MaxLuminance = 1.0f;

    float SafeClamp(float Value, float Min, float Max, float Fallback)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Fallback;
    }
}

UEyeOpticsMaterialComponent::UEyeOpticsMaterialComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UEyeOpticsMaterialComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!EyeMesh)
    {
        if (AActor* Owner = GetOwner())
        {
            TArray<USkeletalMeshComponent*> Meshes;
            Owner->GetComponents(Meshes);
            for (USkeletalMeshComponent* Mesh : Meshes)
            {
                if (Mesh && Mesh->GetFName() == TEXT("Eyes"))
                {
                    EyeMesh = Mesh;
                    break;
                }
            }
        }
    }
    CreateDynamicMaterials();
    ApplyMaterialParameters();
}

void UEyeOpticsMaterialComponent::SetEyeMesh(USkeletalMeshComponent* InMesh)
{
    EyeMesh = InMesh;
    CreateDynamicMaterials();
    ApplyMaterialParameters();
}

void UEyeOpticsMaterialComponent::SetAmbientLuminance(float NormalizedLuminance, bool bIsValid)
{
    if (!bIsValid || !FMath::IsFinite(NormalizedLuminance))
    {
        bHasExplicitPupilTarget = false;
        TargetPupilDiameter = DefaultPupil;
        return;
    }

    const float Luminance = FMath::Clamp(NormalizedLuminance, MinLuminance, MaxLuminance);
    const float MinDiameter = SafeClamp(MinPupilDiameter, 0.28f, 0.82f, 0.28f);
    const float MaxDiameter = SafeClamp(MaxPupilDiameter, MinDiameter, 0.82f, 0.82f);
    // Bright scene -> smaller pupil; dim scene -> larger pupil.
    TargetPupilDiameter = FMath::Clamp(0.82f - 0.54f * Luminance, MinDiameter, MaxDiameter);
    bHasExplicitPupilTarget = true;
}

void UEyeOpticsMaterialComponent::SetPupilDiameter(float NormalizedDiameter)
{
    const float MinDiameter = SafeClamp(MinPupilDiameter, 0.28f, 0.82f, 0.28f);
    const float MaxDiameter = SafeClamp(MaxPupilDiameter, MinDiameter, 0.82f, 0.82f);
    TargetPupilDiameter = SafeClamp(NormalizedDiameter, MinDiameter, MaxDiameter, DefaultPupil);
    bHasExplicitPupilTarget = true;
}

void UEyeOpticsMaterialComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f) return;

    const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
    const float Speed = SafeClamp(PupilResponseSpeed, 0.1f, 20.0f, 5.0f);
    const float Alpha = 1.0f - FMath::Exp(-Speed * Dt);
    const float FallbackTarget = bHasExplicitPupilTarget ? TargetPupilDiameter : DefaultPupil;
    SmoothedPupilDiameter = FMath::Lerp(SmoothedPupilDiameter, FallbackTarget, Alpha);
    SmoothedPupilDiameter = SafeClamp(SmoothedPupilDiameter, 0.28f, 0.82f, DefaultPupil);
    ApplyMaterialParameters();
}

void UEyeOpticsMaterialComponent::CreateDynamicMaterials()
{
    DynamicMaterials.Reset();
    if (!EyeMesh) return;

    const int32 SlotCount = EyeMesh->GetNumMaterials();
    if (EyeMaterialSlots.IsEmpty())
    {
        for (int32 Slot = 0; Slot < SlotCount; ++Slot)
        {
            if (UMaterialInstanceDynamic* MID = EyeMesh->CreateAndSetMaterialInstanceDynamic(Slot))
                DynamicMaterials.Add(MID);
        }
        return;
    }

    for (const int32 Slot : EyeMaterialSlots)
    {
        if (Slot < 0 || Slot >= SlotCount) continue;
        if (UMaterialInstanceDynamic* MID = EyeMesh->CreateAndSetMaterialInstanceDynamic(Slot))
            DynamicMaterials.Add(MID);
    }
}

void UEyeOpticsMaterialComponent::ApplyMaterialParameters()
{
    const FLinearColor Iris = IrisBaseColor.GetClamped();
    const FLinearColor Sclera = ScleraTint.GetClamped();
    const float Fiber = SafeClamp(IrisFiberStrength, 0.0f, 1.0f, 0.72f);
    const float Limbal = SafeClamp(LimbalRingStrength, 0.0f, 1.0f, 0.48f);
    const float Vessels = SafeClamp(ScleraVesselStrength, 0.0f, 1.0f, 0.12f);
    const float Wetness = SafeClamp(CorneaWetness, 0.0f, 1.0f, 0.82f);
    const float Roughness = SafeClamp(CorneaRoughness, 0.0f, 1.0f, 0.06f);

    for (UMaterialInstanceDynamic* MID : DynamicMaterials)
    {
        if (!MID) continue;
        MID->SetVectorParameterValue(TEXT("IrisBaseColor"), Iris);
        MID->SetVectorParameterValue(TEXT("ScleraTint"), Sclera);
        MID->SetScalarParameterValue(TEXT("PupilDiameter"), SmoothedPupilDiameter);
        MID->SetScalarParameterValue(TEXT("IrisFiberStrength"), Fiber);
        MID->SetScalarParameterValue(TEXT("LimbalRingStrength"), Limbal);
        MID->SetScalarParameterValue(TEXT("ScleraVesselStrength"), Vessels);
        MID->SetScalarParameterValue(TEXT("CorneaWetness"), Wetness);
        MID->SetScalarParameterValue(TEXT("CorneaRoughness"), Roughness);
    }
}
