#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AvatarFaceAnimationComponent.h"
#include "CompanionTestAvatar.generated.h"

UCLASS()
class AUTOMINDAICOMPANION_API ACompanionTestAvatar : public AActor
{
    GENERATED_BODY()
public:
    ACompanionTestAvatar();
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Test Avatar")
    void ConnectToCompanion();

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Test Avatar")
    void ApplyEmotionJson(const FString& Json);

    UFUNCTION(BlueprintImplementableEvent, Category="AutoMindAI|Avatar|Performance")
    void ApplyProjectSpecificAvatarQuality(const FString& HairQuality, bool bEnableThreeDimensionalAvatar);

    UFUNCTION(BlueprintImplementableEvent, Category="AutoMindAI|Avatar|Performance")
    void RestoreProjectSpecificAvatarQuality();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UFUNCTION()
    void HandleAvatarState(const FString& Json);

    UFUNCTION()
    void HandleSpeechEvent(const FString& Json);

    UFUNCTION()
    void HandleAvatarQuality(const FString& Json);

    UFUNCTION()
    void HandleAvatarQualityReset();

private:
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Head;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftEye;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightEye;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mouth;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AutoMindAI|Avatar", meta=(AllowPrivateAccess="true"))
    TObjectPtr<class USkeletalMeshComponent> FaceMesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AutoMindAI|Avatar", meta=(AllowPrivateAccess="true"))
    TObjectPtr<UAvatarFaceAnimationComponent> FaceAnimation;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AutoMindAI|Avatar", meta=(AllowPrivateAccess="true"))
    TObjectPtr<class UMhrExpressionRuntimeComponent> MhrExpressionRuntime;
};
