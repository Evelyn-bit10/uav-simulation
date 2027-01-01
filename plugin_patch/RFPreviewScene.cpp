#include "RFPreviewScene.h"
#include "RFPx4Bridge.h"
#include "TimerManager.h"
#include "RFMobileRover.h"
#include "RFBackendClientComponent.h"
#include "RFBackendProtocol.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

namespace
{
    const FVector DefaultTx(150, 180, 120);
    const FVector DefaultRx(910, 270, 120);
    const FBox MetalRack(FVector(520, 510, 0), FVector(735, 585, 225));

    FVector ReflectionPoint(const FVector& Start, const FVector& End, double WallY)
    {
        FVector Image = Start;
        Image.Y = 2 * WallY - Start.Y;
        const double Fraction = (WallY - Image.Y) / (End.Y - Image.Y);
        return FMath::Lerp(Image, End, Fraction);
    }

    double PathLength(const TArray<FVector>& Points)
    {
        double Length = 0;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            Length += FVector::Distance(Points[Index - 1], Points[Index]);
        }
        return Length;
    }
}

ARFPreviewScene::ARFPreviewScene()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SceneOrigin"));
    Backend = CreateDefaultSubobject<URFBackendClientComponent>(TEXT("RFBackendClient"));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeAsset(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ChannelCore(
        TEXT("/Game/RFDemo/Materials/M_RFChannelCore.M_RFChannelCore"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ChannelEffect(
        TEXT("/Game/RFDemo/Materials/M_RFChannelEffect.M_RFChannelEffect"));
    Cube = CubeAsset.Object;
    Cylinder = CylinderAsset.Object;
    Sphere = SphereAsset.Object;
    ChannelCoreMaterial = ChannelCore.Get();
    ChannelEffectMaterial = ChannelEffect.Get();

    auto Instances = [this](const TCHAR* Name, UStaticMesh* Mesh)
    {
        auto* Component = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Component->SetupAttachment(RootComponent);
        Component->SetStaticMesh(Mesh);
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return Component;
    };

    Walls = Instances(TEXT("CutawayWalls"), Cube);
    Floor = Instances(TEXT("FloorAndPlinth"), Cube);
    Furniture = Instances(TEXT("InstrumentsAndRacks"), Cube);
    Worktops = Instances(TEXT("BenchesAndFrames"), Cube);
    AntennaBodies = Instances(TEXT("AntennaHeads"), Cube);
    AntennaStands = Instances(TEXT("AntennaTripods"), Cylinder);
    DirectLines = Instances(TEXT("DirectPaths"), Cylinder);
    ReflectedLines = Instances(TEXT("ReflectedPaths"), Cylinder);
    PathPoints = Instances(TEXT("ReflectionPoints"), Sphere);
    SelectedPathLines = Instances(TEXT("SelectedPathLines"), Cylinder);
    SelectedPathPoints = Instances(TEXT("SelectedPathEvents"), Sphere);
    SelectedPathPulse = Instances(TEXT("SelectedPathPulse"), Sphere);
    PathPulseGuides = Instances(TEXT("ChannelPulseGuides"), Cylinder);
    PathPulseRings = Instances(TEXT("ChannelPulseRings"), PlaneAsset.Object);
    PathInteractionRings = Instances(TEXT("ChannelInteractionRings"), PlaneAsset.Object);
    PathInteractionArrows = Instances(TEXT("ChannelInteractionArrows"), ConeAsset.Object);
    PathPulseTrail.SetNum(FRFPathDisplay::TypeCount);
    MobilityRouteLines = Instances(TEXT("MobilityRouteLines"), Cylinder);
    MobilityRouteAnchors = Instances(TEXT("MobilityRouteAnchors"), Sphere);
    MobilityReceiverMarker = Instances(TEXT("MobilityReceiverMarker"), Sphere);
    MobilityFocusedPathLines = Instances(TEXT("MobilityFocusedPathLines"), Cylinder);
    MobilityFocusedPathPoints = Instances(TEXT("MobilityFocusedPathPoints"), Sphere);
    MobilityPathLines.SetNum(FRFPathDisplay::TypeCount);
    for (int32 Index = 0; Index < FRFPathDisplay::TypeCount; ++Index)
        MobilityPathLines[Index] = Instances(*FString::Printf(TEXT("MobilityPathLines_%d"), Index), Cylinder);
    PathLineComponents.SetNum(FRFPathDisplay::TypeCount);
    PathPointComponents.SetNum(FRFPathDisplay::TypeCount);
    for (int32 Index = 0; Index < FRFPathDisplay::TypeCount; ++Index)
    {
        PathPulseTrail[Index] = Instances(*FString::Printf(TEXT("PathPulseTrail_%d"), Index), PlaneAsset.Object);
        PathLineComponents[Index] = Index == 0 ? DirectLines.Get() : (Index == 2 ? ReflectedLines.Get()
            : Instances(*FString::Printf(TEXT("PathTypeLines_%d"), Index), Cylinder));
        PathPointComponents[Index] = Index == 2 ? PathPoints.Get()
            : Instances(*FString::Printf(TEXT("PathTypeEvents_%d"), Index), Sphere);
    }
    Glass = Instances(TEXT("GlassPartition"), Cube);

    Door = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Door"));
    Door->SetupAttachment(RootComponent);
    Door->SetStaticMesh(Cube);
    Door->SetMobility(EComponentMobility::Movable);
    Door->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    CoveragePlane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoverageProjection"));
    CoveragePlane->SetupAttachment(RootComponent);
    CoveragePlane->SetStaticMesh(PlaneAsset.Object);
    CoveragePlane->SetRelativeLocation(FVector(500, 300, 3));
    CoveragePlane->SetRelativeScale3D(FVector(10, 6, 1));
    CoveragePlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoveragePlane->SetCastShadow(false);

    DemoCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DemoCamera"));
    DemoCamera->SetupAttachment(RootComponent);
    DemoCamera->FieldOfView = 52;
    DemoCamera->PostProcessSettings.bOverride_AutoExposureMethod = true;
    DemoCamera->PostProcessSettings.AutoExposureMethod = AEM_Manual;
    DemoCamera->PostProcessSettings.bOverride_AutoExposureBias = true;
    DemoCamera->PostProcessSettings.AutoExposureBias = 0;
    DemoCamera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    DemoCamera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
    DemoCamera->PostProcessSettings.bOverride_BloomIntensity = true;
    DemoCamera->PostProcessSettings.BloomIntensity = .12f;
    DemoCamera->PostProcessBlendWeight = 1;
}

void ARFPreviewScene::AddBox(UInstancedStaticMeshComponent* Component, const FVector& Center, const FVector& Size)
{
    Component->AddInstance(FTransform(FQuat::Identity, Center, Size / 100));
}

FTransform ARFPreviewScene::SegmentTransform(const FVector& Start, const FVector& End, float Width)
{
    const FVector Direction = End - Start;
    const FQuat Rotation = Direction.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromZ(Direction).ToQuat();
    return FTransform(Rotation, (Start + End) * .5, FVector(Width / 100, Width / 100, Direction.Length() / 100));
}

void ARFPreviewScene::AddSegment(UInstancedStaticMeshComponent* Component, const FVector& Start, const FVector& End, float Width)
{
    if (!(End - Start).IsNearlyZero()) Component->AddInstance(SegmentTransform(Start, End, Width));
}

void ARFPreviewScene::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    BuildRoom();
    Recalculate();
    UpdateCamera();
}

void ARFPreviewScene::BuildRoom()
{
    auto Material = [](const TCHAR* Name)
    {
        return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/RFDemo/Materials/%s.%s"), Name, Name));
    };
    Walls->SetMaterial(0, Material(TEXT("M_Wall")));
    Floor->SetMaterial(0, Material(TEXT("M_Floor")));
    Furniture->SetMaterial(0, Material(TEXT("M_Charcoal")));
    Worktops->SetMaterial(0, Material(TEXT("M_Worktop")));
    AntennaBodies->SetMaterial(0, Material(TEXT("M_Antenna")));
    AntennaStands->SetMaterial(0, Material(TEXT("M_Charcoal")));
    InitializePathMaterials();
    Door->SetMaterial(0, Material(TEXT("M_Door")));
    Glass->SetMaterial(0, Material(TEXT("M_Glass")));

    for (auto* Component : { Walls.Get(), Floor.Get(), Furniture.Get(), Worktops.Get(), Glass.Get() })
    {
        Component->ClearInstances();
    }
    AddBox(Floor, FVector(500, 300, -18), FVector(1120, 720, 32));
    AddBox(Walls, FVector(-6, 300, 130), FVector(12, 600, 260));
    AddBox(Walls, FVector(500, 606, 130), FVector(1024, 12, 260));
    AddBox(Walls, FVector(500, -6, 16), FVector(1024, 12, 32));
    AddBox(Walls, FVector(1006, 300, 16), FVector(12, 600, 32));

    for (float Y : { 0.f, 200.f, 320.f, 600.f })
    {
        AddBox(Worktops, FVector(780, Y, 126), FVector(7, 7, 252));
    }
    AddBox(Worktops, FVector(780, 300, 252), FVector(7, 607, 7));
    AddBox(Glass, FVector(780, 100, 125), FVector(2, 194, 244));
    AddBox(Glass, FVector(780, 460, 125), FVector(2, 274, 244));

    AddBox(Worktops, FVector(260, 550, 91), FVector(390, 80, 7));
    for (float X : { 85.f, 435.f })
    {
        AddBox(Furniture, FVector(X, 550, 44), FVector(18, 58, 88));
    }
    for (float X : { 135.f, 255.f, 375.f })
    {
        AddBox(Furniture, FVector(X, 559, 111), FVector(68, 42, 34));
        AddBox(Worktops, FVector(X, 537, 112), FVector(51, 2, 21));
    }
    for (float X : { 555.f, 625.f, 695.f })
    {
        AddBox(Furniture, FVector(X, 548, 112), FVector(63, 72, 224));
        for (float Z : { 39.f, 76.f, 113.f, 150.f, 187.f })
        {
            AddBox(Worktops, FVector(X, 510, Z), FVector(52, 2, 2));
        }
    }
    UpdateDoor();
}

void ARFPreviewScene::UpdateDoor()
{
    const FVector Hinge(780, 200, 110);
    const FRotator Rotation(0, bDoorOpen ? -90 : 0, 0);
    Door->SetRelativeLocation(Hinge + Rotation.RotateVector(FVector(0, 60, 0)));
    Door->SetRelativeRotation(Rotation);
    Door->SetRelativeScale3D(FVector(.06, 1.2, 2.2));
}

void ARFPreviewScene::AddAntennaVisual(const FVector& PhaseCenter, const FRFAntennaAim& Aim)
{
    const float VisualScale = bIsReconstructedScene ? 3.f : 1.f;
    const float GroundZ = bIsReconstructedScene ? PhaseCenter.Z - 150 : 0;
    const FVector WorldDirection = RFBackendProtocol::ToUeCentimeters(Aim.ToEnuDirection());
    const FVector LocalDirection = GetActorTransform().InverseTransformVectorNoScale(WorldDirection);
    AntennaBodies->AddInstance(FTransform(LocalDirection.Rotation(), PhaseCenter, FVector(8, 13, 27) * VisualScale * .01));
    const FVector PoleTop(PhaseCenter.X, PhaseCenter.Y, PhaseCenter.Z - 15 * VisualScale);
    const FVector PoleBottom(PhaseCenter.X, PhaseCenter.Y, GroundZ + 31);
    AddSegment(AntennaStands, PoleBottom, PoleTop, 3 * VisualScale);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const float Angle = Index * 2 * PI / 3;
        const FVector Foot = FVector(PhaseCenter.X, PhaseCenter.Y, GroundZ + 4)
            + FVector(FMath::Cos(Angle) * 27 * VisualScale, FMath::Sin(Angle) * 27 * VisualScale, 0);
        AddSegment(AntennaStands, PoleBottom, Foot, 2.5f);
    }
}

