#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IWebSocket.h"
#include "CompanionClientSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAvatarStateReceived, const FString&, Json);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSpeechEventReceived, const FString&, Json);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAvatarQualityReceived, const FString&, Json);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAvatarQualityReset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAvatarGazeReceived, const FString&, Json);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMhrExpressionFrameReceived, const FString&, Json);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FSpeechAudioReadyReceived, const FString&, TurnId, const TArray<uint8>&, PcmS16Le);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FSpeechAudioChunkReceived,
    const FString&, TurnId, const TArray<uint8>&, PcmS16Le, int32, SampleRate,
    int32, ChunkIndex, int32, ChunkCount);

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

    UFUNCTION(BlueprintCallable, Category="AutoMindAI|Companion")
    bool GetLatestAvatarQualityRecommendation(FString& Json) const;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FAvatarStateReceived OnAvatarState;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FSpeechEventReceived OnSpeechEvent;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FSpeechAudioChunkReceived OnSpeechAudioChunk;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FSpeechAudioReadyReceived OnSpeechAudioReady;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FAvatarQualityReceived OnAvatarQualityReceived;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FAvatarQualityReset OnAvatarQualityReset;

    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion")
    FAvatarGazeReceived OnAvatarGaze;

    /** Authenticated 72-coefficient MHR frames and expression-clear events. */
    UPROPERTY(BlueprintAssignable, Category="AutoMindAI|Companion|MHR")
    FMhrExpressionFrameReceived OnMhrExpressionFrame;

protected:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

private:
    void HandleConnected();
    void HandleConnectionError(const FString& Error);
    void HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean);
    void HandleMessage(const FString& Message);
    void ConnectSocket();
    void ScheduleReconnect();
    bool HandleReconnectTick(float DeltaTime);
    bool HandleHandshakeTimeout(float DeltaTime);
    bool HandleSpeechAudioAssemblyTimeout(float DeltaTime);
    void ClearReconnectTicker();
    void ClearHandshakeTicker();
    void SendJson(const TSharedRef<class FJsonObject>& Object);
    void SendReady();
    void SendHealth();
    void SendEnvelope(const FString& Type, const TSharedRef<class FJsonObject>& Payload);
    bool ApplyAvatarQualityRecommendation(const TSharedPtr<class FJsonObject>& Payload);
    void ApplyQualityConsoleVariable(const TCHAR* Name, const FString& Value);
    void RestoreAvatarQualitySettings();
    bool bAuthenticated = false;
    FString SessionId;
    FString AuthToken;
    FString CompanionHost = TEXT("127.0.0.1");
    int32 CompanionPort = 8765;
    int32 ReconnectAttempt = 0;
    bool bReconnectScheduled = false;
    bool bStopping = false;
    uint64 OutboundSequence = 0;
    uint64 LastInboundSequence = 0;
    TSharedPtr<IWebSocket> Socket;
    FTimerHandle HealthTimer;
    FDelegateHandle ReconnectTickerHandle;
    FDelegateHandle HandshakeTickerHandle;
    FDelegateHandle SpeechAudioAssemblyTickerHandle;
    TMap<FString, FString> PreviousQualityConsoleValues;
    FString LatestAvatarQualityJson;
    bool bAvatarQualityApplied = false;
    FString ActiveSpeechAudioTurnId;
    TArray<uint8> SpeechAudioAssembly;
    int32 ExpectedSpeechAudioChunkCount = 0;
    int32 NextSpeechAudioChunkIndex = 0;
    double SpeechAudioAssemblyStartedAt = 0.0;
};
