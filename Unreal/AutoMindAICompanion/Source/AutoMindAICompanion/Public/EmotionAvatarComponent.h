#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EmotionAvatarComponent.generated.h"

USTRUCT(BlueprintType)
struct FCompanionEmotionState
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Joy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Sadness = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Surprise = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Empathy = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Interest = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Fatigue = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Motivation = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Curiosity = 0.f;
};

UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UEmotionAvatarComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UEmotionAvatarComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avatar")
    TObjectPtr<class USkeletalMeshComponent> FaceMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avatar")
    FCompanionEmotionState Emotion;

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Avatar")
    void ApplyEmotion(const FCompanionEmotionState& State);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Avatar")
    void ApplyEmotionJson(const FString& Json);

private:
    void ApplyMorphs();
    UPROPERTY(EditAnywhere, Category="Avatar|Morph Mapping")
    TMap<FName, TArray<FName>> SemanticToMorphs;
};
