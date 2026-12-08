#include "CompanionSampleGameMode.h"
#include "CompanionTestAvatar.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

void ACompanionSampleGameMode::BeginPlay()
{
    Super::BeginPlay();
    UWorld* World = GetWorld();
    if (!World) return;

    AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -20), FRotator::ZeroRotator);
    if (Floor)
    {
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (Cube.Succeeded())
        {
            Floor->GetStaticMeshComponent()->SetStaticMesh(Cube.Object);
            Floor->SetActorScale3D(FVector(8, 8, 0.2f));
        }
    }

    World->SpawnActor<ACompanionTestAvatar>(FVector::ZeroVector, FRotator::ZeroRotator);

    ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(420, 0, 150), FRotator(-12, 180, 0));
    if (Camera)
    {
        if (APlayerController* PC = World->GetFirstPlayerController())
            PC->SetViewTarget(Camera);
    }
}
