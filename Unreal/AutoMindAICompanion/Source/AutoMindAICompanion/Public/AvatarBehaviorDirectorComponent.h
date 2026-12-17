#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FaceCurveDriverComponent.h"
#include "AvatarBehaviorDirectorComponent.generated.h"

class USkeletalMeshComponent;
class UAnimInstance;
class UAnimMontage;

UENUM(BlueprintType)
enum class EAutoMindConversationBodyState : uint8
{
    Idle,
    Listening,
    Thinking,
    Speaking,
    Recover
};

/**
 * Drives conversational body presence independently from facial expression.
 * Outputs are consumed by the existing MetaHuman Body Animation Blueprint.
 * This component does not modify the skeleton, skin weights, facial curves or MHR data.
 */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UAvatarBehaviorDirectorComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAvatarBehaviorDirectorComponent();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Body|Signals")
    void SetConversationSignals(bool bUserTalking, bool bAssistantThinking,
        bool bAssistantSpeaking, float UserEnergy01, float AssistantEnergy01);

    UFUNCTION(BlueprintPure, Category="AutoMindAI|Body")
    FCompanionBodyPoseParameters GetBodyPoseParameters() const { return BodyPose; }

    UFUNCTION(BlueprintPure, Category="AutoMindAI|Body")
    EAutoMindConversationBodyState GetBodyState() const { return State; }

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Body|Gestures")
    void StopSpeakingGesture();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Animation")
    FName BodyMeshComponentName = TEXT("Body");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Animation")
    FName GestureSlotName = TEXT("DefaultSlot");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures")
    TArray<TObjectPtr<UAnimMontage>> SpeakingGesturesLow;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures")
    TArray<TObjectPtr<UAnimMontage>> SpeakingGesturesMid;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures")
    TArray<TObjectPtr<UAnimMontage>> SpeakingGesturesHigh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures")
    bool bEnableSpeakingGestures = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures",
        meta=(ClampMin="0.5", ClampMax="15.0"))
    float GestureCooldownMinSeconds = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Gestures",
        meta=(ClampMin="0.5", ClampMax="20.0"))
    float GestureCooldownMaxSeconds = 4.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Motion",
        meta=(ClampMin="0.1", ClampMax="20.0"))
    float OutputSmoothingSpeed = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|Body|Motion",
        meta=(ClampMin="0.2", ClampMax="5.0"))
    float SpeakingHeadCadenceHz = 1.15f;

private:
    UFUNCTION()
    void HandleSpeechEvent(const FString& Json);

    void ResolveAnimationInstance();
    void UpdateState();
    void UpdateListening(float DeltaTime);
    void UpdateSpeaking(float DeltaTime);
    void UpdateRecover(float DeltaTime);
    void TryPlaySpeakingGesture();
    void PlayGesture(UAnimMontage* Montage);
    float Smooth(float Current, float Target, float DeltaTime) const;

    UPROPERTY(Transient)
    TObjectPtr<USkeletalMeshComponent> BodyMesh = nullptr;

    UPROPERTY(Transient)
    TObjectPtr<UAnimInstance> AnimInstance = nullptr;

    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> LastGesture = nullptr;

    FCompanionBodyPoseParameters BodyPose;
    EAutoMindConversationBodyState State = EAutoMindConversationBodyState::Idle;

    bool bUserTalking = false;
    bool bAssistantThinking = false;
    bool bAssistantSpeaking = false;
    float UserEnergy = 0.0f;
    float AssistantEnergy = 0.0f;
    float StateTime = 0.0f;
    float NodTimer = 0.0f;
    float NextNodTime = 1.4f;
    float GestureTimer = 0.0f;
    float NextGestureTime = 2.8f;
    float SpeakingPhase = 0.0f;
    float RecoverDuration = 0.65f;
};
