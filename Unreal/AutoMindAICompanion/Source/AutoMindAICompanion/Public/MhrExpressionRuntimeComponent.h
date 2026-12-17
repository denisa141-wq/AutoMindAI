#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MhrExpressionRuntimeComponent.generated.h"

class UAvatarFaceAnimationComponent;
class UFaceCurveDriverComponent;

UENUM(BlueprintType)
enum class EMhrExpressionOutput : uint8
{
    AvatarMorphTargets UMETA(DisplayName="Avatar morph targets"),
    MetaHumanFaceCurves UMETA(DisplayName="MetaHuman face curves")
};

/**
 * Routes the reviewed 72-channel Meta MHR expression vector into exactly one
 * existing AutoMindAI facial output component. This component does not write
 * mesh morphs or animation curves itself.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UMhrExpressionRuntimeComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UMhrExpressionRuntimeComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR")
    EMhrExpressionOutput OutputMode = EMhrExpressionOutput::AvatarMorphTargets;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR")
    TObjectPtr<UAvatarFaceAnimationComponent> AvatarFaceComponent = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR")
    TObjectPtr<UFaceCurveDriverComponent> FaceCurveDriver = nullptr;

    /** Maps canonical AutoMindAI morph names to the selected MetaHuman curve names.
     *  Configure these against the actual Face Animation Blueprint curve inventory.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|MetaHuman")
    TMap<FName, FName> MetaHumanCurveNames;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR")
    bool bAutoFindTargetComponent = true;

    /** Accepts exactly 72 coefficients; invalid vector sizes leave the previous pose unchanged. */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR")
    bool SubmitExpressionCoefficients(const TArray<float>& Coefficients);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR")
    void ClearExpression();

    /** Suppresses host frames while an experimental provider owns facial input. */
    void SetExternalProviderActive(bool bActive) { bExternalProviderActive = bActive; }

    /** Reports missing target components and unmapped MetaHuman output curves. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR")
    TArray<FString> GetValidationWarnings() const;

    /** Validates configured MetaHuman output names against the selected rig inventory. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|MetaHuman")
    TArray<FString> GetMetaHumanCurveInventoryWarnings(const TArray<FName>& AvailableCurveNames) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UFUNCTION()
    void HandleMhrExpressionFrame(const FString& Json);
    void ResolveTargetComponents();
    static float SafeWeight(float Value);
    bool bExternalProviderActive = false;
};