void ARFPreviewScene::BuildAntennas()
{
    AntennaBodies->ClearInstances();
    AntennaStands->ClearInstances();
    if (Antennas.IsEmpty()) { AddAntennaVisual(Transmitter, {}); AddAntennaVisual(Receiver, {}); }
    else
    {
        for (const auto& Antenna : Antennas)
        {
            const auto* Actor = CarrierActors.Find(Antenna.Id);
            if (Actor && IsValid(Actor->Get())) continue;
            AddAntennaVisual(GetActorTransform().InverseTransformPosition(GetAntennaWorld(Antenna)),
                GetEffectiveAim(Antenna, Antenna.Aim, Antenna.HeadingDegrees));
        }
    }
}

float ARFPreviewScene::SegmentLoss(const FVector& Start, const FVector& End) const
{
    float Loss = 0;
    if ((Start.X - 780) * (End.X - 780) < 0)
    {
        const double Fraction = (780 - Start.X) / (End.X - Start.X);
        const FVector Crossing = FMath::Lerp(Start, End, Fraction);
        const bool bDoorway = Crossing.Y >= 200 && Crossing.Y <= 320;
        Loss += bDoorway ? (bDoorOpen ? 0.f : 16.f) : 7.f;
    }
    if (FMath::LineBoxIntersection(MetalRack, Start, End, End - Start)) Loss += 18.f;
    return Loss;
}

