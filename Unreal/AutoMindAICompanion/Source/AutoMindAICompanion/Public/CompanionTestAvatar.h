#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CompanionTestAvatar.generated.h"

UCLASS()
class AUTOMINDAICOMPANION_API ACompanionTestAvatar : public AActor
{
    GENERATED_BODY()
public:
    ACompanionTestAvatar();
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Test Avatar")
    void ApplyEmotionJson(const FString& Json);

private:
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Head;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftEye;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightEye;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Mouth;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
};
