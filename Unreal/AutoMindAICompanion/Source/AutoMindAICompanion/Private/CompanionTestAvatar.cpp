#include "CompanionTestAvatar.h"
#include "CompanionClientSubsystem.h"
#include "MhrExpressionRuntimeComponent.h"
#include "Engine/GameInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

ACompanionTestAvatar::ACompanionTestAvatar()
{
    PrimaryActorTick.bCanEverTick = false;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(RootComponent);
    if (Cube.Succeeded()) Body->SetStaticMesh(Cube.Object);
    Body->SetRelativeLocation(FVector(0, 0, 45));
    Body->SetRelativeScale3D(FVector(0.55f, 0.35f, 0.8f));

    Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
    Head->SetupAttachment(RootComponent);
    if (Sphere.Succeeded()) Head->SetStaticMesh(Sphere.Object);
    Head->SetRelativeLocation(FVector(0, 0, 125));
    Head->SetRelativeScale3D(FVector(0.55f, 0.48f, 0.65f));

    LeftEye = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftEye"));
    LeftEye->SetupAttachment(Head);
    if (Sphere.Succeeded()) LeftEye->SetStaticMesh(Sphere.Object);
    LeftEye->SetRelativeLocation(FVector(0.75f, -0.48f, 0.12f));
    LeftEye->SetRelativeScale3D(FVector(0.13f));

    RightEye = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightEye"));
    RightEye->SetupAttachment(Head);
    if (Sphere.Succeeded()) RightEye->SetStaticMesh(Sphere.Object);
    RightEye->SetRelativeLocation(FVector(0.75f, 0.48f, 0.12f));
    RightEye->SetRelativeScale3D(FVector(0.13f));

    Mouth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mouth"));
    Mouth->SetupAttachment(Head);
    if (Cube.Succeeded()) Mouth->SetStaticMesh(Cube.Object);
    Mouth->SetRelativeLocation(FVector(0.98f, 0, -0.28f));
    Mouth->SetRelativeScale3D(FVector(0.035f, 0.22f, 0.035f));

    // Optional skeletal face rig: assign the project's approved avatar mesh in a Blueprint.
    FaceMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FaceMesh"));
    FaceMesh->SetupAttachment(RootComponent);
    FaceMesh->SetRelativeLocation(FVector::ZeroVector);

    FaceAnimation = CreateDefaultSubobject<UAvatarFaceAnimationComponent>(TEXT("FaceAnimation"));
    FaceAnimation->FaceMesh = FaceMesh;

    // Route the authenticated 72-channel MHR expression stream through the
    // existing morph writer. A Blueprint must still assign an imported MHR
    // skeletal face mesh to FaceMesh before visual output can be verified.
    MhrExpressionRuntime = CreateDefaultSubobject<UMhrExpressionRuntimeComponent>(
        TEXT("MhrExpressionRuntime"));
    MhrExpressionRuntime->InputProvider = EMhrExpressionInput::CompanionMhr72;
    MhrExpressionRuntime->OutputMode = EMhrExpressionOutput::MhrNativeShapeKeys;
    MhrExpressionRuntime->AvatarFaceComponent = FaceAnimation;
}

void ACompanionTestAvatar::BeginPlay()
{
    Super::BeginPlay();
    ConnectToCompanion();
}

void ACompanionTestAvatar::ConnectToCompanion()
{
    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnAvatarState.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarState);
                Client->OnAvatarState.AddDynamic(this, &ACompanionTestAvatar::HandleAvatarState);
                Client->OnSpeechEvent.RemoveDynamic(this, &ACompanionTestAvatar::HandleSpeechEvent);
                Client->OnSpeechEvent.AddDynamic(this, &ACompanionTestAvatar::HandleSpeechEvent);
                Client->OnAvatarQualityReceived.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQuality);
                Client->OnAvatarQualityReceived.AddDynamic(this, &ACompanionTestAvatar::HandleAvatarQuality);
                Client->OnAvatarQualityReset.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQualityReset);
                Client->OnAvatarQualityReset.AddDynamic(this, &ACompanionTestAvatar::HandleAvatarQualityReset);

                FString LatestQuality;
                if (Client->GetLatestAvatarQualityRecommendation(LatestQuality))
                    HandleAvatarQuality(LatestQuality);
            }
        }
    }
}

