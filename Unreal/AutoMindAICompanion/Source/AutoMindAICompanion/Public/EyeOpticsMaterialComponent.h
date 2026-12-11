#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EyeOpticsMaterialComponent.generated.h"

class UMaterialInstanceDynamic;
class USkeletalMeshComponent;

/**
 * Drives authored eye-material parameters. The component does not create eye
 * geometry or a shader; material slots must expose the documented parameters.
 * Ambient luminance is supplied by the trusted host and is never camera-read.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UEyeOpticsMaterialComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UEyeOpticsMaterialComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes")
    TObjectPtr<USkeletalMeshComponent> EyeMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Materials")
    TArray<int32> EyeMaterialSlots;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Iris")
    FLinearColor IrisBaseColor = FLinearColor(0.28f, 0.62f, 0.88f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Sclera")
    FLinearColor ScleraTint = FLinearColor(0.88f, 0.86f, 0.82f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Pupil",
        meta=(ClampMin="0.28", ClampMax="0.82"))
    float MinPupilDiameter = 0.28f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Pupil",
        meta=(ClampMin="0.28", ClampMax="0.82"))
    float MaxPupilDiameter = 0.82f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Pupil",
        meta=(ClampMin="0.1", ClampMax="20.0"))
    float PupilResponseSpeed = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Detail",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float IrisFiberStrength = 0.72f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Detail",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float LimbalRingStrength = 0.48f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Detail",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float ScleraVesselStrength = 0.12f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Cornea",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float CorneaWetness = 0.82f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Eyes|Cornea",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float CorneaRoughness = 0.06f;

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Eyes")
    void SetAmbientLuminance(float NormalizedLuminance, bool bIsValid);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Eyes")
    void SetPupilDiameter(float NormalizedDiameter);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Eyes")
    void SetEyeMesh(USkeletalMeshComponent* InMesh);

    UFUNCTION(BlueprintPure, Category="AutoMindAI|Eyes")
    float GetSmoothedPupilDiameter() const { return SmoothedPupilDiameter; }

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    void CreateDynamicMaterials();
    void ApplyMaterialParameters();

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> DynamicMaterials;

    float TargetPupilDiameter = 0.55f;
    float SmoothedPupilDiameter = 0.55f;
    bool bHasExplicitPupilTarget = false;
};
