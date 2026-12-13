#include "CompanionClientSubsystem.h"
#include "WebSocketsModule.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Misc/EngineVersion.h"
#include "HAL/PlatformMisc.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Base64.h"
#include "HAL/PlatformTime.h"

void UCompanionClientSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const FString Token = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_TOKEN"));
    if (Token.IsEmpty()) return;
    FString Host = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_HOST"));
    if (Host.IsEmpty()) Host = TEXT("127.0.0.1");
    const FString PortText = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_PORT"));
    const int32 Port = PortText.IsEmpty() ? 8765 : FCString::Atoi(*PortText);
    if (Port < 1 || Port > 65535 || (Host != TEXT("127.0.0.1") && Host != TEXT("localhost")))
    {
        UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion: invalid trusted host/port environment."));
        return;
    }
    if (!StartCompanion(Token, TEXT("127.0.0.1"), Port))
        UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion: could not start loopback connection."));
}

bool UCompanionClientSubsystem::StartCompanion(const FString& Token, const FString& Host, int32 Port)
{
    if (Token.IsEmpty() || Port < 1 || Port > 65535 || Host != TEXT("127.0.0.1")) return false;
    StopCompanion();
    bStopping = false;
    AuthToken = Token;
    CompanionHost = Host;
    CompanionPort = Port;
    SessionId.Reset();
    OutboundSequence = 0;
    LastInboundSequence = 0;
    ReconnectAttempt = 0;
    ConnectSocket();
    return true;
}

void UCompanionClientSubsystem::ConnectSocket()
{
    if (bStopping || AuthToken.IsEmpty()) return;
    const FString Url = FString::Printf(TEXT("ws://%s:%d"), *CompanionHost, CompanionPort);
    Socket = FWebSocketsModule::Get().CreateWebSocket(Url, TEXT(""));
    if (!Socket.IsValid()) { ScheduleReconnect(); return; }
    Socket->OnConnected().AddUObject(this, &UCompanionClientSubsystem::HandleConnected);
    Socket->OnConnectionError().AddUObject(this, &UCompanionClientSubsystem::HandleConnectionError);
    Socket->OnClosed().AddUObject(this, &UCompanionClientSubsystem::HandleClosed);
    Socket->OnMessage().AddUObject(this, &UCompanionClientSubsystem::HandleMessage);
    Socket->Connect();
}

void UCompanionClientSubsystem::HandleConnected()
{
    if (!Socket.IsValid() || bStopping) return;
    TSharedRef<FJsonObject> Auth = MakeShared<FJsonObject>();
    Auth->SetStringField(TEXT("type"), TEXT("auth"));
    Auth->SetStringField(TEXT("token"), AuthToken);
    SendJson(Auth);
    ClearHandshakeTicker();
    HandshakeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &UCompanionClientSubsystem::HandleHandshakeTimeout), 8.0f);
}

