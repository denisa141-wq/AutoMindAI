#include "EmotionAvatarComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

UEmotionAvatarComponent::UEmotionAvatarComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SemanticToMorph.Add(TEXT("joy"), TEXT("mouthSmile"));
    SemanticToMorph.Add(TEXT("sadness"), TEXT("mouthFrown"));
    SemanticToMorph.Add(TEXT("surprise"), TEXT("jawOpen"));
    SemanticToMorph.Add(TEXT("empathy"), TEXT("browInnerUp"));
    SemanticToMorph.Add(TEXT("interest"), TEXT("eyeWide"));
    SemanticToMorph.Add(TEXT("fatigue"), TEXT("eyeBlink"));
    SemanticToMorph.Add(TEXT("motivation"), TEXT("browDown"));
    SemanticToMorph.Add(TEXT("curiosity"), TEXT("browOuterUp"));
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
        if ((*Emotions)->TryGetNumberField(Key, V)) Out = FMath::Clamp(static_cast<float>(V), 0.f, 1.f);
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
    for (const auto& Pair : Values)
    {
        if (const FName* Morph = SemanticToMorph.Find(Pair.Key))
            FaceMesh->SetMorphTarget(*Morph, FMath::Clamp(Pair.Value, 0.f, 1.f), false);
    }
}