float ARFPreviewScene::PathPower(const TArray<FVector>& Points, float ReflectionLossDb) const
{
    const double DistanceM = FMath::Max(.25, PathLength(Points) * .01);
    const double WavelengthM = 299792458.0 / (FMath::Max(.1f, FrequencyGhz) * 1e9);
    const auto* Tx = Antennas.FindByPredicate([this](const auto& Device) { return Device.Id == SelectedTransmitterId; });
    const float SourcePower = Tx && Tx->bOverridePower ? Tx->PowerDbm : TransmitPowerDbm;
    float Power = SourcePower - 20 * FMath::LogX(10., 4 * PI * DistanceM / WavelengthM) - ReflectionLossDb;
    for (int32 Index = 1; Index < Points.Num(); ++Index)
    {
        Power -= SegmentLoss(Points[Index - 1], Points[Index]);
    }
    return Power;
}

float ARFPreviewScene::PowerAt(const FVector& Point) const
{
    const FVector NearBounce = ReflectionPoint(Transmitter, Point, 0);
    const FVector FarBounce = ReflectionPoint(Transmitter, Point, 600);
    const float Direct = PathPower({ Transmitter, Point }, 0);
    const float Near = PathPower({ Transmitter, NearBounce, Point }, 6);
    const float Far = PathPower({ Transmitter, FarBounce, Point }, 6);
    const double MilliWatts = FMath::Pow(10., Direct / 10.) + FMath::Pow(10., Near / 10.) + FMath::Pow(10., Far / 10.);
    return 10 * FMath::LogX(10., MilliWatts);
}

void ARFPreviewScene::UpdatePaths()
{
    Paths.Reset();
    ClearPathDisplay();

    const auto* Tx = Antennas.FindByPredicate([this](const auto& Device) { return Device.Id == SelectedTransmitterId; });
    const float SourcePower = Tx && Tx->bOverridePower ? Tx->PowerDbm : TransmitPowerDbm;
    auto Path = [this, SourcePower](const TCHAR* Label, const TArray<FVector>& Points, float ReflectionLoss)
    {
        FRFPreviewPath& Item = Paths.AddDefaulted_GetRef();
        Item.Label = Label;
        Item.Points = Points;
        Item.PowerDbm = PathPower(Points, ReflectionLoss);
        const double DistanceMeters = PathLength(Points) * .01;
        Item.DelayNs = DistanceMeters / 299792458.0 * 1e9;
        FRFPropagationPath& Detail = LocalPathDetails.AddDefaulted_GetRef();
        Detail.Id = FString::Printf(TEXT("path_%d"), LocalPathDetails.Num() - 1);
        Detail.TransmitterId = SelectedTransmitterId;
        Detail.ReceiverId = SelectedReceiverId;
        Detail.FirstSegment = RenderedPathSegments.Num();
        Detail.SegmentCount = Points.Num() - 1;
        Detail.DistanceMeters = DistanceMeters;
        Detail.DelayNs = Item.DelayNs;
        Detail.PathLossDb = SourcePower - Item.PowerDbm;
        Detail.ReceivedPowerDbm = Item.PowerDbm;
        const auto Type = ReflectionLoss > 0 ? ERFPathDisplayType::SpecularReflection : ERFPathDisplayType::Direct;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            AddDisplaySegment(Type, Points[Index - 1], Points[Index], Index > 1, FRFPathDisplay::SignalLevel(Item.PowerDbm));
        }
    };

    Path(TEXT("Direct / transmission"), { Transmitter, Receiver }, 0);
    Path(TEXT("Front-wall reflection"), { Transmitter, ReflectionPoint(Transmitter, Receiver, 0), Receiver }, 6);
    Path(TEXT("Rear-wall reflection"), { Transmitter, ReflectionPoint(Transmitter, Receiver, 600), Receiver }, 6);
    ApplyPathVisibility();
    ReceivedPowerDbm = PowerAt(Receiver);
}