void UCompanionClientSubsystem::HandleMessage(const FString& Message)
{
    if (Message.Len() > 65536) return;
    TSharedPtr<FJsonObject> Obj;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Message);
    if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return;
    FString Type;
    if (!Obj->TryGetStringField(TEXT("type"), Type)) return;

    if (Type == TEXT("auth.accepted"))
    {
        FString AcceptedSession;
        if (!Obj->TryGetStringField(TEXT("session_id"), AcceptedSession) ||
            AcceptedSession.IsEmpty() || AcceptedSession.Len() > 128) { StopCompanion(); return; }
        if (!SessionId.IsEmpty() && SessionId != AcceptedSession)
        {
            OutboundSequence = 0;
            LastInboundSequence = 0;
        }
        SessionId = AcceptedSession;
        ClearHandshakeTicker();
        // A delayed auth acknowledgement can arrive just after the timeout
        // scheduled a reconnect. Cancel that pending ticker or it will close
        // this now-authenticated socket and create an unnecessary reconnect.
        ClearReconnectTicker();
        ReconnectAttempt = 0;
        bReconnectScheduled = false;
        bAuthenticated = true;
        SendReady();
        if (UWorld* World = GetWorld())
            World->GetTimerManager().SetTimer(HealthTimer, this, &UCompanionClientSubsystem::SendHealth, 5.0f, true);
        return;
    }
    if (Type == TEXT("auth.rejected"))
    {
        UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion: host rejected authentication."));
        StopCompanion();
        return;
    }

    double Protocol = 0.0, Sequence = 0.0;
    FString IncomingSession;
    const TSharedPtr<FJsonObject>* PayloadPtr = nullptr;
    if (!bAuthenticated ||
        !Obj->TryGetNumberField(TEXT("protocol"), Protocol) || Protocol != 1.0 ||
        !Obj->TryGetStringField(TEXT("session_id"), IncomingSession) || IncomingSession != SessionId ||
        !Obj->TryGetNumberField(TEXT("sequence"), Sequence) || Sequence < 1.0 ||
        Sequence > 9007199254740991.0 || FMath::FloorToDouble(Sequence) != Sequence ||
        Sequence <= static_cast<double>(LastInboundSequence) ||
        !Obj->TryGetObjectField(TEXT("payload"), PayloadPtr) || !PayloadPtr || !PayloadPtr->IsValid()) return;

    LastInboundSequence = static_cast<uint64>(Sequence);
    if (Type == TEXT("avatar.state")) OnAvatarState.Broadcast(Message);
    else if (Type == TEXT("avatar.mhr.expression") || Type == TEXT("avatar.mhr.expression.cleared"))
        OnMhrExpressionFrame.Broadcast(Message);
    else if (Type == TEXT("speech.started") || Type == TEXT("speech.visemes") ||
             Type == TEXT("speech.ended"))
    {
        if (Type == TEXT("speech.started") || Type == TEXT("speech.ended"))
        {
            if (SpeechAudioAssemblyTickerHandle.IsValid())
            {
                FTSTicker::GetCoreTicker().RemoveTicker(SpeechAudioAssemblyTickerHandle);
                SpeechAudioAssemblyTickerHandle.Reset();
            }
            SpeechAudioAssembly.Reset();
            ActiveSpeechAudioTurnId.Reset();
            ExpectedSpeechAudioChunkCount = 0;
            NextSpeechAudioChunkIndex = 0;
            SpeechAudioAssemblyStartedAt = 0.0;
            if (Type == TEXT("speech.started"))
            {
                FString StartedTurnId;
                if ((*PayloadPtr)->TryGetStringField(TEXT("turn_id"), StartedTurnId) &&
                    !StartedTurnId.IsEmpty() && StartedTurnId.Len() <= 128)
                    ActiveSpeechAudioTurnId = StartedTurnId;
            }
        }
        OnSpeechEvent.Broadcast(Message);
    }
    else if (Type == TEXT("speech.audio"))
    {
        FString Encoding, TurnId, EncodedData;
        double SampleRate = 0.0, Channels = 0.0, ChunkIndex = -1.0, ChunkCount = 0.0, ByteCount = -1.0;
        if (!(*PayloadPtr)->TryGetStringField(TEXT("encoding"), Encoding) ||
            Encoding != TEXT("pcm_s16le") ||
            !(*PayloadPtr)->TryGetStringField(TEXT("turn_id"), TurnId) ||
            TurnId.IsEmpty() || TurnId.Len() > 128 ||
            !(*PayloadPtr)->TryGetStringField(TEXT("data"), EncodedData) ||
            !(*PayloadPtr)->TryGetNumberField(TEXT("sample_rate"), SampleRate) ||
            !(*PayloadPtr)->TryGetNumberField(TEXT("channels"), Channels) ||
            !(*PayloadPtr)->TryGetNumberField(TEXT("chunk_index"), ChunkIndex) ||
            !(*PayloadPtr)->TryGetNumberField(TEXT("chunk_count"), ChunkCount) ||
            !(*PayloadPtr)->TryGetNumberField(TEXT("byte_count"), ByteCount) ||
            SampleRate != 16000.0 || Channels != 1.0 || ChunkIndex < 0.0 || ChunkIndex >= ChunkCount ||
            ChunkCount < 1.0 || ChunkCount > 128.0 || ByteCount < 2.0 ||
            ByteCount > 12288.0 || FMath::FloorToDouble(ChunkIndex) != ChunkIndex ||
            FMath::FloorToDouble(ChunkCount) != ChunkCount ||
            FMath::FloorToDouble(ByteCount) != ByteCount) return;
        TArray<uint8> Pcm;
        if (!FBase64::Decode(EncodedData, Pcm) || Pcm.Num() != static_cast<int32>(ByteCount) ||
            (Pcm.Num() % 2) != 0) return;

        constexpr int32 MaxAssembledAudioBytes = 1024 * 1024;
        const double Now = FPlatformTime::Seconds();
        const int32 Index = static_cast<int32>(ChunkIndex);
        const int32 Count = static_cast<int32>(ChunkCount);
        // Audio must belong to the currently announced speech.started turn.
        // This prevents an unrelated/stale turn from opening a new assembly.
        if (ActiveSpeechAudioTurnId.IsEmpty() || ActiveSpeechAudioTurnId != TurnId)
            return;
        if (Index == 0)
        {
            if (NextSpeechAudioChunkIndex != 0 || SpeechAudioAssembly.Num() != 0)
                return;
            ExpectedSpeechAudioChunkCount = Count;
            NextSpeechAudioChunkIndex = 0;
            SpeechAudioAssemblyStartedAt = Now;
            if (SpeechAudioAssemblyTickerHandle.IsValid())
                FTSTicker::GetCoreTicker().RemoveTicker(SpeechAudioAssemblyTickerHandle);
            SpeechAudioAssemblyTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateUObject(this, &UCompanionClientSubsystem::HandleSpeechAudioAssemblyTimeout),
                1.0f);
        }
        if (ActiveSpeechAudioTurnId != TurnId ||
            ExpectedSpeechAudioChunkCount != Count ||
            Index != NextSpeechAudioChunkIndex ||
            SpeechAudioAssembly.Num() + Pcm.Num() > MaxAssembledAudioBytes)
        {
            SpeechAudioAssembly.Reset();
            ActiveSpeechAudioTurnId.Reset();
            ExpectedSpeechAudioChunkCount = 0;
            NextSpeechAudioChunkIndex = 0;
            SpeechAudioAssemblyStartedAt = 0.0;
            if (SpeechAudioAssemblyTickerHandle.IsValid())
            {
                FTSTicker::GetCoreTicker().RemoveTicker(SpeechAudioAssemblyTickerHandle);
                SpeechAudioAssemblyTickerHandle.Reset();
            }
            return;
        }

        OnSpeechAudioChunk.Broadcast(TurnId, Pcm, static_cast<int32>(SampleRate), Index, Count);
        SpeechAudioAssembly.Append(Pcm);
        ++NextSpeechAudioChunkIndex;
        if (NextSpeechAudioChunkIndex == ExpectedSpeechAudioChunkCount)
        {
            OnSpeechAudioReady.Broadcast(TurnId, SpeechAudioAssembly);
            SpeechAudioAssembly.Reset();
            ActiveSpeechAudioTurnId.Reset();
            ExpectedSpeechAudioChunkCount = 0;
            NextSpeechAudioChunkIndex = 0;
            SpeechAudioAssemblyStartedAt = 0.0;
            if (SpeechAudioAssemblyTickerHandle.IsValid())
            {
                FTSTicker::GetCoreTicker().RemoveTicker(SpeechAudioAssemblyTickerHandle);
                SpeechAudioAssemblyTickerHandle.Reset();
            }
        }
    }
    else if (Type == TEXT("avatar.quality.recommendation"))
    {
        if (ApplyAvatarQualityRecommendation(*PayloadPtr))
        {
            LatestAvatarQualityJson = Message;
            OnAvatarQualityReceived.Broadcast(Message);
        }
    }
    else if (Type == TEXT("avatar.gaze")) OnAvatarGaze.Broadcast(Message);
    else if (Type == TEXT("host.shutdown")) StopCompanion();
}

