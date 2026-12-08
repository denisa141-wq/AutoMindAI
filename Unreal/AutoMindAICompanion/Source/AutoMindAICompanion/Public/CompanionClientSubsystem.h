#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IWebSocket.h"
#include "CompanionClientSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAvatarStateReceived, const FString&, Json);

UCLASS()
class AUTOMINDAICOMPANION_API UCompanionClientSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Companion")
    bool StartCompanion(const FString& Token, const FString& Host = TEXT("127.0.0.1"), int32 Port = 8765);

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Companion")
    void StopCompanion();

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Companion")
    bool IsConnected() const;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FAvatarStateReceived OnAvatarState;

protected:
    virtual void Deinitialize() override;

private:
    void HandleConnected();
    void HandleConnectionError(const FString& Error);
    void HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean);
    void HandleMessage(const FString& Message);
    void SendJson(const TSharedRef<class FJsonObject>& Object);
    void SendReady();
    void SendHealth();
    bool bAuthenticated = false;
    FString SessionId;
    FString PendingToken;
    TSharedPtr<IWebSocket> Socket;
    FTimerHandle HealthTimer;
};