FLinearColor ARFPreviewScene::CoverageColor(float PowerDbm, float MinimumDbm, float MaximumDbm)
{
    const FLinearColor Stops[] = {
        FLinearColor(.16f, .02f, .32f), FLinearColor(.12f, .24f, .65f),
        FLinearColor(.01f, .63f, .65f), FLinearColor(.29f, .83f, .32f),
        FLinearColor(1.f, .88f, .08f)
    };
    const float Position = FMath::Clamp((PowerDbm - MinimumDbm) / FMath::Max(1.f, MaximumDbm - MinimumDbm), 0.f, 1.f) * 4;
    const int32 Index = FMath::Min(3, FMath::FloorToInt(Position));
    return FMath::Lerp(Stops[Index], Stops[Index + 1], Position - Index);
}

bool ARFPreviewScene::IsReceiverAllowed(const FVector& Point) const
{
    if (bMobilityValidationTerrain) return Point.X >= 5. && Point.X <= 2320. && Point.Y >= 15. && Point.Y <= 1070.;
    if (bIsReconstructedScene && SceneProfiles.IsValidIndex(ActiveProfileIndex))
    {
        const auto& Profile = SceneProfiles[ActiveProfileIndex];
        return Point.X >= Profile.BoundsMin.X && Point.X <= Profile.BoundsMax.X
            && Point.Y >= Profile.BoundsMin.Y && Point.Y <= Profile.BoundsMax.Y;
    }
    return Point.X > 20 && Point.X < 980 && Point.Y > 20 && Point.Y < 580
        && !MetalRack.IsInsideXY(Point) && !(Point.X < 470 && Point.Y > 505);
}

void ARFPreviewScene::UpdateCoverage()
{
    FVector Projection = GetActorTransform().TransformPosition(FVector(500, 300, 0));
    Projection.Z = GetFloorSurfaceWorldZ() + CoverageSurfaceOffsetCm;
    CoveragePlane->SetWorldLocation(Projection);
    CoveragePlane->SetRelativeRotation(FRotator::ZeroRotator);
    CoveragePlane->SetRelativeScale3D(FVector(10, 6, 1));
    CoverageValues.SetNumUninitialized(GridWidth * GridHeight);
    TArray<FColor> Pixels;
    Pixels.SetNumUninitialized(GridWidth * GridHeight);
    for (int32 Y = 0; Y < GridHeight; ++Y)
    {
        for (int32 X = 0; X < GridWidth; ++X)
        {
            const FVector Point((X + .5) * 10, (Y + .5) * 10, Receiver.Z);
            const int32 Index = Y * GridWidth + X;
            const float Power = PowerAt(Point);
            CoverageValues[Index] = Power;
            Pixels[Index] = CoverageColor(Power, CoverageMinDbm, CoverageMaxDbm).ToFColorSRGB();
            Pixels[Index].A = IsReceiverAllowed(Point) ? 218 : 0;
        }
    }
    UploadCoverage(Pixels, GridWidth, GridHeight);
    if (CoverageMaterial)
    {
        CoverageMaterial->SetVectorParameterValue(TEXT("GridOrigin"), FLinearColor(GetActorLocation()));
        CoverageMaterial->SetVectorParameterValue(TEXT("GridU"), FLinearColor(GetActorForwardVector() / (1000 * GetActorScale3D().X)));
        CoverageMaterial->SetVectorParameterValue(TEXT("GridV"), FLinearColor(GetActorRightVector() / (600 * GetActorScale3D().Y)));
    }
    UpdateCoverageVisibility();
}

void ARFPreviewScene::UploadCoverage(const TArray<FColor>& Pixels, int32 Width, int32 Height)
{
    if (Pixels.Num() != Width * Height || Width < 1 || Height < 1) return;
    CoverageWidth = Width;
    CoverageHeight = Height;
    if (!CoverageTexture || CoverageTexture->GetSizeX() != Width || CoverageTexture->GetSizeY() != Height)
    {
        CoverageTexture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
        CoverageTexture->SRGB = true;
        // Nearest filtering keeps unsampled zero-gain cells visible as empty,
        // rather than inventing coverage through visual interpolation.
        CoverageTexture->Filter = bUseBackend && HasActorBegunPlay() ? TF_Nearest : TF_Bilinear;
        CoverageTexture->AddressX = TA_Clamp;
        CoverageTexture->AddressY = TA_Clamp;
        CoverageTexture->NeverStream = true;
    }
    if (!CoverageMaterial)
    {
        auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RFDemo/Materials/M_Coverage.M_Coverage"));
        if (Parent) CoverageMaterial = UMaterialInstanceDynamic::Create(Parent, this);
    }
    CoverageTexture->Filter = bUseBackend && HasActorBegunPlay() ? TF_Nearest : TF_Bilinear;
    auto& Mip = CoverageTexture->GetPlatformData()->Mips[0];
    void* Destination = Mip.BulkData.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Destination, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
    Mip.BulkData.Unlock();
    CoverageTexture->UpdateResource();
    if (CoverageMaterial)
    {
        CoverageMaterial->SetTextureParameterValue(TEXT("Coverage"), CoverageTexture);
        CoveragePlane->SetMaterial(0, CoverageMaterial);
    }
}

void ARFPreviewScene::Recalculate()
{
    if (bSceneSwitchPending) return;
    SyncLegacyAntennaPositions();
    BuildAntennas();
    UpdateDoor();
    if (bUseBackend && HasActorBegunPlay())
    {
        UpdateComputationLayers();
        FRFBackendSettings Settings;
        Settings.TransmitterMeters = RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Transmitter));
        Settings.ReceiverMeters = RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Receiver));
        Settings.FrequencyHz = FrequencyGhz * 1e9;
        Settings.PowerDbm = TransmitPowerDbm;
        Settings.UseDeviceList=!Antennas.IsEmpty();
        for (const auto& Antenna : Antennas)
        {
            const double Power = Antenna.bTransmitter ? (Antenna.bOverridePower ? Antenna.PowerDbm : TransmitPowerDbm) : 0;
            Settings.Devices.Add({Antenna.Id, Antenna.bTransmitter,
                RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Antenna.Position)), Power, Antenna.Array, GetEffectiveAim(Antenna, Antenna.Aim, Antenna.BodyAttitude.IsNormalized()
                    ? Antenna.BodyAttitude : FRotator(0, Antenna.HeadingDegrees, 0).Quaternion()), Antenna.bJammer});
        }
        Backend->SetDesired(Settings);
        Backend->SetDisplayLink(SelectedTransmitterId,SelectedReceiverId);
        return;
    }
    UpdatePaths();
    UpdateCoverage();
    bHasReceivedPower = true;
}