bool UCompanionClientSubsystem::HandleSpeechAudioAssemblyTimeout(float)
{
    constexpr double AssemblyTimeoutSeconds = 10.0;
    if (SpeechAudioAssembly.Num() == 0 ||
        FPlatformTime::Seconds() - SpeechAudioAssemblyStartedAt <= AssemblyTimeoutSeconds)
        return true;

    UE_LOG(LogTemp, Warning, TEXT("AutoMindAI Companion: discarded incomplete speech PCM assembly after timeout."));
    SpeechAudioAssembly.Reset();
    ActiveSpeechAudioTurnId.Reset();
    ExpectedSpeechAudioChunkCount = 0;
    NextSpeechAudioChunkIndex = 0;
    SpeechAudioAssemblyStartedAt = 0.0;
    SpeechAudioAssemblyTickerHandle.Reset();
    return false;
}

void UCompanionClientSubsystem::SendReady()
{
    TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
    Payload->SetStringField(TEXT("runtime"), TEXT("UnrealEngine"));
    Payload->SetStringField(TEXT("runtime_version"), FEngineVersion::Current().ToString());
    Payload->SetStringField(TEXT("capabilities"), TEXT("test-avatar,emotion-channels,speech-visemes,speech-pcm-s16le-16khz,gaze-intent,mhr-expression-72"));
    SendEnvelope(TEXT("companion.ready"), Payload);
}

