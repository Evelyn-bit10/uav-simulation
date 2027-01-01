#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RFPx4Bridge.generated.h"

class FSocket;
class FInternetAddr;

/**
 * PX4 -> UE 桥接的 UDP 接收端（运行在 UE 进程内）。
 *
 * 监听 UDP 15500，接收 px4_bridge.py 发来的 JSON 位姿帧：
 *   {"t":..,"seq":..,"dx":..,"dy":..,"dz":..,"yaw":..,"mode":"HOLD","battery":..}
 * dx/dy/dz 为相对起飞点的 UE 场景厘米位移（X=东, Y=-北, Z=上）。
 *
 * 指令发送：把 JSON 发到最近一次收到位姿的源 IP 的 15501 端口。
 */
UCLASS()
class RFPREVIEW_API URFPx4Bridge : public UObject
{
    GENERATED_BODY()

public:
    URFPx4Bridge();

    void Start(int32 InPosePort = 15500, int32 InCmdPort = 15501);
    void Stop();
    void Poll();
    bool SendCommand(const FString& Json);
    bool HasFreshPose(float MaxAgeSeconds = 0.5f) const;

    double DX = 0.0;
    double DY = 0.0;
    double DZ = 0.0;
    double Yaw = 0.0;
    int32 Sequence = -1;
    FString Mode;
    int32 Battery = 0;
    double LastReceiveSeconds = 0.0;
    bool bRunning = false;
    bool bHasPose = false;
    FString LastError;

private:
    void ParseFrame(const uint8* Data, int32 Size);
    void RememberPeer(FInternetAddr& Source);

    FSocket* Socket = nullptr;
    TSharedPtr<FInternetAddr> PeerAddr;
    int32 PosePort = 15500;
    int32 CmdPort = 15501;
};
