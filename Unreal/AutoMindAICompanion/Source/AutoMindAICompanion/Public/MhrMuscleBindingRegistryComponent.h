#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MhrMuscleBindingRegistryComponent.generated.h"

class USkeletalMeshComponent;

/** Approximate rig coverage only; these are not anatomical attachment points. */
USTRUCT(BlueprintType)
struct AUTOMINDAICOMPANION_API FMhrMuscleSegmentBinding
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy")
    FName Id;

    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy")
    FName Side;

    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy")
    TArray<FName> SegmentBones;

    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy")
    FName LandmarkStatus;
};

/**
 * Loads semantic muscle coverage metadata only. It never modifies bones,
 * hierarchy, reference pose, mesh geometry, Skin Weights or animation.
 * Deformation remains disabled until Blender surface-landmark calibration.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UMhrMuscleBindingRegistryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UMhrMuscleBindingRegistryComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Anatomy")
    TObjectPtr<USkeletalMeshComponent> TargetMesh = nullptr;

    /** Paths are relative to ProjectDir unless absolute. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Anatomy")
    FString BoneCatalogFilePath = TEXT("../../assets/mhr_126_bone_catalog_ru.json");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Anatomy")
    FString MuscleRegistryFilePath = TEXT("../../assets/mhr_126_muscle_bindings.json");

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR|Anatomy")
    bool LoadRegistry();

    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|Anatomy")
    bool IsRegistryValid() const { return bRegistryValid; }

    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|Anatomy")
    bool CanDriveDeformation() const { return false; }

    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|Anatomy")
    TArray<FMhrMuscleSegmentBinding> GetBindings() const { return Bindings; }

    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|Anatomy")
    TArray<FString> GetValidationErrors() const { return ValidationErrors; }

private:
    bool bRegistryValid = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy", meta=(AllowPrivateAccess="true"))
    TArray<FMhrMuscleSegmentBinding> Bindings;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AutoMindAI|MHR|Anatomy", meta=(AllowPrivateAccess="true"))
    TArray<FString> ValidationErrors;
};