void UCompanionClientSubsystem::SendHealth()
{
    if (!bAuthenticated || !Socket.IsValid() || !Socket->IsConnected()) return;
    TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
    Payload->SetStringField(TEXT("status"), TEXT("ok"));
    Payload->SetNumberField(TEXT("uptime_seconds"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
    SendEnvelope(TEXT("companion.health"), Payload);
}

void UCompanionClientSubsystem::SendEnvelope(const FString& Type, const TSharedRef<FJsonObject>& Payload)
{
    TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
    Obj->SetNumberField(TEXT("protocol"), 1);
    Obj->SetStringField(TEXT("type"), Type);
    Obj->SetStringField(TEXT("session_id"), SessionId);
    Obj->SetNumberField(TEXT("sequence"), static_cast<double>(++OutboundSequence));
    Obj->SetObjectField(TEXT("payload"), Payload);
    SendJson(Obj);
}

void UCompanionClientSubsystem::SendJson(const TSharedRef<FJsonObject>& Object)
{
    if (!Socket.IsValid() || !Socket->IsConnected()) return;
    FString Out;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
    FJsonSerializer::Serialize(Object, Writer);
    if (Out.Len() <= 65536) Socket->Send(Out);
}

void UCompanionClientSubsystem::HandleConnectionError(const FString& Error)
{
    UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion WebSocket error: %s"), *Error);
    bAuthenticated = false;
    ClearHandshakeTicker();
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HealthTimer);
    ScheduleReconnect();
}

void UCompanionClientSubsystem::HandleClosed(int32, const FString&, bool)
{
    bAuthenticated = false;
    ClearHandshakeTicker();
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HealthTimer);
    ScheduleReconnect();
}

void UCompanionClientSubsystem::ScheduleReconnect()
{
    if (bStopping || AuthToken.IsEmpty() || bReconnectScheduled) return;
    bAuthenticated = false;
    bReconnectScheduled = true;
    const float Delay = FMath::Min(30.0f, FMath::Pow(2.0f, static_cast<float>(ReconnectAttempt)));
    ReconnectAttempt = FMath::Min(ReconnectAttempt + 1, 5);
    UE_LOG(LogTemp, Warning, TEXT("AutoMindAI Companion: reconnect scheduled in %.0f seconds."), Delay);
    ClearReconnectTicker();
    ReconnectTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &UCompanionClientSubsystem::HandleReconnectTick), Delay);
}

bool UCompanionClientSubsystem::HandleReconnectTick(float)
{
    ReconnectTickerHandle.Reset();
    bReconnectScheduled = false;
    if (!bStopping)
    {
        if (Socket.IsValid())
        {
            Socket->OnConnected().Clear();
            Socket->OnConnectionError().Clear();
            Socket->OnClosed().Clear();
            Socket->OnMessage().Clear();
            Socket->Close();
            Socket.Reset();
        }
        ConnectSocket();
    }
    return false;
}

