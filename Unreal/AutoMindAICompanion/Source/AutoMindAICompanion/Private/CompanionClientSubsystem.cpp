#include "CompanionClientSubsystem.h"
#include "WebSocketsModule.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Misc/Guid.h"
#include "Misc/EngineVersion.h"
#include "HAL/PlatformMisc.h"

void UCompanionClientSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    // Qt launches the companion with a short-lived, per-process credential.
    // Never persist this token in project settings or command-line arguments.
    const FString Token = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_TOKEN"));
    if (Token.IsEmpty()) return; // Editor/manual launch without a host is supported.

    FString Host = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_HOST"));
    if (Host.IsEmpty()) Host = TEXT("127.0.0.1");
    const FString PortText = FPlatformMisc::GetEnvironmentVariable(TEXT("AUTOMINDAI_COMPANION_PORT"));
    const int32 Port = PortText.IsEmpty() ? 8765 : FCString::Atoi(*PortText);
    if (Port < 1 || Port > 65535 || (Host != TEXT("127.0.0.1") && Host != TEXT("localhost")))
    {
        UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion: invalid trusted host/port environment."));
        return;
    }

    // The transport is deliberately IPv4 loopback-only even when the host
    // launcher supplies localhost as its equivalent name.
    if (!StartCompanion(Token, TEXT("127.0.0.1"), Port))
        UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion: could not start loopback connection."));
}

bool UCompanionClientSubsystem::StartCompanion(const FString& Token, const FString& Host, int32 Port)
{
    if (Token.IsEmpty() || Port < 1 || Port > 65535 || Host != TEXT("127.0.0.1"))
        return false;

    StopCompanion();
    SessionId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    OutboundSequence = 0;
    LastInboundSequence = 0;
    const FString Url = FString::Printf(TEXT("ws://%s:%d"), *Host, Port);
    Socket = FWebSocketsModule::Get().CreateWebSocket(Url, TEXT(""));

    Socket->OnConnected().AddUObject(this, &UCompanionClientSubsystem::HandleConnected);
    Socket->OnConnectionError().AddUObject(this, &UCompanionClientSubsystem::HandleConnectionError);
    Socket->OnClosed().AddUObject(this, &UCompanionClientSubsystem::HandleClosed);
    Socket->OnMessage().AddUObject(this, &UCompanionClientSubsystem::HandleMessage);

    // Qt's first handshake frame is intentionally unversioned: {type:"auth", token:"..."}.
    PendingToken = Token;
    Socket->Connect();
    return true;
}

void UCompanionClientSubsystem::HandleConnected()
{
    if (!Socket.IsValid()) return;
    TSharedRef<FJsonObject> Auth = MakeShared<FJsonObject>();
    Auth->SetStringField(TEXT("type"), TEXT("auth"));
    Auth->SetStringField(TEXT("token"), PendingToken);
    SendJson(Auth);
    PendingToken.Reset();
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
            AcceptedSession.IsEmpty() || AcceptedSession.Len() > 128)
        {
            StopCompanion();
            return;
        }
        // The Qt host owns the session identifier. Adopt it after the token
        // handshake; the companion must not invent a competing session id.
        SessionId = AcceptedSession;
        LastInboundSequence = 0;
        // Outbound sequence belongs to the host session, not the WebSocket
        // connection. Preserve it if the transport is authenticated again.
        bAuthenticated = true;
        SendReady();
        if (UWorld* World = GetWorld())
            World->GetTimerManager().SetTimer(HealthTimer, this, &UCompanionClientSubsystem::SendHealth, 5.0f, true);
        return;
    }

    if (Type == TEXT("auth.rejected"))
    {
        StopCompanion();
        return;
    }

    double Protocol = 0.0;
    double Sequence = 0.0;
    FString IncomingSession;
    const TSharedPtr<FJsonObject>* PayloadPtr = nullptr;
    if (!bAuthenticated ||
        !Obj->TryGetNumberField(TEXT("protocol"), Protocol) || Protocol != 1.0 ||
        !Obj->TryGetStringField(TEXT("session_id"), IncomingSession) || IncomingSession != SessionId ||
        !Obj->TryGetNumberField(TEXT("sequence"), Sequence) ||
        Sequence < 1.0 || Sequence > 9007199254740991.0 ||
        FMath::FloorToDouble(Sequence) != Sequence ||
        Sequence <= static_cast<double>(LastInboundSequence) ||
        !Obj->TryGetObjectField(TEXT("payload"), PayloadPtr) || !PayloadPtr || !PayloadPtr->IsValid())
        return;

    LastInboundSequence = static_cast<uint64>(Sequence);
    if (Type == TEXT("avatar.state"))
    {
        OnAvatarState.Broadcast(Message);
    }
    else if (Type == TEXT("host.shutdown"))
    {
        StopCompanion();
    }
}

void UCompanionClientSubsystem::SendReady()
{
    TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
    Payload->SetStringField(TEXT("runtime"), TEXT("UnrealEngine"));
    Payload->SetStringField(TEXT("runtime_version"), FEngineVersion::Current().ToString());
    Payload->SetStringField(TEXT("capabilities"), TEXT("test-avatar,emotion-channels"));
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
    if (Out.Len() > 65536) return;
    Socket->Send(Out);
}

void UCompanionClientSubsystem::HandleConnectionError(const FString& Error)
{
    UE_LOG(LogTemp, Error, TEXT("AutoMindAI Companion WebSocket error: %s"), *Error);
    bAuthenticated = false;
}

void UCompanionClientSubsystem::HandleClosed(int32, const FString&, bool)
{
    bAuthenticated = false;
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HealthTimer);
}

bool UCompanionClientSubsystem::IsConnected() const
{
    return bAuthenticated && Socket.IsValid() && Socket->IsConnected();
}

void UCompanionClientSubsystem::StopCompanion()
{
    bAuthenticated = false;
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HealthTimer);
    if (Socket.IsValid())
    {
        Socket->Close();
        Socket.Reset();
    }
    PendingToken.Reset();
    OutboundSequence = 0;
    LastInboundSequence = 0;
}

void UCompanionClientSubsystem::Deinitialize()
{
    StopCompanion();
    Super::Deinitialize();
}
