#include "EmotionAvatarComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

UEmotionAvatarComponent::UEmotionAvatarComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    // These are exact target names exported by the generated assistant GLB
    // face morph mesh (see the CI-produced avatar_morph_manifest.json).
    SemanticToMorphs.Add(TEXT("joy"), {TEXT("mouthSmileLeft"), TEXT("mouthSmileRight")});
    SemanticToMorphs.Add(TEXT("sadness"), {TEXT("mouthFrownLeft"), TEXT("mouthFrownRight")});
    SemanticToMorphs.Add(TEXT("surprise"), {TEXT("jawOpen")});
    SemanticToMorphs.Add(TEXT("empathy"), {TEXT("browInnerUpLeft"), TEXT("browInnerUpRight")});
    SemanticToMorphs.Add(TEXT("interest"), {TEXT("browInnerUpLeft"), TEXT("browInnerUpRight")});
    // Fatigue is a behavioral signal, not a persistent blink command.
    // Eye closure is owned by the dedicated eye-gaze/blink controller.
    SemanticToMorphs.Add(TEXT("motivation"), {TEXT("browDownLeft"), TEXT("browDownRight")});
    SemanticToMorphs.Add(TEXT("curiosity"), {TEXT("mouthPucker")});
}

void UEmotionAvatarComponent::ApplyEmotion(const FCompanionEmotionState& State)
{
    Emotion = State;
    ApplyMorphs();
}

void UEmotionAvatarComponent::ApplyEmotionJson(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;
    const TSharedPtr<FJsonObject>* Payload = nullptr;
    const TSharedPtr<FJsonObject>* Emotions = nullptr;
    // The host sends the versioned envelope: payload.emotion.
    if (Root->TryGetObjectField(TEXT("payload"), Payload) && Payload && Payload->IsValid())
        (*Payload)->TryGetObjectField(TEXT("emotion"), Emotions);
    // Retain support for direct test payloads.
    if ((!Emotions || !Emotions->IsValid()) &&
        !Root->TryGetObjectField(TEXT("emotions"), Emotions)) return;
    if (!Emotions || !Emotions->IsValid()) return;

    FCompanionEmotionState S;
    auto Read = [&Emotions](const TCHAR* Key, float& Out)
    {
        double V = 0.0;
        if (!(*Emotions)->TryGetNumberField(Key, V) || !FMath::IsFinite(V))
        {
            Out = 0.0f;
            return;
        }
        Out = FMath::Clamp(static_cast<float>(V), 0.f, 1.f);
    };
    Read(TEXT("joy"), S.Joy); Read(TEXT("sadness"), S.Sadness);
    Read(TEXT("surprise"), S.Surprise); Read(TEXT("empathy"), S.Empathy);
    Read(TEXT("interest"), S.Interest); Read(TEXT("fatigue"), S.Fatigue);
    Read(TEXT("motivation"), S.Motivation); Read(TEXT("curiosity"), S.Curiosity);
    ApplyEmotion(S);
}

void UEmotionAvatarComponent::ApplyMorphs()
{
    if (!FaceMesh) return;
    const TPair<FName, float> Values[] = {
        {TEXT("joy"), Emotion.Joy}, {TEXT("sadness"), Emotion.Sadness},
        {TEXT("surprise"), Emotion.Surprise}, {TEXT("empathy"), Emotion.Empathy},
        {TEXT("interest"), Emotion.Interest}, {TEXT("fatigue"), Emotion.Fatigue},
        {TEXT("motivation"), Emotion.Motivation}, {TEXT("curiosity"), Emotion.Curiosity}
    };
    // Several high-level emotions can intentionally share a physical rig
    // control. Combine them before writing so later channels cannot overwrite
    // an earlier contribution to the same morph target.
    TMap<FName, float> CombinedWeights;
    for (const auto& Pair : Values)
    {
        if (const TArray<FName>* Morphs = SemanticToMorphs.Find(Pair.Key))
        {
            const float Weight = FMath::Clamp(Pair.Value, 0.f, 1.f);
            for (const FName Morph : *Morphs)
                CombinedWeights.FindOrAdd(Morph) = FMath::Max(CombinedWeights.FindRef(Morph), Weight);
        }
    }
    for (const auto& Pair : CombinedWeights)
        FaceMesh->SetMorphTarget(Pair.Key, Pair.Value, false);
}
