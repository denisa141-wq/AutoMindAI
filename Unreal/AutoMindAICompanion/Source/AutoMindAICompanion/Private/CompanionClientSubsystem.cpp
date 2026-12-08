#include "CompanionClientSubsystem.h"
#include "WebSocketsModule.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Misc/Guid.h"
#include "Misc/EngineVersion.h"

bool UCompanionClientSubsystem::StartCompanion(const FString& Token, const FString& Host, int32 Port)
{
    if (Token.IsEmpty() || Port < 1 || Port > 65535 || Host != TEXT("127.0.0.1"))
        return false;

    StopCompanion();
    SessionId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Url = FString::Printf(TEXT("ws://%s:%d"), *Host, Port);
    Socket = FWebSocketsModule::Get().CreateWebSocket(Url, TEXT(""));

    Socket->OnConnected().AddUObject(this, &UCompanionClientSubsystem::HandleConnected);
    Socket->OnConnectionError().AddUObject(this, &UCompanionClientSubsystem::HandleConnectionError);
    Socket->OnClosed().AddUObject(this, &UCompanionClientSubsystem::HandleClosed);
    Socket->OnMessage().AddUObject(this, &UCompanionClientSubsystem::HandleMessage);

    // Token is sent only after the loopback socket is established; it is never logged.
    Socket->Connect();
    PendingToken = Token;
    return true;
}

void UCompanionClientSubsystem::HandleConnected()
{
    if (!Socket.IsValid()) return;
    TSharedRef<FJsonObject> Auth = MakeShared<FJsonObject>();
    Auth->SetStringField(TEXT("type"), TEXT("companion.auth"));
    Auth->SetStringField(TEXT("protocol"), TEXT("1"));
    Auth->SetStringField(TEXT("session_id"), SessionId);
    Auth->SetStringField(TEXT("token"), PendingToken);
    SendJson(Auth);
    PendingToken.Reset();
}

void UCompanionClientSubsystem::HandleMessage(const FString& Message)
{
    TSharedPtr<FJsonObject> Obj;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Message);
    if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return;

    FString Type;
    if (!Obj->TryGetStringField(TEXT("type"), Type)) return;

    if (Type == TEXT("companion.authenticated"))
    {
        bAuthenticated = true;
        SendReady();
        if (UWorld* World = GetWorld())
            World->GetTimerManager().SetTimer(HealthTimer, this, &UCompanionClientSubsystem::SendHealth, 5.0f, true);
    }
    else if (Type == TEXT("avatar.state") && bAuthenticated)
    {
        OnAvatarState.Broadcast(Message);
    }
    else if (Type == TEXT("companion.auth_failed"))
    {
        StopCompanion();
    }
}

void UCompanionClientSubsystem::SendReady()
{
    TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
    Obj->SetStringField(TEXT("type"), TEXT("companion.ready"));
    Obj->SetStringField(TEXT("protocol"), TEXT("1"));
    Obj->SetStringField(TEXT("session_id"), SessionId);
    Obj->SetStringField(TEXT("runtime"), TEXT("UnrealEngine"));
    Obj->SetStringField(TEXT("runtime_version"), FEngineVersion::Current().ToString());
    SendJson(Obj);
}

void UCompanionClientSubsystem::SendHealth()
{
    if (!bAuthenticated || !Socket.IsValid() || !Socket->IsConnected()) return;
    TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
    Obj->SetStringField(TEXT("type"), TEXT("companion.health"));
    Obj->SetStringField(TEXT("session_id"), SessionId);
    Obj->SetStringField(TEXT("status"), TEXT("ok"));
    Obj->SetNumberField(TEXT("uptime_seconds"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
    SendJson(Obj);
}

void UCompanionClientSubsystem::SendJson(const TSharedRef<FJsonObject>& Object)
{
    if (!Socket.IsValid() || !Socket->IsConnected()) return;
    FString Out;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
    FJsonSerializer::Serialize(Object, Writer);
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
}

void UCompanionClientSubsystem::Deinitialize()
{
    StopCompanion();
    Super::Deinitialize();
}