void ACompanionTestAvatar::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UGameInstance* GameInstance = World->GetGameInstance())
        {
            if (UCompanionClientSubsystem* Client = GameInstance->GetSubsystem<UCompanionClientSubsystem>())
            {
                Client->OnAvatarState.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarState);
                Client->OnSpeechEvent.RemoveDynamic(this, &ACompanionTestAvatar::HandleSpeechEvent);
                Client->OnAvatarQualityReceived.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQuality);
                Client->OnAvatarQualityReset.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQualityReset);
            }
        }
    }
    Super::EndPlay(EndPlayReason);
}

void ACompanionTestAvatar::HandleAvatarState(const FString& Json)
{
    ApplyEmotionJson(Json);
    if (FaceAnimation)
        FaceAnimation->ApplyAvatarStateJson(Json);
}

void ACompanionTestAvatar::HandleSpeechEvent(const FString& Json)
{
    if (FaceAnimation)
        FaceAnimation->ApplySpeechEventJson(Json);
}

void ACompanionTestAvatar::HandleAvatarQualityReset()
{
    if (FaceAnimation)
        FaceAnimation->RestoreQualityUpdateRate();
    RestoreProjectSpecificAvatarQuality();
}

void ACompanionTestAvatar::HandleAvatarQuality(const FString& Json)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;

    const TSharedPtr<FJsonObject>* Payload = nullptr;
    if (!Root->TryGetObjectField(TEXT("payload"), Payload) || !Payload || !Payload->IsValid())
        return;

    double AnimationRate = 30.0;
    FString HairQuality = TEXT("cards");
    bool bEnableThreeDimensionalAvatar = false;
    bool bApplyChanges = false;
    if (!(*Payload)->TryGetNumberField(TEXT("animation_update_hz"), AnimationRate) ||
        !(*Payload)->TryGetStringField(TEXT("hair_quality"), HairQuality) ||
        !(*Payload)->TryGetBoolField(TEXT("enable_three_dimensional_avatar"),
                                     bEnableThreeDimensionalAvatar) ||
        !(*Payload)->TryGetBoolField(TEXT("apply_changes"), bApplyChanges) ||
        !FMath::IsFinite(AnimationRate))
        return;

    // A diagnostic/thermal safety deferral must not change any avatar settings,
    // including component tick cadence or Blueprint-managed MetaHuman assets.
    if (!bApplyChanges) return;

    if (FaceAnimation)
        FaceAnimation->SetQualityUpdateRate(FMath::Clamp(
            static_cast<int32>(AnimationRate), 5, 120));

    // The owning project Blueprint maps these policy values to its actual
    // MetaHuman groom, mesh visibility and LOD assets.
    ApplyProjectSpecificAvatarQuality(HairQuality, bEnableThreeDimensionalAvatar);
}

void ACompanionTestAvatar::ApplyEmotionJson(const FString& Json)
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

    auto V = [&Emotions](const TCHAR* Key)
    {
        double N = 0.0;
        if (!(*Emotions)->TryGetNumberField(Key, N) || !FMath::IsFinite(N))
            return 0.0f;
        return FMath::Clamp(static_cast<float>(N), 0.f, 1.f);
    };

    const float Joy = V(TEXT("joy"));
    const float Sad = V(TEXT("sadness"));
    const float Surprise = V(TEXT("surprise"));
    const float Empathy = V(TEXT("empathy"));
    const float Interest = V(TEXT("interest"));
    const float Fatigue = V(TEXT("fatigue"));
    const float Motivation = V(TEXT("motivation"));
    const float Curiosity = V(TEXT("curiosity"));

    Head->SetRelativeRotation(FRotator(
        -8.f * Sad + 5.f * Motivation,
        0.f,
        10.f * Curiosity - 6.f * Empathy));
    Head->SetRelativeScale3D(FVector(0.55f, 0.48f, 0.65f + 0.08f * Surprise));
    const float EyeOpen = 1.f + 0.45f * (Surprise + Interest + Curiosity) - 0.55f * Fatigue;
    LeftEye->SetRelativeScale3D(FVector(0.13f, 0.13f, FMath::Max(0.035f, 0.13f * EyeOpen)));
    RightEye->SetRelativeScale3D(FVector(0.13f, 0.13f, FMath::Max(0.035f, 0.13f * EyeOpen)));
    Mouth->SetRelativeScale3D(FVector(0.035f, 0.22f + 0.12f * Joy, 0.035f + 0.09f * Surprise));
}