void ARFPreviewScene::MoveReceiver(const FVector& LocalPosition)
{
    const auto* Antenna = FindAntenna(SelectedReceiverId);
    if ((Antenna && Antenna->Carrier != ERFCarrierKind::Fixed) || !IsReceiverAllowed(LocalPosition)) return;
    const FVector Position(LocalPosition.X, LocalPosition.Y, bIsReconstructedScene ? LocalPosition.Z : Receiver.Z);
    if (Receiver.Equals(Position, 2)) return;
    Receiver = Position;
    Recalculate();
}

void ARFPreviewScene::MoveTransmitter(const FVector& LocalPosition)
{
    const auto* Antenna = FindAntenna(SelectedTransmitterId);
    if ((Antenna && Antenna->Carrier != ERFCarrierKind::Fixed) || !IsReceiverAllowed(LocalPosition)) return;
    const FVector Position(LocalPosition.X, LocalPosition.Y, bIsReconstructedScene ? LocalPosition.Z : Transmitter.Z);
    if (Transmitter.Equals(Position, 2)) return;
    Transmitter = Position;
    Recalculate();
}

void ARFPreviewScene::ToggleDoor()
{
    if (bIsReconstructedScene) { BackendNotice = TEXT("此重建场景没有可独立移动的门"); return; }
    if (bUseBackend && HasActorBegunPlay())
    {
        BackendNotice = TEXT("后端场景的门保持打开，物体更新接口待接入");
        return;
    }
    bDoorOpen = !bDoorOpen;
    Recalculate();
}
void ARFPreviewScene::ToggleCoverage()
{
    if (bSceneSwitchPending) return;
    bShowCoverage = !bShowCoverage;
    if (bShowCoverage && bMobilityViewActive && bMobilityDriving && IsMobileTransmitter()) CommitMobilityPose();
    UpdateComputationLayers();
}

void ARFPreviewScene::TogglePaths()
{
    if (bSceneSwitchPending) return;
    bShowPaths = !bShowPaths;
    if (!bShowPaths) StopPathPulse();
    else bPausedMobilityRequestSent = false;
    UpdateComputationLayers();
    if (bMobilityViewActive) RenderMobilityFrame();
    else ApplyPathVisibility();
}


void ARFPreviewScene::ConnectBackend()
{
    if (bSceneSwitchPending) return;
    if (!bUseBackend) { ToggleBackendMode(); return; }
    BackendNotice.Empty();
    Recalculate();
    Backend->Connect();
}

void ARFPreviewScene::ToggleBackendMode()
{
    if (bIsReconstructedScene || bSceneSwitchPending)
    {
        BackendNotice = TEXT("本地演示模型仅支持办公室场景");
        return;
    }
    bUseBackend = !bUseBackend;
    BackendNotice.Empty();
    if (bUseBackend)
    {
        bDoorOpen = true;
        Paths.Reset();
        ClearPathDisplay();
        CoveragePlane->SetVisibility(false);
        bHasReceivedPower = false;
        Recalculate();
        Backend->Connect();
    }
    else
    {
        Backend->Disconnect();
        Recalculate();
    }
}

void ARFPreviewScene::ComputeBackendCoverage(bool Refine)
{
    if (bSceneSwitchPending) return;
    if (!bUseBackend) { UpdateCoverage(); return; }
    UpdateComputationLayers();
    Backend->RequestCoverage(Refine);
}

void ARFPreviewScene::ApplyBackendPaths()
{
    if (!bUseBackend) return;
    Paths.Reset();
    ClearPathDisplay();
    const FVector TxMeters = RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Transmitter));
    const FVector RxMeters = RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Receiver));
    const auto& Result = Backend->PathResult;
    TArray<float> SignalLevels;
    SignalLevels.Init(FRFPathDisplay::SignalLevel({}), Result.Segments.Num());
    for (const auto& Path : Result.Paths)
    {
        if (!Path.HasSegments(Result.Segments.Num())) continue;
        const float Level = FRFPathDisplay::SignalLevel(Path.ReceivedPowerDbm);
        for (int32 Offset = 0; Offset < Path.SegmentCount; ++Offset)
            SignalLevels[Path.FirstSegment + Offset] = Level;
    }
    for (int32 Index = 0; Index < Result.Segments.Num(); ++Index)
    {
        const auto& Segment = Result.Segments[Index];
        const FVector Start = GetActorTransform().InverseTransformPosition(RFBackendProtocol::ToUeCentimeters(Segment.StartMeters));
        const FVector End = GetActorTransform().InverseTransformPosition(RFBackendProtocol::ToUeCentimeters(Segment.EndMeters));
        auto Type = FRFPathDisplay::Classify(Segment, TxMeters, RxMeters);
        if (Segment.Interaction==0 && !Antennas.IsEmpty())
        {
            bool FromTx=false,ToRx=false;
            for (const auto& Antenna : Antennas)
            {
                const FVector Point=RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(Antenna.Position));
                FromTx|=Antenna.bTransmitter && Segment.StartMeters.Equals(Point,.001);
                ToRx|=!Antenna.bTransmitter && Segment.EndMeters.Equals(Point,.001);
            }
            Type=FromTx && ToRx ? ERFPathDisplayType::Direct : ERFPathDisplayType::Initial;
        }
        AddDisplaySegment(Type, Start, End, Segment.Interaction != 0, SignalLevels[Index]);
    }
    ReceivedPowerDbm = Backend->PathResult.SumPowerDbm;
    bHasReceivedPower = Backend->PathResult.HasChannel;
    ApplyPathVisibility();
    UE_LOG(LogTemp, Display, TEXT("RF_BACKEND_PATHS revision=%d segments=%d power=%.3f"), Backend->Revision,
        Backend->PathResult.Segments.Num(), ReceivedPowerDbm);
}

