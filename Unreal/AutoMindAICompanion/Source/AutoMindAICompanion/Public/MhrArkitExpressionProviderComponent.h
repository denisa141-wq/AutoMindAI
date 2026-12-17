#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MhrArkitExpressionProviderComponent.generated.h"
class UMhrExpressionRuntimeComponent;

/** Experimental bridge from named ARKit blendshape weights into AutoMindAI's reviewed 72-value MHR expression contract. */
UCLASS(ClassGroup=(AutoMindAI), meta=(BlueprintSpawnableComponent))
class AUTOMINDAICOMPANION_API UMhrArkitExpressionProviderComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UMhrArkitExpressionProviderComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Audio2Face")
    TObjectPtr<UMhrExpressionRuntimeComponent> ExpressionRuntime = nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Audio2Face")
    bool bAutoFindExpressionRuntime = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AutoMindAI|MHR|Audio2Face", meta=(ClampMin="0.1", ClampMax="3.0"))
    float FrameTimeoutSeconds = 0.5f;
    /** Call on the Unreal game thread; marshal SDK callbacks before invoking. */
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR|Audio2Face")
    bool SubmitArkitBlendshapeFrame(const TMap<FName, float>& BlendshapeWeights, int64 FrameIndex);
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|MHR|Audio2Face")
    void StopProvider();
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
    void ResolveExpressionRuntime();
    bool bProviderActive = false;
    int64 LastFrameIndex = -1;
    float LastFrameReceivedSeconds = 0.0f;
};
