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

/** Selects the single facial-performance source. */
UENUM(BlueprintType)
enum class EMhrExpressionInput : uint8
{
    CompanionMhr72 UMETA(DisplayName="AutoMindAI MHR 72 coefficients"),
    NvidiaAudio2FaceArkit52 UMETA(DisplayName="NVIDIA Audio2Face ARKit blendshapes")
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

    /** Exactly one performance provider is active at a time; defaults to the existing host pipeline. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Input")
    EMhrExpressionInput InputProvider = EMhrExpressionInput::CompanionMhr72;

    /** Explicit ARKit source-name to verified MetaHuman curve-name mapping. Empty by default; no guessed aliases. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Audio2Face")
    TMap<FName, FName> Audio2FaceToMetaHumanCurveNames;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Audio2Face", meta=(ClampMin="0.1", ClampMax="3.0"))
    float Audio2FaceFrameTimeoutSeconds = 0.5f;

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

    /** Accepts a named ARKit frame from the NVIDIA ACE/Audio2Face Blueprint or SDK bridge.
     *  Frames must be timestamp-monotonic; values must be finite and within [0,1].
     *  This routes through the existing FaceCurveDriver (never a second face writer).
     */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR|Audio2Face")
    bool SubmitAudio2FaceBlendshapeFrame(const TMap<FName, float>& BlendshapeWeights, int64 TimestampMicroseconds);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR")
    void ClearExpression();

    /** Reports missing target components and unmapped MetaHuman output curves. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR")
    TArray<FString> GetValidationWarnings() const;

    /** Validates configured MetaHuman output names against the selected rig inventory. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|MHR|MetaHuman")
    TArray<FString> GetMetaHumanCurveInventoryWarnings(const TArray<FName>& AvailableCurveNames) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    UFUNCTION()
    void HandleMhrExpressionFrame(const FString& Json);
    void ResolveTargetComponents();
    static float SafeWeight(float Value);
    int64 LastAudio2FaceTimestampMicroseconds = -1;
    bool bAudio2FaceStreamActive = false;
    float LastAudio2FaceFrameSeconds = 0.0f;
};