void ARFPreviewScene::ApplyBackendCoverage()
{
    if (!bUseBackend) return;
    const auto& Map = Backend->CoverageResult;
    if (Map.Width <= 0 || Map.Height <= 0 || Map.PowerDbm.Num() != Map.Width * Map.Height) return;
    CoverageValues = Map.PowerDbm;
    const bool WeakOnly = bWeakCoverageOnly && !bMobilityViewActive;
    TArray<uint8> Cells;
    if (WeakOnly) Cells.SetNumZeroed(Map.PowerDbm.Num());
    const int32 Scale = !WeakOnly ? 1 : FMath::Clamp(FMath::FloorToInt(FMath::Sqrt(1048576.0 / Map.PowerDbm.Num())), 1,
        FMath::Max(1, FMath::Min(6, 2048 / FMath::Max(Map.Width, Map.Height))));
    TArray<FColor> Pixels;
    Pixels.SetNumZeroed(Map.PowerDbm.Num() * Scale * Scale);
    const float Threshold = Backend->GetCoverageSettings().ThresholdDbm;
    const float ColorMin = Map.bSinr ? -20.f : CoverageMinDbm;
    const float ColorMax = Map.bSinr ? 30.f : CoverageMaxDbm;
    for (int32 Y = 0; Y < Map.Height; ++Y)
        for (int32 X = 0; X < Map.Width; ++X)
        {
            const int32 Index = Y * Map.Width + X;
            const FVector Local = GetActorTransform().InverseTransformPosition(RFBackendProtocol::ToUeCentimeters(Map.CellCenter(X, Y)));
            if (!IsReceiverAllowed(Local)) continue;
            const bool Estimated = Map.PathGains[Index] > 0;
            if (WeakOnly) Cells[Index] = !Estimated ? 1 : Map.PowerDbm[Index] < Threshold ? 2 : 0;
            else if (Estimated)
            {
                Pixels[Index] = CoverageColor(Map.PowerDbm[Index], ColorMin, ColorMax).ToFColorSRGB();
                Pixels[Index].A = bMobilityViewActive ? 112 : 218;
            }
        }
    if (WeakOnly)
    {
        const auto Weak = [&Cells, &Map](int32 X, int32 Y)
        {
            return X >= 0 && X < Map.Width && Y >= 0 && Y < Map.Height && Cells[Y * Map.Width + X] == 2;
        };
        for (int32 Y = 0; Y < Map.Height; ++Y)
            for (int32 X = 0; X < Map.Width; ++X)
            {
                const int32 Index = Y * Map.Width + X;
                if (!Cells[Index]) continue;
                FColor Fill = CoverageColor(Map.PowerDbm[Index], ColorMin, ColorMax).ToFColorSRGB();
                Fill.A = 190;
                for (int32 Dy = 0; Dy < Scale; ++Dy)
                    for (int32 Dx = 0; Dx < Scale; ++Dx)
                    {
                        FColor Color = Fill;
                        if (Cells[Index] == 1)
                            Color = (X * Scale + Y * Scale + Dx + Dy) % 5 <= 1 ? FColor(137, 151, 169, 111) : FColor(78, 93, 113, 45);
                        else if ((Dx == 0 && !Weak(X - 1, Y)) || (Dx + 1 == Scale && !Weak(X + 1, Y))
                            || (Dy == 0 && !Weak(X, Y - 1)) || (Dy + 1 == Scale && !Weak(X, Y + 1)))
                            Color = FColor(245, 186, 127, 245);
                        Pixels[(Y * Scale + Dy) * (Map.Width * Scale) + X * Scale + Dx] = Color;
                    }
            }
    }
    UploadCoverage(Pixels, Map.Width * Scale, Map.Height * Scale);
    FVector Center = RFBackendProtocol::ToUeCentimeters(Map.CenterMeters);
    const FVector U = RFBackendProtocol::ToUeCentimeters(Map.HalfAxisUMeters);
    const FVector V = RFBackendProtocol::ToUeCentimeters(Map.HalfAxisVMeters);
    // Project horizontal measurement maps onto the floor for inspection. The
    // original measurement height remains in the raw data and HUD.
    if (!IsCoverageAtMeasurementHeight() && FMath::Abs(U.Z) < .01 && FMath::Abs(V.Z) < .01)
        Center.Z = GetFloorSurfaceWorldZ() + CoverageSurfaceOffsetCm;
    CoveragePlane->SetWorldLocation(Center);
    CoveragePlane->SetWorldRotation(FRotationMatrix::MakeFromXY(U, V).Rotator());
    CoveragePlane->SetWorldScale3D(FVector(2 * U.Length() / 100, 2 * V.Length() / 100, 1));
    if (CoverageMaterial)
    {
        CoverageMaterial->SetVectorParameterValue(TEXT("GridOrigin"), FLinearColor(Center - U - V));
        CoverageMaterial->SetVectorParameterValue(TEXT("GridU"), FLinearColor(U / (2 * U.SizeSquared())));
        CoverageMaterial->SetVectorParameterValue(TEXT("GridV"), FLinearColor(V / (2 * V.SizeSquared())));
    }
    bCoverageTextureForMobility = bMobilityViewActive;
    UpdateCoverageVisibility();
    UE_LOG(LogTemp, Display, TEXT("RF_BACKEND_COVERAGE revision=%d grid=%dx%d samples=%lld"), Map.Revision,
        Map.Width, Map.Height, Map.SamplesPerTransmitter);
}

float ARFPreviewScene::GetFloorSurfaceWorldZ() const
{
    FTransform Instance;
    if (Cube && Floor->GetInstanceTransform(0, Instance, true))
        return Cube->GetBoundingBox().TransformBy(Instance.ToMatrixWithScale()).Max.Z;
    return GetActorLocation().Z;
}