bool UCompanionClientSubsystem::HandleHandshakeTimeout(float)
{
    HandshakeTickerHandle.Reset();
    if (!bAuthenticated && !bStopping)
    {
        UE_LOG(LogTemp, Warning, TEXT("AutoMindAI Companion: authentication handshake timed out."));
        ScheduleReconnect();
        if (Socket.IsValid()) Socket->Close();
    }
    return false;
}

void UCompanionClientSubsystem::ClearReconnectTicker()
{
    if (ReconnectTickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(ReconnectTickerHandle);
        ReconnectTickerHandle.Reset();
    }
}

void UCompanionClientSubsystem::ClearHandshakeTicker()
{
    if (HandshakeTickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(HandshakeTickerHandle);
        HandshakeTickerHandle.Reset();
    }
}

bool UCompanionClientSubsystem::IsConnected() const
{
    return bAuthenticated && Socket.IsValid() && Socket->IsConnected();
}

bool UCompanionClientSubsystem::GetLatestAvatarQualityRecommendation(FString& Json) const
{
    Json = LatestAvatarQualityJson;
    return !Json.IsEmpty();
}

void UCompanionClientSubsystem::StopCompanion()
{
    RestoreAvatarQualitySettings();
    if (bAvatarQualityApplied)
        OnAvatarQualityReset.Broadcast();
    bAvatarQualityApplied = false;
    LatestAvatarQualityJson.Reset();
    bStopping = true;
    bAuthenticated = false;
    ClearReconnectTicker();
    ClearHandshakeTicker();
    bReconnectScheduled = false;
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HealthTimer);
    if (Socket.IsValid())
    {
        Socket->OnConnected().Clear();
        Socket->OnConnectionError().Clear();
        Socket->OnClosed().Clear();
        Socket->OnMessage().Clear();
        Socket->Close();
        Socket.Reset();
    }
    AuthToken.Reset();
    SessionId.Reset();
    if (SpeechAudioAssemblyTickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(SpeechAudioAssemblyTickerHandle);
        SpeechAudioAssemblyTickerHandle.Reset();
    }
    SpeechAudioAssembly.Reset();
    ActiveSpeechAudioTurnId.Reset();
    ExpectedSpeechAudioChunkCount = 0;
    NextSpeechAudioChunkIndex = 0;
    SpeechAudioAssemblyStartedAt = 0.0;
    OutboundSequence = 0;
    LastInboundSequence = 0;
    ReconnectAttempt = 0;
}

void UCompanionClientSubsystem::ApplyQualityConsoleVariable(const TCHAR* Name, const FString& Value)
{
    IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
    if (!Variable) return;

    const FString Key(Name);
    if (!PreviousQualityConsoleValues.Contains(Key))
        PreviousQualityConsoleValues.Add(Key, Variable->GetString());

    Variable->Set(*Value, ECVF_SetByCode);
}

