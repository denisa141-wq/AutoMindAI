#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AvatarFaceAnimationComponent.generated.h"

/**
 * Rig-independent facial animation input.
 * Values are normalized to [0,1], except gaze which is normalized to [-1,1].
 */
USTRUCT(BlueprintType)
struct FCompanionFaceAnimationInput
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) float GazeHorizontal = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float GazeVertical = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float BlinkLeft = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float BlinkRight = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float JawOpen = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MouthPucker = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MouthFunnel = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MouthClose = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TongueOut = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TongueUp = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TongueDown = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TongueCurl = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Smile = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Joy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Sadness = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Surprise = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Empathy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Interest = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Fatigue = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Motivation = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Curiosity = 0.f;
};

/**
 * Smooths procedural gaze, blinking and speech articulation and applies them
 * to configurable facial morph targets on a SkeletalMeshComponent.
 *
 * The component is deliberately independent of MetaHuman/ARKit naming:
 * every output target can be remapped in the owning Blueprint or defaults.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UAvatarFaceAnimationComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAvatarFaceAnimationComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    TObjectPtr<class USkeletalMeshComponent> FaceMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Smoothing",
        meta=(ClampMin="0.1", ClampMax="30.0"))
    float MorphSmoothingSpeed = 14.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Blink")
    bool bEnableAutomaticBlink = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Blink",
        meta=(ClampMin="1.0", ClampMax="15.0"))
    float BlinkIntervalMinSeconds = 2.2f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Blink",
        meta=(ClampMin="1.0", ClampMax="20.0"))
    float BlinkIntervalMaxSeconds = 5.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Rig")
    TMap<FName, FName> MorphNames;

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void SetGaze(float Horizontal, float Vertical);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|Protocol")
    void ApplyAvatarStateJson(const FString& Json);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|Speech")
    void ApplySpeechEventJson(const FString& Json);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void SetBlink(float Left, float Right);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void SetSpeechPose(float JawOpen, float MouthPucker, float MouthFunnel,
                       float MouthClose, float Smile);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void SetAutomaticBlinkEnabled(bool bEnabled);

    /** Applies a normalized external expression layer (for example MHR) without replacing speech or emotion state. */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    void SetExternalMorphWeights(const TMap<FName, float>& Weights);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    void ClearExternalMorphWeights();

    /** Applies the native Meta MHR 72 expression coefficients to shape_45..shape_116.
     *  MHR coefficients are signed [-1,1] and are kept separate from semantic 0..1 morph layers.
     */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    bool SetExternalMhrExpressionCoefficients(const TArray<float>& Coefficients);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    void ClearExternalMhrExpressionCoefficients();

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void ResetFacePose();

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|Performance")
    void SetQualityUpdateRate(int32 UpdatesPerSecond);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|Performance")
    void RestoreQualityUpdateRate();

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
                               FActorComponentTickFunction* ThisTickFunction) override;

private:
    void ScheduleNextBlink();
    void UpdateAutomaticBlink(float DeltaTime);
    void ApplySmoothedMorphs(float DeltaTime);
    void EvaluateSpeechVisemes();

    struct FQueuedVisemeEvent
    {
        float StartSeconds = 0.f;
        float EndSeconds = 0.f;
        FString Viseme;
        float Weight = 0.f;
    };

    FString ActiveSpeechTurnId;
    bool bSpeechActive = false;
    float SpeechStartTime = 0.f;
    int32 ExpectedSpeechBatchCount = 0;
    int32 LastSpeechBatchIndex = -1;
    double LastSpeechVisemeEndMs = -1.0;
    TArray<FQueuedVisemeEvent> QueuedVisemes;

    FCompanionFaceAnimationInput TargetInput;
    FCompanionFaceAnimationInput CurrentInput;
    float ManualBlinkLeft = 0.f;
    float ManualBlinkRight = 0.f;
    float BlinkPhase = 0.f;
    float BlinkDirection = 0.f;
    float NextBlinkTime = 0.f;
    TMap<FName, float> CurrentMorphWeights;
    TMap<FName, float> ExternalMorphWeights;
    TArray<FName> MhrExpressionShapeKeyNames;
    TArray<float> ExternalMhrExpressionCoefficients;
    TArray<float> CurrentMhrExpressionCoefficients;
    bool bMhrExpressionLayerNeedsRelease = false;
    float PreviousQualityTickInterval = 0.f;
    bool bHasQualityTickInterval = false;
};