bool ARFPreviewScene::QueryCoverage(const FVector& LocalPosition, float& Dbm) const
{
    if (!bUseBackend || !Backend->CoverageIsCurrent()) return false;
    const auto& Map = Backend->CoverageResult;
    const FVector Point = RFBackendProtocol::ToBackendMeters(GetActorTransform().TransformPosition(LocalPosition));
    const int32 Index = FindCoverageCell(Point);
    if (!Map.PathGains.IsValidIndex(Index) || Map.PathGains[Index] <= 0) return false;
    Dbm = Map.PowerDbm[Index];
    return true;
}

void ARFPreviewScene::ResetDemo()
{
    BackendNotice.Empty();
    const auto* Profile = SceneProfiles.IsValidIndex(ActiveProfileIndex) ? &SceneProfiles[ActiveProfileIndex] : nullptr;
    Transmitter = Profile ? Profile->DefaultTx : DefaultTx;
    Receiver = Profile ? Profile->DefaultRx : DefaultRx;
    FrequencyGhz = 3.5f;
    TransmitPowerDbm = 20;
    bDoorOpen = true;
    if (!HasActorBegunPlay())
    {
        bShowCoverage = Profile ? Profile->ShowCoverageOnReset : true;
        bShowPaths = true;
    }
    EnabledPathTypes = FRFPathDisplay::AllTypes;
    bEditingTransmitter = false;
    CameraYaw = Profile ? Profile->CameraYaw : -130;
    CameraElevation = Profile ? Profile->CameraElevation : 52;
    CameraDistance = Profile ? Profile->CameraDistance : 1900;
    CoverageMinDbm = bIsReconstructedScene ? -120 : -90;
    CoverageMaxDbm = bIsReconstructedScene ? -35 : -25;
    bTopView = false;
    bFreeCamera = false;
    FlySpeedMultiplier = 1;
    ResetSceneCarriers();
    InitializeSceneAntennas();
    SpawnSavedCarriers();
    Recalculate();
    ApplyPathVisibility();
    UpdateCamera();
}

void ARFPreviewScene::UpdateCamera()
{
    const FVector Focus = SceneProfiles.IsValidIndex(ActiveProfileIndex) ? SceneProfiles[ActiveProfileIndex].CameraFocus : FVector(565, 205, 65);
    const double Elevation = FMath::DegreesToRadians(bTopView ? 89.f : CameraElevation);
    const double Yaw = FMath::DegreesToRadians(CameraYaw);
    const FVector Offset(FMath::Cos(Elevation) * FMath::Cos(Yaw),
        FMath::Cos(Elevation) * FMath::Sin(Yaw), FMath::Sin(Elevation));
    DemoCamera->SetRelativeLocation(Focus + Offset * CameraDistance);
    DemoCamera->SetRelativeRotation((Focus - DemoCamera->GetRelativeLocation()).Rotation());
}

void ARFPreviewScene::OrbitCamera(float DeltaYaw, float DeltaElevation)
{
    bTopView = false;
    CameraYaw += DeltaYaw;
    CameraElevation = FMath::Clamp(CameraElevation + DeltaElevation, 25.f, 82.f);
    UpdateCamera();
}

void ARFPreviewScene::ZoomCamera(float Amount)
{
    if (bFreeCamera)
    {
        FreeCameraPosition -= FreeCameraRotation.Vector() * Amount;
        DemoCamera->SetRelativeLocation(FreeCameraPosition);
        return;
    }
    const auto* Profile = SceneProfiles.IsValidIndex(ActiveProfileIndex) ? &SceneProfiles[ActiveProfileIndex] : nullptr;
    CameraDistance = FMath::Clamp(CameraDistance + Amount, Profile ? Profile->CameraMinimum : 1000.f, Profile ? Profile->CameraMaximum : 2600.f);
    UpdateCamera();
}

void ARFPreviewScene::ToggleCamera()
{
    bTopView = !bTopView;
    bFreeCamera = false;
    UpdateCamera();
}


void ARFPreviewScene::BeginPlay()
{
    Super::BeginPlay();
    Px4Bridge = NewObject<URFPx4Bridge>(this);
    Px4Bridge->Start();
    bShowCoverage = false;
    bShowPaths = true;
    DefaultCoverageSamples = Backend->CoverageSamples;
    InitializePathMaterials();
    if (FParse::Param(FCommandLine::Get(), TEXT("RFDemoVerify")) || FParse::Param(FCommandLine::Get(), TEXT("RFDemoOffline"))) bUseBackend = false;
    if (bMobilityValidationTerrain) bUseBackend = false;
    Backend->OnPathsUpdated.AddDynamic(this, &ARFPreviewScene::ApplyBackendPaths);
    Backend->OnCoverageUpdated.AddDynamic(this, &ARFPreviewScene::ApplyBackendCoverage);
    LoadSceneCatalog();
    if (FParse::Param(FCommandLine::Get(), TEXT("RFCarrierOutdoorVerify"))) SelectScene(TEXT("reconstructed"));
    else SelectScene(SceneProfiles[0].Key);
    if (FParse::Param(FCommandLine::Get(), TEXT("RFDemoVerify"))) VerifyDemo();
    if (FParse::Param(FCommandLine::Get(), TEXT("RFDemoCapture"))) CaptureCountdown = 8;
    if (bMobilityValidationTerrain && FParse::Param(FCommandLine::Get(), TEXT("RFCarrierVerify")))
        GetWorldTimerManager().SetTimerForNextTick(this, &ARFPreviewScene::VerifyCarrierMotion);
}

