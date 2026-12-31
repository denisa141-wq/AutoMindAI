#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FaceCurveDriverComponent.generated.h"

class USkeletalMeshComponent;

/** Validated eye controls consumed by a MetaHuman Animation Blueprint. Angles are degrees; blink is normalized. */
USTRUCT(BlueprintType)
struct AUTOMINDAICOMPANION_API FCompanionGazeParameters
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float LeftYawDegrees = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float LeftPitchDegrees = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float RightYawDegrees = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float RightPitchDegrees = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float BlinkLeft = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float BlinkRight = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") float AmbientLuminance = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Gaze") bool bHasAmbientLuminance = false;
};

/** Normalized body-animation controls for the MetaHuman Animation Blueprint. */
USTRUCT(BlueprintType)
struct AUTOMINDAICOMPANION_API FCompanionBodyPoseParameters
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float HeadPitch = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float HeadYaw = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float HeadRoll = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float TorsoLean = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float ShoulderLift = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float GestureOpenness = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float GestureEmphasis = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category="AutoMindAI|Body") float Attention = 0.0f;
};

USTRUCT(BlueprintType)
struct AUTOMINDAICOMPANION_API FCompanionSpeechCurveNames
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName JawOpen = TEXT("CTRL_expressions_jawOpen");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName MouthPucker = TEXT("CTRL_expressions_mouthPucker");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName MouthFunnel = TEXT("CTRL_expressions_mouthFunnel");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName MouthClose = TEXT("CTRL_expressions_mouthClose");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName MouthSmileLeft = TEXT("CTRL_expressions_mouthCornerPullL");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName MouthSmileRight = TEXT("CTRL_expressions_mouthCornerPullR");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName TongueOut = TEXT("CTRL_expressions_tongueOut");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName TongueUp = TEXT("CTRL_expressions_tongueUp");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName TongueDown = TEXT("CTRL_expressions_tongueDown");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName TongueCurl = TEXT("CTRL_expressions_tongueCurl");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianDental = TEXT("CTRL_expressions_tongueTipUp");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianPalatal = TEXT("CTRL_expressions_tongueFrontUp");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianSibilant = TEXT("CTRL_expressions_tongueGroove");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianPostalveolar = TEXT("CTRL_expressions_tongueBladeUp");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianVelar = TEXT("CTRL_expressions_tongueBackUp");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianTrill = TEXT("CTRL_expressions_tongueTrill");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech") FName RussianLateral = TEXT("CTRL_expressions_tongueLateral");
};

/** Maps a host emotion channel to a MetaHuman face curve or skeletal-mesh morph target. */
USTRUCT(BlueprintType)
struct AUTOMINDAICOMPANION_API FCompanionFaceCurveMapping
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    FName EmotionChannel = TEXT("joy");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    FName CurveName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Weight = 1.0f;
};

/**
 * Converts the host's eight normalized emotion channels into smoothed face curves.
 * For MetaHuman, read GetFaceCurves() in the Face Animation Blueprint and connect
 * the values to a Modify Curve node. For morph-target rigs, enable bApplyAsMorphTargets.
 *
 * Curve names and weights are configurable: the defaults are starting suggestions,
 * not verified MetaHuman Control Rig names.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UFaceCurveDriverComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UFaceCurveDriverComponent();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    TArray<FCompanionFaceCurveMapping> Mappings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face", meta=(ClampMin="0.1", ClampMax="30.0"))
    float SmoothingSpeed = 6.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    bool bApplyAsMorphTargets = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face|Speech")
    FCompanionSpeechCurveNames SpeechCurves;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Face")
    FName FaceMeshComponentName = TEXT("Face");

    UFUNCTION(BlueprintPure, Category="AutoMindAI|Face")
    TMap<FName, float> GetFaceCurves() const { return FaceCurves; }

    /** Adds a separately supplied expression layer to the same curve composition as emotion and speech. */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    void SetExternalFaceCurves(const TMap<FName, float>& Curves);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face|External")
    void ClearExternalFaceCurves();

    /** Supplies a normalized MHR gaze layer; it is composed with host gaze and smoothed by this component. */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Gaze|External")
    void SetExternalMhrGaze(float Horizontal, float Vertical);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Gaze|External")
    void ClearExternalMhrGaze();

    /** Read smoothed, bounded eye controls from the AnimBP. Missing gaze returns to neutral. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|Gaze")
    FCompanionGazeParameters GetGazeParameters() const { return GazeParameters; }

    /** Read normalized values from the AnimBP and drive additive pose/gesture layers. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|Body")
    FCompanionBodyPoseParameters GetBodyPoseParameters() const { return BodyPoseParameters; }

    UFUNCTION(BlueprintPure, Category="AutoMindAI|Face")
    float GetSmoothedEmotion(FName Channel) const;

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Face")
    void ResetMappingsToSuggestedDefaults();

    /** Returns configuration warnings; does not claim that names exist in a specific MetaHuman asset. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|Face")
    TArray<FString> GetConfigurationWarnings() const;

    /** Compares configured output targets with the curve names supplied by the selected rig/Animation Blueprint. */
    UFUNCTION(BlueprintPure, Category="AutoMindAI|Face")
    TArray<FString> GetCurveInventoryWarnings(const TArray<FName>& AvailableCurveNames) const;

private:
    UFUNCTION()
    void HandleAvatarState(const FString& Json);

    UFUNCTION()
    void HandleSpeechEvent(const FString& Json);

    UFUNCTION()
    void HandleAvatarGaze(const FString& Json);

    void EvaluateSpeechCurves(TMap<FName, float>& InOutCurves, float DeltaTime);
    bool ParseEmotionPayload(const FString& Json, TMap<FName, float>& OutEmotion) const;
    bool ParseGazePayload(const FString& Json, FCompanionGazeParameters& OutGaze) const;
    void EvaluateGaze(float DeltaTime);
    void ApplyCurrentCurves(float DeltaTime);
    void EvaluateBodyPose(float DeltaTime);

    struct FQueuedSpeechViseme
    {
        float StartSeconds = 0.f;
        float EndSeconds = 0.f;
        FString Viseme;
        float Weight = 0.f;
    };

    FString ActiveSpeechTurnId;
    bool bSpeechActive = false;
    float SpeechStartSeconds = 0.f;
    int32 ExpectedSpeechBatchCount = 0;
    int32 LastSpeechBatchIndex = -1;
    double LastSpeechVisemeEndMs = -1.0;
    TArray<FQueuedSpeechViseme> SpeechQueue;
    TMap<FName, float> SmoothedSpeechCurves;

    TWeakObjectPtr<USkeletalMeshComponent> FaceMesh;
    TMap<FName, float> TargetEmotion;
    TMap<FName, float> SmoothedEmotion;
    TMap<FName, float> FaceCurves;
    TMap<FName, float> ExternalFaceCurves;
    TMap<FName, float> SmoothedExternalFaceCurves;
    FCompanionBodyPoseParameters BodyPoseParameters;
    FCompanionGazeParameters TargetGazeParameters;
    FCompanionGazeParameters GazeParameters;
    float ExternalMhrGazeHorizontal = 0.0f;
    float ExternalMhrGazeVertical = 0.0f;
    bool bExternalMhrGazeActive = false;
    float TargetGazeYaw = 0.0f;
    float TargetGazePitch = 0.0f;
    float TargetGazeConfidence = 0.0f;
    float GazeExpiresAtSeconds = 0.0f;
};
