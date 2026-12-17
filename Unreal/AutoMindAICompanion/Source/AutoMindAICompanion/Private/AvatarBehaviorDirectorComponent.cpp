#include "AvatarBehaviorDirectorComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "CompanionClientSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

UAvatarBehaviorDirectorComponent::UAvatarBehaviorDirectorComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UAvatarBehaviorDirectorComponent::BeginPlay()
{
    Super::BeginPlay();
    ResolveAnimationInstance();
    NextNodTime = FMath::FRandRange(1.0f, 2.0f);
    NextGestureTime = FMath::FRandRange(GestureCooldownMinSeconds, GestureCooldownMaxSeconds);

    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnSpeechEvent.RemoveDynamic(this, &UAvatarBehaviorDirectorComponent::HandleSpeechEvent);
                Client->OnSpeechEvent.AddDynamic(this, &UAvatarBehaviorDirectorComponent::HandleSpeechEvent);
            }
        }
    }
}

void UAvatarBehaviorDirectorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnSpeechEvent.RemoveDynamic(this, &UAvatarBehaviorDirectorComponent::HandleSpeechEvent);
            }
        }
    }
    StopSpeakingGesture();
    AnimInstance = nullptr;
    BodyMesh = nullptr;
    Super::EndPlay(EndPlayReason);
}

void UAvatarBehaviorDirectorComponent::HandleSpeechEvent(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        return;
    }

    FString Type;
    if (!Root->TryGetStringField(TEXT("type"), Type))
    {
        return;
    }

    if (Type == TEXT("speech.started"))
    {
        bAssistantThinking = false;
        bAssistantSpeaking = true;
    }
    else if (Type == TEXT("speech.ended"))
    {
        bAssistantSpeaking = false;
    }
}

void UAvatarBehaviorDirectorComponent::SetConversationSignals(
    bool bInUserTalking,
    bool bInAssistantThinking,
    bool bInAssistantSpeaking,
    float UserEnergy01,
    float AssistantEnergy01)
{
    bUserTalking = bInUserTalking;
    bAssistantThinking = bInAssistantThinking;
    bAssistantSpeaking = bInAssistantSpeaking;
    UserEnergy = FMath::Clamp(UserEnergy01, 0.0f, 1.0f);
    AssistantEnergy = FMath::Clamp(AssistantEnergy01, 0.0f, 1.0f);
}

void UAvatarBehaviorDirectorComponent::TickComponent(
    float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!AnimInstance || !BodyMesh)
    {
        ResolveAnimationInstance();
    }

    UpdateState();

    switch (State)
    {
    case EAutoMindConversationBodyState::Listening:
        UpdateListening(DeltaTime);
        break;
    case EAutoMindConversationBodyState::Speaking:
        UpdateSpeaking(DeltaTime);
        break;
    case EAutoMindConversationBodyState::Thinking:
        BodyPose.Attention = Smooth(BodyPose.Attention, 0.42f, DeltaTime);
        BodyPose.HeadPitch = Smooth(BodyPose.HeadPitch, -0.10f, DeltaTime);
        BodyPose.HeadYaw = Smooth(BodyPose.HeadYaw, 0.08f, DeltaTime);
        BodyPose.TorsoLean = Smooth(BodyPose.TorsoLean, 0.025f, DeltaTime);
        BodyPose.GestureOpenness = Smooth(BodyPose.GestureOpenness, 0.0f, DeltaTime);
        BodyPose.GestureEmphasis = Smooth(BodyPose.GestureEmphasis, 0.0f, DeltaTime);
        break;
    case EAutoMindConversationBodyState::Recover:
        UpdateRecover(DeltaTime);
        break;
    case EAutoMindConversationBodyState::Idle:
    default:
        BodyPose.HeadPitch = Smooth(BodyPose.HeadPitch, 0.0f, DeltaTime);
        BodyPose.HeadYaw = Smooth(BodyPose.HeadYaw, 0.0f, DeltaTime);
        BodyPose.HeadRoll = Smooth(BodyPose.HeadRoll, 0.0f, DeltaTime);
        BodyPose.TorsoLean = Smooth(BodyPose.TorsoLean, 0.0f, DeltaTime);
        BodyPose.ShoulderLift = Smooth(BodyPose.ShoulderLift, 0.0f, DeltaTime);
        BodyPose.GestureOpenness = Smooth(BodyPose.GestureOpenness, 0.0f, DeltaTime);
        BodyPose.GestureEmphasis = Smooth(BodyPose.GestureEmphasis, 0.0f, DeltaTime);
        BodyPose.Attention = Smooth(BodyPose.Attention, 0.2f, DeltaTime);
        break;
    }
}

