#include "MhrArkitExpressionProviderComponent.h"
#include "MhrExpressionRuntimeComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

namespace
{
    struct FArkitToMhrBinding { const TCHAR* ArkitName; int32 MhrIndex; };
    // Only direct semantic matches in assets/mhr_expression_map_v1.json.
    constexpr FArkitToMhrBinding ReviewedBindings[] = {
        {TEXT("browDownLeft"), 0}, {TEXT("browDownRight"), 1},
        {TEXT("eyeBlinkLeft"), 12}, {TEXT("eyeBlinkRight"), 13},
        {TEXT("jawOpen"), 24},
        {TEXT("mouthFrownLeft"), 30}, {TEXT("mouthFrownRight"), 31},
        {TEXT("mouthSmileLeft"), 32}, {TEXT("mouthSmileRight"), 33}
    };
    constexpr int32 MhrCoefficientCount = 72;
    constexpr int32 MhrPuckerLeftIndex = 40;
    constexpr int32 MhrPuckerRightIndex = 41;
}

UMhrArkitExpressionProviderComponent::UMhrArkitExpressionProviderComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
}
void UMhrArkitExpressionProviderComponent::BeginPlay()
{
    Super::BeginPlay();
    ResolveExpressionRuntime();
}
void UMhrArkitExpressionProviderComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopProvider();
    Super::EndPlay(EndPlayReason);
}
void UMhrArkitExpressionProviderComponent::ResolveExpressionRuntime()
{
    if (!bAutoFindExpressionRuntime || ExpressionRuntime || !GetOwner()) return;
    ExpressionRuntime = GetOwner()->FindComponentByClass<UMhrExpressionRuntimeComponent>();
}
bool UMhrArkitExpressionProviderComponent::SubmitArkitBlendshapeFrame(
    const TMap<FName, float>& BlendshapeWeights, int64 FrameIndex)
{
    if (FrameIndex < 0 || FrameIndex <= LastFrameIndex)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI A2F: rejected stale/out-of-order frame %lld."), FrameIndex);
        return false;
    }
    TArray<float> Coefficients;
    Coefficients.SetNumZeroed(MhrCoefficientCount);
    for (const FArkitToMhrBinding& Binding : ReviewedBindings)
    {
        const float* Weight = BlendshapeWeights.Find(FName(Binding.ArkitName));
        if (!Weight || !FMath::IsFinite(*Weight) || *Weight < 0.0f || *Weight > 1.0f)
        {
            UE_LOG(LogTemp, Warning, TEXT("AutoMindAI A2F: missing/invalid ARKit channel '%s'."), Binding.ArkitName);
            return false;
        }
        Coefficients[Binding.MhrIndex] = *Weight;
    }
    // One symmetric ARKit pucker drives both MHR sides; the existing MHR
    // expression adapter averages these two coefficients.
    const float* Pucker = BlendshapeWeights.Find(FName(TEXT("mouthPucker")));
    if (!Pucker || !FMath::IsFinite(*Pucker) || *Pucker < 0.0f || *Pucker > 1.0f)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI A2F: missing/invalid ARKit channel 'mouthPucker'."));
        return false;
    }
    Coefficients[MhrPuckerLeftIndex] = *Pucker;
    Coefficients[MhrPuckerRightIndex] = *Pucker;

    ResolveExpressionRuntime();
    if (!ExpressionRuntime)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI A2F: MhrExpressionRuntimeComponent unavailable."));
        return false;
    }
    const bool bWasActive = bProviderActive;
    ExpressionRuntime->SetExternalProviderActive(true);
    if (!ExpressionRuntime->SubmitExpressionCoefficients(Coefficients))
    {
        if (!bWasActive) ExpressionRuntime->SetExternalProviderActive(false);
        return false;
    }
    bProviderActive = true;
    LastFrameIndex = FrameIndex;
    LastFrameReceivedSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
    return true;
}
void UMhrArkitExpressionProviderComponent::StopProvider()
{
    if (!bProviderActive) { LastFrameIndex = -1; return; }
    ResolveExpressionRuntime();
    if (ExpressionRuntime)
    {
        ExpressionRuntime->SetExternalProviderActive(false);
        ExpressionRuntime->ClearExpression();
    }
    bProviderActive = false;
    LastFrameIndex = -1;
    LastFrameReceivedSeconds = 0.0f;
}
void UMhrArkitExpressionProviderComponent::TickComponent(
    float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bProviderActive || !GetWorld()) return;
    const float Timeout = FMath::Clamp(FrameTimeoutSeconds, 0.1f, 3.0f);
    if (GetWorld()->GetTimeSeconds() - LastFrameReceivedSeconds > Timeout)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI A2F: stream timeout; returning face control to host."));
        StopProvider();
    }
}