bool UCompanionClientSubsystem::ApplyAvatarQualityRecommendation(
    const TSharedPtr<FJsonObject>& Payload)
{
    if (!Payload.IsValid()) return false;

    double Version = 0.0;
    double ScreenPercentage = 0.0;
    double TexturePoolMb = 0.0;
    double ShadowQuality = 0.0;
    double EffectsQuality = 0.0;
    double AnimationUpdateHz = 0.0;
    FString Tier;
    FString HairQuality;
    bool bEnablePostProcessing = false;
    bool bEnableThreeDimensionalAvatar = false;
    bool bApplyChanges = false;
    bool bSafetyLimited = false;

    if (!Payload->TryGetNumberField(TEXT("policy_version"), Version) ||
        !Payload->TryGetStringField(TEXT("tier"), Tier) ||
        !Payload->TryGetNumberField(TEXT("screen_percentage"), ScreenPercentage) ||
        !Payload->TryGetNumberField(TEXT("texture_pool_mb"), TexturePoolMb) ||
        !Payload->TryGetNumberField(TEXT("shadow_quality"), ShadowQuality) ||
        !Payload->TryGetNumberField(TEXT("effects_quality"), EffectsQuality) ||
        !Payload->TryGetNumberField(TEXT("animation_update_hz"), AnimationUpdateHz) ||
        !Payload->TryGetStringField(TEXT("hair_quality"), HairQuality) ||
        !Payload->TryGetBoolField(TEXT("enable_post_processing"), bEnablePostProcessing) ||
        !Payload->TryGetBoolField(TEXT("enable_three_dimensional_avatar"), bEnableThreeDimensionalAvatar) ||
        !Payload->TryGetBoolField(TEXT("apply_changes"), bApplyChanges) ||
        !Payload->TryGetBoolField(TEXT("safety_limited"), bSafetyLimited))
        return false;

    const auto IsIntegerInRange = [](double Value, double Minimum, double Maximum)
    {
        return FMath::IsFinite(Value) && FMath::FloorToDouble(Value) == Value &&
               Value >= Minimum && Value <= Maximum;
    };

    if (Version != 1.0 ||
        (Tier != TEXT("Minimal") && Tier != TEXT("Balanced") && Tier != TEXT("High")) ||
        !IsIntegerInRange(ScreenPercentage, 50.0, 100.0) ||
        !IsIntegerInRange(TexturePoolMb, 128.0, 8192.0) ||
        !IsIntegerInRange(ShadowQuality, 0.0, 3.0) ||
        !IsIntegerInRange(EffectsQuality, 0.0, 3.0) ||
        !IsIntegerInRange(AnimationUpdateHz, 5.0, 120.0) ||
        (HairQuality != TEXT("cards") && HairQuality != TEXT("strands")))
        return false;

    // Always surface the validated recommendation to Blueprint so a project
    // can map hair cards/strands and avatar visibility to its actual MetaHuman.
    // The native adapter changes only documented rendering CVars.
    if (bApplyChanges)
    {
        bAvatarQualityApplied = true;
        ApplyQualityConsoleVariable(TEXT("r.ScreenPercentage"),
                                    FString::FromInt(static_cast<int32>(ScreenPercentage)));
        ApplyQualityConsoleVariable(TEXT("r.Streaming.PoolSize"),
                                    FString::FromInt(static_cast<int32>(TexturePoolMb)));
        ApplyQualityConsoleVariable(TEXT("sg.ShadowQuality"),
                                    FString::FromInt(static_cast<int32>(ShadowQuality)));
        ApplyQualityConsoleVariable(TEXT("sg.EffectsQuality"),
                                    FString::FromInt(static_cast<int32>(EffectsQuality)));
        ApplyQualityConsoleVariable(TEXT("sg.PostProcessQuality"),
            FString::FromInt(bEnablePostProcessing
                ? static_cast<int32>(EffectsQuality) : 0));
    }

    UE_LOG(LogTemp, Log,
        TEXT("AutoMindAI avatar quality: tier=%s screen=%d%% texture=%d MiB hair=%s apply=%s safetyLimited=%s 3D=%s anim=%dHz"),
        *Tier, static_cast<int32>(ScreenPercentage), static_cast<int32>(TexturePoolMb),
        *HairQuality, bApplyChanges ? TEXT("true") : TEXT("false"),
        bSafetyLimited ? TEXT("true") : TEXT("false"),
        bEnableThreeDimensionalAvatar ? TEXT("true") : TEXT("false"),
        static_cast<int32>(AnimationUpdateHz));
    return true;
}

void UCompanionClientSubsystem::RestoreAvatarQualitySettings()
{
    for (const TPair<FString, FString>& Entry : PreviousQualityConsoleValues)
    {
        if (IConsoleVariable* Variable =
                IConsoleManager::Get().FindConsoleVariable(*Entry.Key))
            Variable->Set(*Entry.Value, ECVF_SetByCode);
    }
    PreviousQualityConsoleValues.Reset();
}

void UCompanionClientSubsystem::Deinitialize()
{
    StopCompanion();
    Super::Deinitialize();
}