void UAvatarBehaviorDirectorComponent::UpdateState()
{
    const EAutoMindConversationBodyState Previous = State;
    const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f;

    // Listening has priority so the avatar does not gesture over the user.
    if (bUserTalking)
    {
        State = EAutoMindConversationBodyState::Listening;
    }
    else if (bAssistantSpeaking)
    {
        State = EAutoMindConversationBodyState::Speaking;
    }
    else if (bAssistantThinking)
    {
        State = EAutoMindConversationBodyState::Thinking;
    }
    else if (Previous == EAutoMindConversationBodyState::Speaking ||
             Previous == EAutoMindConversationBodyState::Listening ||
             Previous == EAutoMindConversationBodyState::Thinking)
    {
        State = EAutoMindConversationBodyState::Recover;
    }
    else if (Previous == EAutoMindConversationBodyState::Recover && StateTime < RecoverDuration)
    {
        State = EAutoMindConversationBodyState::Recover;
    }
    else
    {
        State = EAutoMindConversationBodyState::Idle;
    }

    if (State != Previous)
    {
        StateTime = 0.0f;
        NodTimer = 0.0f;
        if (State != EAutoMindConversationBodyState::Speaking)
        {
            StopSpeakingGesture();
        }
        if (State == EAutoMindConversationBodyState::Speaking)
        {
            SpeakingPhase = 0.0f;
            GestureTimer = 0.0f;
            NextGestureTime = FMath::FRandRange(GestureCooldownMinSeconds, GestureCooldownMaxSeconds);
        }
    }
    else
    {
        StateTime += DeltaTime;
    }
}

void UAvatarBehaviorDirectorComponent::UpdateListening(float DeltaTime)
{
    NodTimer += DeltaTime;
    const float NodInterval = FMath::Lerp(2.2f, 1.15f, UserEnergy);
    float Nod = 0.0f;

    if (NodTimer >= NextNodTime)
    {
        NodTimer = 0.0f;
        NextNodTime = FMath::FRandRange(NodInterval * 0.75f, NodInterval * 1.35f);
    }
    else if (NodTimer < 0.42f)
    {
        const float T = NodTimer / 0.42f;
        Nod = FMath::Sin(T * PI) * FMath::Lerp(0.035f, 0.085f, UserEnergy);
    }

    BodyPose.HeadPitch = Smooth(BodyPose.HeadPitch, Nod, DeltaTime);
    BodyPose.HeadYaw = Smooth(BodyPose.HeadYaw, 0.0f, DeltaTime);
    BodyPose.HeadRoll = Smooth(BodyPose.HeadRoll, 0.0f, DeltaTime);
    BodyPose.TorsoLean = Smooth(BodyPose.TorsoLean, 0.015f, DeltaTime);
    BodyPose.ShoulderLift = Smooth(BodyPose.ShoulderLift, 0.025f + UserEnergy * 0.025f, DeltaTime);
    BodyPose.GestureOpenness = Smooth(BodyPose.GestureOpenness, 0.0f, DeltaTime);
    BodyPose.GestureEmphasis = Smooth(BodyPose.GestureEmphasis, 0.0f, DeltaTime);
    BodyPose.Attention = Smooth(BodyPose.Attention, 0.92f, DeltaTime);
}

void UAvatarBehaviorDirectorComponent::UpdateSpeaking(float DeltaTime)
{
    SpeakingPhase += DeltaTime * SpeakingHeadCadenceHz * (0.8f + AssistantEnergy * 0.5f);
    const float Energy = AssistantEnergy;
    const float HeadWave = FMath::Sin(SpeakingPhase) * (0.018f + Energy * 0.045f);
    const float YawWave = FMath::Sin(SpeakingPhase * 0.77f + 1.1f) * (0.012f + Energy * 0.035f);

    BodyPose.HeadPitch = Smooth(BodyPose.HeadPitch, HeadWave, DeltaTime);
    BodyPose.HeadYaw = Smooth(BodyPose.HeadYaw, YawWave, DeltaTime);
    BodyPose.HeadRoll = Smooth(BodyPose.HeadRoll, 0.0f, DeltaTime);
    BodyPose.TorsoLean = Smooth(BodyPose.TorsoLean, 0.025f + Energy * 0.035f, DeltaTime);
    BodyPose.ShoulderLift = Smooth(BodyPose.ShoulderLift, 0.015f + Energy * 0.04f, DeltaTime);
    BodyPose.GestureOpenness = Smooth(BodyPose.GestureOpenness, 0.12f + Energy * 0.48f, DeltaTime);
    BodyPose.GestureEmphasis = Smooth(BodyPose.GestureEmphasis, Energy * 0.65f, DeltaTime);
    BodyPose.Attention = Smooth(BodyPose.Attention, 0.78f, DeltaTime);

    GestureTimer += DeltaTime;
    if (bEnableSpeakingGestures && GestureTimer >= NextGestureTime)
    {
        TryPlaySpeakingGesture();
        GestureTimer = 0.0f;
        NextGestureTime = FMath::FRandRange(GestureCooldownMinSeconds, GestureCooldownMaxSeconds);
    }
}