void ARFPreviewScene::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdatePx4ManualControl(DeltaSeconds);
    if (bAntennaLayoutDirty)
    {
        AntennaSaveCountdown-=DeltaSeconds;
        if (AntennaSaveCountdown<=0) SaveAntennaLayout();
    }
    if (bUseBackend)
    {
        UpdateComputationLayers();
        ApplyPathVisibility();
    }
    UpdatePathPulse(DeltaSeconds);
    UpdateMobility(DeltaSeconds);
    if (CaptureCountdown > 0)
    {
        CaptureCountdown -= DeltaSeconds;
        if (CaptureCountdown <= 0)
        {
            const FString Path = FPaths::ProjectSavedDir() / TEXT("RFDemo/Preview.png");
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
            FScreenshotRequest::RequestScreenshot(Path, true, false);
            UE_LOG(LogTemp, Display, TEXT("RFDEMO_CAPTURE %s"), *Path);
        }
    }
}

void ARFPreviewScene::ExportSample()
{
    if (bSceneSwitchPending) { BackendNotice = TEXT("请等待所选场景加载完成"); return; }
    if (bUseBackend) { Backend->ExportResults(); return; }
    const FString OutputDirectory = FPaths::ProjectSavedDir() / TEXT("RFDemo");
    IFileManager::Get().MakeDirectory(*OutputDirectory, true);
    FString Rows = TEXT("x_m,y_m,z_m,rss_dbm,valid\n");
    for (int32 Y = 0; Y < GridHeight; ++Y)
    {
        for (int32 X = 0; X < GridWidth; ++X)
        {
            const FVector Point((X + .5) * 10, (Y + .5) * 10, Receiver.Z);
            Rows += FString::Printf(TEXT("%.3f,%.3f,%.3f,%.4f,%d\n"), Point.X * .01, Point.Y * .01,
                Receiver.Z * .01, CoverageValues[Y * GridWidth + X], IsReceiverAllowed(Point) ? 1 : 0);
        }
    }
    FFileHelper::SaveStringToFile(Rows, *(OutputDirectory / TEXT("coverage.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    auto Root = MakeShared<FJsonObject>();
    Root->SetStringField(TEXT("source"), TEXT("teaching_demo_fspl_fixed_losses"));
    Root->SetStringField(TEXT("coordinate_frame"), TEXT("ue_demo_local_xyz_m"));
    Root->SetNumberField(TEXT("frequency_hz"), FrequencyGhz * 1e9);
    Root->SetNumberField(TEXT("tx_power_dbm"), TransmitPowerDbm);
    Root->SetNumberField(TEXT("receiver_height_m"), Receiver.Z * .01);
    Root->SetBoolField(TEXT("door_open"), bDoorOpen);
    Root->SetNumberField(TEXT("rx_rss_dbm"), ReceivedPowerDbm);
    TArray<TSharedPtr<FJsonValue>> Items;
    for (const auto& Path : Paths)
    {
        auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("label"), Path.Label);
        Item->SetNumberField(TEXT("power_dbm"), Path.PowerDbm);
        Item->SetNumberField(TEXT("delay_ns"), Path.DelayNs);
        TArray<TSharedPtr<FJsonValue>> Points;
        for (const auto& Point : Path.Points)
        {
            Points.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>> {
                MakeShared<FJsonValueNumber>(Point.X * .01), MakeShared<FJsonValueNumber>(Point.Y * .01),
                MakeShared<FJsonValueNumber>(Point.Z * .01) }));
        }
        Item->SetArrayField(TEXT("points_m"), Points);
        Items.Add(MakeShared<FJsonValueObject>(Item));
    }
    Root->SetArrayField(TEXT("paths"), Items);
    FString Json;
    FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
    FFileHelper::SaveStringToFile(Json, *(OutputDirectory / TEXT("sample.json")));
    UE_LOG(LogTemp, Display, TEXT("RFDEMO_EXPORT %s"), *OutputDirectory);
}

void ARFPreviewScene::VerifyDemo()
{
    const FVector OriginalRx = Receiver;
    const bool OriginalDoor = bDoorOpen;
    const float OriginalPower = TransmitPowerDbm;
    const float OriginalFrequency = FrequencyGhz;
    Transmitter = DefaultTx;
    Receiver = DefaultRx;
    bDoorOpen = true;
    FrequencyGhz = 3.5;
    TransmitPowerDbm = 20;
    Recalculate();
    const float OpenPower = ReceivedPowerDbm;
    const float DirectDelay = Paths[0].DelayNs;
    bDoorOpen = false;
    Recalculate();
    const float ClosedPower = ReceivedPowerDbm;
    TransmitPowerDbm += 10;
    const float TenDbStep = PowerAt(Receiver) - ReceivedPowerDbm;
    const bool bPassed = Paths.Num() == 3 && DirectDelay > 25 && DirectDelay < 26
        && OpenPower > ClosedPower + 3 && FMath::IsNearlyEqual(TenDbStep, 10.f, .001f)
        && CoverageValues.Num() == GridWidth * GridHeight
        && !IsReceiverAllowed(FVector(620, 550, 120));
    auto Result = MakeShared<FJsonObject>();
    Result->SetBoolField(TEXT("passed"), bPassed);
    Result->SetNumberField(TEXT("open_door_dbm"), OpenPower);
    Result->SetNumberField(TEXT("closed_door_dbm"), ClosedPower);
    Result->SetNumberField(TEXT("direct_delay_ns"), DirectDelay);
    Result->SetNumberField(TEXT("power_step_db"), TenDbStep);
    Result->SetNumberField(TEXT("coverage_cells"), CoverageValues.Num());
    FString Json;
    FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
    const FString Output = FPaths::ProjectSavedDir() / TEXT("RFDemo/Verification.json");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
    FFileHelper::SaveStringToFile(Json, *Output);
    ensureAlwaysMsgf(bPassed, TEXT("RF demo verification failed"));
    UE_LOG(LogTemp, Display, TEXT("RFDEMO_VERIFY %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"));
    Receiver = OriginalRx;
    bDoorOpen = OriginalDoor;
    TransmitPowerDbm = OriginalPower;
    FrequencyGhz = OriginalFrequency;
    Recalculate();
    ExportSample();
}
