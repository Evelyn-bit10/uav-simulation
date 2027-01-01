#include "RFPx4Bridge.h"

#include "Dom/JsonObject.h"
#include "IPAddress.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

URFPx4Bridge::URFPx4Bridge()
{
}

void URFPx4Bridge::Start(int32 InPosePort, int32 InCmdPort)
{
    PosePort = InPosePort;
    CmdPort = InCmdPort;
    if (Socket)
    {
        return;
    }

    ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (!SocketSubsystem)
    {
        LastError = TEXT("no socket subsystem");
        return;
    }

    Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("RFPx4Bridge"));
    if (!Socket)
    {
        LastError = TEXT("create udp socket failed");
        return;
    }

    Socket->SetNonBlocking(true);

    TSharedRef<FInternetAddr> LocalAddr = SocketSubsystem->CreateInternetAddr();
    LocalAddr->SetAnyAddress();
    LocalAddr->SetPort(PosePort);
    if (!Socket->Bind(*LocalAddr))
    {
        LastError = FString::Printf(TEXT("bind udp %d failed"), PosePort);
        SocketSubsystem->DestroySocket(Socket);
        Socket = nullptr;
        return;
    }

    bRunning = true;
    LastError.Reset();
}

void URFPx4Bridge::Stop()
{
    if (Socket)
    {
        if (ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
        {
            SocketSubsystem->DestroySocket(Socket);
        }
        Socket = nullptr;
    }
    bRunning = false;
    bHasPose = false;
}

bool URFPx4Bridge::HasFreshPose(float MaxAgeSeconds) const
{
    return bHasPose && (FPlatformTime::Seconds() - LastReceiveSeconds) <= MaxAgeSeconds;
}

void URFPx4Bridge::RememberPeer(FInternetAddr& Source)
{
    ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (!SocketSubsystem)
    {
        return;
    }

    const FString Ip = Source.ToString(false);
    if (Ip.IsEmpty())
    {
        return;
    }

    TSharedRef<FInternetAddr> Addr = SocketSubsystem->CreateInternetAddr();
    bool bValid = false;
    Addr->SetIp(*Ip, bValid);
    if (bValid)
    {
        Addr->SetPort(CmdPort);
        PeerAddr = Addr;
    }
}

void URFPx4Bridge::ParseFrame(const uint8* Data, int32 Size)
{
    const FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(Data), Size);
    const FString Str(Converter.Length(), Converter.Get());

    TSharedPtr<FJsonObject> Obj;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Str);
    if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
    {
        return;
    }

    double V = 0.0;
    if (Obj->TryGetNumberField(TEXT("dx"), V)) DX = V;
    if (Obj->TryGetNumberField(TEXT("dy"), V)) DY = V;
    if (Obj->TryGetNumberField(TEXT("dz"), V)) DZ = V;
    if (Obj->TryGetNumberField(TEXT("yaw"), V)) Yaw = V;
    if (Obj->TryGetNumberField(TEXT("seq"), V)) Sequence = FMath::RoundToInt(V);
    if (Obj->TryGetNumberField(TEXT("battery"), V)) Battery = FMath::RoundToInt(V);

    FString S;
    if (Obj->TryGetStringField(TEXT("mode"), S)) Mode = S;

    LastReceiveSeconds = FPlatformTime::Seconds();
    bHasPose = true;
}

void URFPx4Bridge::Poll()
{
    if (!Socket)
    {
        return;
    }

    ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (!SocketSubsystem)
    {
        return;
    }

    uint8 Buffer[2048];
    int32 BytesRead = 0;
    for (;;)
    {
        TSharedRef<FInternetAddr> Source = SocketSubsystem->CreateInternetAddr();
        if (!Socket->RecvFrom(Buffer, static_cast<int32>(sizeof(Buffer)), BytesRead, *Source) || BytesRead <= 0)
        {
            break;
        }
        RememberPeer(*Source);
        ParseFrame(Buffer, BytesRead);
    }
}

bool URFPx4Bridge::SendCommand(const FString& Json)
{
    if (!Socket || !PeerAddr.IsValid())
    {
        LastError = TEXT("no pose received yet");
        return false;
    }

    const FTCHARToUTF8 Utf8(*Json);
    int32 BytesSent = 0;
    if (!Socket->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), BytesSent, *PeerAddr))
    {
        LastError = TEXT("send failed");
        return false;
    }
    return true;
}