void UAvatarBehaviorDirectorComponent::UpdateRecover(float DeltaTime)
{
    const float Alpha = 1.0f - FMath::Clamp(StateTime / FMath::Max(0.01f, RecoverDuration), 0.0f, 1.0f);
    BodyPose.HeadPitch = Smooth(BodyPose.HeadPitch, 0.0f, DeltaTime);
    BodyPose.HeadYaw = Smooth(BodyPose.HeadYaw, 0.0f, DeltaTime);
    BodyPose.HeadRoll = Smooth(BodyPose.HeadRoll, 0.0f, DeltaTime);
    BodyPose.TorsoLean = Smooth(BodyPose.TorsoLean, 0.012f * Alpha, DeltaTime);
    BodyPose.ShoulderLift = Smooth(BodyPose.ShoulderLift, 0.01f * Alpha, DeltaTime);
    BodyPose.GestureOpenness = Smooth(BodyPose.GestureOpenness, 0.0f, DeltaTime);
    BodyPose.GestureEmphasis = Smooth(BodyPose.GestureEmphasis, 0.0f, DeltaTime);
    BodyPose.Attention = Smooth(BodyPose.Attention, 0.3f * Alpha, DeltaTime);
}

void UAvatarBehaviorDirectorComponent::ResolveAnimationInstance()
{
    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    TArray<USkeletalMeshComponent*> Meshes;
    Owner->GetComponents<USkeletalMeshComponent>(Meshes);

    if (!BodyMesh)
    {
        for (USkeletalMeshComponent* Candidate : Meshes)
        {
            if (Candidate && Candidate->GetFName() == BodyMeshComponentName)
            {
                BodyMesh = Candidate;
                break;
            }
        }
        if (!BodyMesh && Meshes.Num() > 0)
        {
            BodyMesh = Meshes[0];
        }
    }

    if (BodyMesh)
    {
        AnimInstance = BodyMesh->GetAnimInstance();
    }
}

void UAvatarBehaviorDirectorComponent::TryPlaySpeakingGesture()
{
    if (!AnimInstance)
    {
        return;
    }

    const TArray<TObjectPtr<UAnimMontage>>* Pool = &SpeakingGesturesLow;
    if (AssistantEnergy >= 0.70f)
    {
        Pool = &SpeakingGesturesHigh;
    }
    else if (AssistantEnergy >= 0.35f)
    {
        Pool = &SpeakingGesturesMid;
    }

    TArray<UAnimMontage*> Candidates;
    for (const TObjectPtr<UAnimMontage>& Montage : *Pool)
    {
        if (Montage && Montage != LastGesture)
        {
            Candidates.Add(Montage.Get());
        }
    }

    if (Candidates.IsEmpty() && Pool != &SpeakingGesturesLow)
    {
        for (const TObjectPtr<UAnimMontage>& Montage : SpeakingGesturesLow)
        {
            if (Montage && Montage != LastGesture)
            {
                Candidates.Add(Montage.Get());
            }
        }
    }

    if (Candidates.IsEmpty())
    {
        return;
    }

    const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);
    PlayGesture(Candidates[Index]);
}

void UAvatarBehaviorDirectorComponent::PlayGesture(UAnimMontage* Montage)
{
    if (!AnimInstance || !Montage)
    {
        return;
    }

    if (AnimInstance->Montage_Play(Montage, 1.0f) > 0.0f)
    {
        LastGesture = Montage;
    }
}

void UAvatarBehaviorDirectorComponent::StopSpeakingGesture()
{
    if (AnimInstance && LastGesture && AnimInstance->Montage_IsPlaying(LastGesture))
    {
        AnimInstance->Montage_Stop(0.15f, LastGesture);
    }
    LastGesture = nullptr;
}

float UAvatarBehaviorDirectorComponent::Smooth(float Current, float Target, float DeltaTime) const
{
    return FMath::FInterpTo(Current, Target, DeltaTime, OutputSmoothingSpeed);
}
