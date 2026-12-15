#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CompanionSampleGameMode.generated.h"

UCLASS()
class AUTOMINDAICOMPANIONSAMPLE_API ACompanionSampleGameMode : public AGameModeBase
{
    GENERATED_BODY()

protected:
    virtual void BeginPlay() override;
};
