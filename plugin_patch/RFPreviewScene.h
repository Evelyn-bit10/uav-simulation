#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RFBackendTypes.h"
#include "RFCarrierKind.h"
#include "RFCarrierMotion.h"
#include "RFPathDisplay.h"
#include "RFPhyBerTypes.h"
#include "RFResearchExportTypes.h"
#include "UObject/SoftObjectPath.h"
#include "RFPreviewScene.generated.h"

class FJsonValue;
struct FRFLinkKpiResult;

class UCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UFont;
class ARFPreviewController;
class ARFMobileRover;
class ARFHumanoidMovementBody;
class URFBackendClientComponent;
class URFPx4Bridge;
struct FStreamableHandle;

struct FRFMobilityPathInspection
{
    FRFMobilityPathSpan Span;
    TArray<FRFBackendSegment> Segments;
    int32 PathIndex = INDEX_NONE;
    int32 Revision = INDEX_NONE;
    int32 SampleIndex = INDEX_NONE;
    bool bDriving = false;
};

struct FRFPreviewSceneProfile
{
    FString Key, Label, BackendSceneId, BackendPackage, PackageRevision, AntennaLayoutKey;
    bool Reconstructed = false;
    bool ShowCoverageOnReset = true;
    FVector BoundsMin = FVector::ZeroVector, BoundsMax = FVector(1000,600,260);
    FVector DefaultTx = FVector(150,180,120), DefaultRx = FVector(910,270,120);
    FVector CameraFocus = FVector(565,205,65);
    float CameraDistance = 1900, CameraMinimum = 1000, CameraMaximum = 2600, ZoomStep = 90;
    float CameraYaw = -130, CameraElevation = 52;
    FVector CoverageCenter = FVector(5,-3,1.2);
    FVector2D CoverageSize = FVector2D(10,6);
    float CellSize = .25f, VisualScale = 1;
    TArray<FSoftObjectPath> MeshAssets;
    FString BackendEntrypoint;
};

USTRUCT(BlueprintType)
struct RFPREVIEW_API FRFPreviewAntenna
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") FString Id;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") bool bTransmitter = false;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") bool bJammer = false;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") FVector Position = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") FRFAntennaArrayConfig Array;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") FRFAntennaAim Aim;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") bool bOverridePower = false;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") float PowerDbm = 20;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") ERFCarrierKind Carrier = ERFCarrierKind::Fixed;
    UPROPERTY(BlueprintReadOnly, Category="RF Antennas") double HeadingDegrees = 0.;
    FQuat BodyAttitude = FQuat(0, 0, 0, 0);
    TArray<FVector> SavedRoute;
    TArray<double> SavedHeadings;
    FRFCarrierTrajectory SavedTrajectory;
    double SavedSpeedKmh = 5.;
};

USTRUCT(BlueprintType)
struct RFPREVIEW_API FRFPreviewPath
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="RF Demo") FString Label;
    UPROPERTY(BlueprintReadOnly, Category="RF Demo") TArray<FVector> Points;
    UPROPERTY(BlueprintReadOnly, Category="RF Demo") float PowerDbm = -100.f;
    UPROPERTY(BlueprintReadOnly, Category="RF Demo") float DelayNs = 0.f;
};

enum class ERFMobilityCameraView : uint8
{
    Overview,
    Onboard,
    Follow
};

UCLASS(Blueprintable)
class RFPREVIEW_API ARFPreviewScene : public AActor
{
    GENERATED_BODY()

public:
    ARFPreviewScene();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo", meta=(MakeEditWidget=true))
    FVector Transmitter = FVector(150, 180, 120);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo", meta=(MakeEditWidget=true))
    FVector Receiver = FVector(910, 270, 120);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo", meta=(ClampMin="0.1", ClampMax="100.0"))
    float FrequencyGhz = 3.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo", meta=(ClampMin="-20.0", ClampMax="60.0"))
    float TransmitPowerDbm = 20.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo") bool bDoorOpen = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo") bool bShowCoverage = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Demo") bool bShowPaths = true;
    UPROPERTY(EditAnywhere, Category="RF Mobility") FRFCarrierMotionLimits CarrierMotionLimits;
    UPROPERTY(EditAnywhere, Category="RF Mobility") bool bMobilityValidationTerrain = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Demo") TArray<FRFPreviewPath> Paths;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Demo") float ReceivedPowerDbm = -100.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Backend") bool bUseBackend = true;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Backend") TObjectPtr<URFBackendClientComponent> Backend;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Backend") bool bHasReceivedPower = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Backend") bool bEditingTransmitter = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Backend") FString BackendNotice;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Display") float CoverageMinDbm = -90;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Display") float CoverageMaxDbm = -25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RF Display", meta=(ClampMin="0.01", ClampMax="1")) float CoverageSurfaceOffsetCm = .1f;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="RF Display") int32 EnabledPathTypes = FRFPathDisplay::AllTypes;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Display") bool bPathFilterMenuOpen = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RF Scene") FString SceneCatalogFile = TEXT("RFScenes.json");
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RF Scene") FString AntennaLayoutFile = TEXT("RFDemo/AntennaLayouts.json");
    FString GetAntennaLayoutKey() const;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") FString ActiveSceneKey = TEXT("office");
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") FString ActiveSceneLabel = TEXT("办公室 / 实验室");
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") bool bIsReconstructedScene = false;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") bool bSceneSwitchPending = false;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") bool bSceneImportBusy = false;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") float SceneImportProgress = 0;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") FString SceneImportStatus;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Scene") FString SceneImportError;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Antennas") TArray<FRFPreviewAntenna> Antennas;
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Antennas") FString SelectedTransmitterId=TEXT("tx_001");
    UPROPERTY(Transient, BlueprintReadOnly, Category="RF Antennas") FString SelectedReceiverId=TEXT("rx_001");

    UFUNCTION(BlueprintCallable, Category="RF Demo") void Recalculate();
    UFUNCTION(BlueprintCallable, Category="RF Demo") void MoveReceiver(const FVector& LocalPosition);
    UFUNCTION(BlueprintCallable, Category="RF Demo") void MoveTransmitter(const FVector& LocalPosition);
    UFUNCTION(BlueprintCallable, Category="RF Demo") void ToggleDoor();
    UFUNCTION(BlueprintCallable, Category="RF Demo") void ToggleCoverage();
    UFUNCTION(BlueprintCallable, Category="RF Demo") void TogglePaths();
    UFUNCTION(BlueprintCallable, Category="RF Demo") void ResetDemo();
    UFUNCTION(BlueprintCallable, Category="RF Demo") void ExportSample();
    UFUNCTION(BlueprintCallable, Category="RF Backend") void ToggleBackendMode();
    UFUNCTION(BlueprintCallable, Category="RF Backend") void ConnectBackend();
    UFUNCTION(BlueprintCallable, Category="RF Backend") void ComputeBackendCoverage(bool Refine = false);
    UFUNCTION(BlueprintCallable, Category="RF Demo") void SelectAntenna();
    UFUNCTION(BlueprintCallable, Category="RF Antennas") FString CreateAntenna(bool bIsTx);
    UFUNCTION(BlueprintCallable, Category="RF Antennas") bool RemoveAntenna(const FString& Id);
    UFUNCTION(BlueprintCallable, Category="RF Antennas") bool SelectAntennaById(const FString& Id);
    UFUNCTION(BlueprintCallable, Category="RF Antennas") void SelectAntennaKind(bool bIsTx);
    UFUNCTION(BlueprintPure, Category="RF Antennas") int32 CountAntennas(bool bIsTx) const;
    UFUNCTION(BlueprintPure, Category="RF Antennas") TArray<FString> GetAntennaIds(bool bIsTx) const;
    UFUNCTION(BlueprintPure, Category="RF Antennas") FString GetAntennaLabel(const FString& Id) const;
    UFUNCTION(BlueprintPure, Category="RF Antennas") FString GetSelectedAntennaId() const {return bEditingTransmitter ? SelectedTransmitterId : SelectedReceiverId;}
    UFUNCTION(BlueprintPure, Category="RF Antennas") bool CanRemoveAntenna(const FString& Id) const;
    UFUNCTION(BlueprintCallable, Category="RF Antennas") void SaveAntennaLayout();
    UFUNCTION(BlueprintCallable, Category="RF Antennas") bool ConfigureAntenna(const FString& Id, const FVector& PositionMeters,
        float PowerDbm, const FRFAntennaArrayConfig& Array);
    UFUNCTION(BlueprintCallable, Category="RF Antennas") bool ConfigureAntennaPose(const FString& Id, const FVector& PositionMeters,
        float PowerDbm, const FRFAntennaArrayConfig& Array, const FRFAntennaAim& Aim);
    UFUNCTION(BlueprintCallable, Category="RF Coverage") bool ApplyCoverageSettings(const FRFCoverageSettings& Settings);
    FRFCoverageSettings DefaultCoverageSettings() const;
    float MinimumStudioCoverageCellMeters() const;
    FString FindAntennaAtScreen(ARFPreviewController* Controller,const FVector2D& Point) const;
    static const TCHAR* CarrierKindLabel(ERFCarrierKind Kind);
    FString GetObjectLabel(const FString& Id) const;
    const FRFPreviewAntenna* FindAntenna(const FString& Id) const;
    bool SetAntennaInterferenceRole(const FString& Id, bool bJammer);
    FVector GetAntennaWorld(const FRFPreviewAntenna& Antenna) const;
    double GetCarrierHeading(const FRFPreviewAntenna& Antenna) const;
    FRFAntennaAim GetEffectiveAim(const FRFPreviewAntenna& Antenna, const FRFAntennaAim& Aim, double Heading) const;
    FRFAntennaAim GetEffectiveAim(const FRFPreviewAntenna& Antenna, const FRFAntennaAim& Aim, const FQuat& Attitude) const;
    UFUNCTION(BlueprintCallable, Category="RF Scene") bool FindObjectPlacement(const FVector& RayOrigin, const FVector& RayDirection,
        ERFCarrierKind Kind, double HeightMeters, double Heading, FVector& WorldPosition) const;
    UFUNCTION(BlueprintCallable, Category="RF Scene") FString PlaceSceneObject(ERFCarrierKind Kind, bool bTransmitter,
        const FVector& WorldPosition, double Heading, const FString& ExistingId);
    void UpdatePlacementPreview(ERFCarrierKind Kind, bool bTransmitter, const FVector& WorldPosition, double Heading);
    void HidePlacementPreview();
    FString FindCarrierAtScreen(const APlayerController& Controller, const FVector2D& Pixel) const;
    UFUNCTION(BlueprintCallable, Category="RF Display") bool QueryCoverage(const FVector& LocalPosition, float& Dbm) const;
    UFUNCTION(BlueprintPure, Category="RF Display") float GetFloorSurfaceWorldZ() const;
    UFUNCTION(BlueprintCallable, Category="RF Display") void TogglePathFilterMenu();
    UFUNCTION(BlueprintCallable, Category="RF Display") void SetPathTypeEnabled(ERFPathDisplayType Type, bool Enabled);
    UFUNCTION(BlueprintCallable, Category="RF Display") void TogglePathType(ERFPathDisplayType Type);
    UFUNCTION(BlueprintCallable, Category="RF Display") void SetAllPathTypesEnabled(bool Enabled);
    UFUNCTION(BlueprintPure, Category="RF Display") bool IsPathTypeEnabled(ERFPathDisplayType Type) const;
    UFUNCTION(BlueprintPure, Category="RF Display") int32 GetPathTypeCount(ERFPathDisplayType Type) const;
    UFUNCTION(BlueprintPure, Category="RF Display") int32 GetTotalSegmentCount() const;
    UFUNCTION(BlueprintPure, Category="RF Display") int32 GetVisibleSegmentCount() const;
    UFUNCTION(BlueprintCallable, Category="RF Display") void RefreshPathDisplay();
    UFUNCTION(BlueprintCallable, Category="RF Scene") bool SelectScene(const FString& Key);
    UFUNCTION(BlueprintCallable, Category="RF Scene") void OpenGlbImportDialog();
    UFUNCTION(BlueprintCallable, Category="RF Scene") bool ImportGlbFile(const FString& Filename);
    UFUNCTION(BlueprintCallable, Category="RF Scene") void ReportSceneImportProgress(float Progress, const FString& Status);
    UFUNCTION(BlueprintCallable, Category="RF Scene") void CompleteSceneImport(const FString& Key, const FString& Error);
    UFUNCTION(BlueprintPure, Category="RF Scene") TArray<FString> GetSceneKeys() const;
    UFUNCTION(BlueprintPure, Category="RF Scene") FString GetSceneLabel(const FString& Key) const;
    UFUNCTION(BlueprintPure, Category="RF Scene") int32 GetReconstructedMeshCount() const { return ReconstructedMeshes.Num(); }
    UFUNCTION(BlueprintCallable, Category="RF Scene") bool FindAntennaPlacement(const FVector& Origin, const FVector& Direction, FVector& LocalPosition) const;
    float GetPathVisualScale() const;
    TConstArrayView<int32> GetInspectablePathIndices() const;
    const FRFPropagationPath* GetInspectablePath(int32 Index) const;
    TConstArrayView<FRFRenderedPathSegment> GetInspectablePathSegments(int32 Index) const;
    TArray<int32> FindInspectablePathsAtScreen(const APlayerController& Controller, const FVector2D& Pixel, float Tolerance) const;
    uint32 GetPathDrawRevision(bool bMobility) const { return bMobility ? MobilityPathDrawRevision : StaticPathDrawRevision; }
    bool SelectInspectablePath(int32 Index);
    void ClearSelectedPath();
    void SetPathViewFocus(TConstArrayView<int32> Indices, bool bRestrictToPaths = false);
    uint32 GetPathDisplayGeneration() const { return PathDisplayGeneration; }
    UFUNCTION(BlueprintPure, Category="RF Display") int32 GetSelectedPathIndex() const;
    UFUNCTION(BlueprintPure, Category="RF Display") bool IsPathPulsePlaying() const { return !PathPulses.IsEmpty(); }
    UFUNCTION(BlueprintPure, Category="RF Display") void GetPathPulseProgress(double& ElapsedNs, int32& Arrived, int32& Shown) const;
    void TogglePathPulse(TConstArrayView<int32> LinkPaths);
    void ToggleSelectedPathDemo(double ReferenceDelayNs);
    bool IsSelectedPathDemoPlaying() const { return bSelectedPathDemo; }
    bool CanPlayMobilityPathPulse() const;
    void ToggleMobilityPathPulse(const FString& TxId = FString());
    void ToggleSelectedMobilityPathDemo();
    bool GetReceivedPathPhase(FVector& WorldPosition, double& PhaseRadians, ERFPathDisplayType& Type) const;
    bool CanInspectCoverage() const;
    bool HasCurrentCoverageResult() const;
    bool HasCurrentPathResult() const;
    int32 FindCoverageCell(const FVector& PointMeters) const;
    int32 FindCoverageCellAtScreen(const APlayerController& Controller, const FVector2D& Pixel) const;
    TOptional<float> CoveragePowerAtCell(int32 Index) const;
    FVector CoverageCellWorldPosition(int32 Index) const;
    bool IsCoverageAtMeasurementHeight() const { return bIsReconstructedScene || bCoverageAtMeasurementHeight; }
    UFUNCTION(BlueprintPure, Category="RF Coverage") bool IsWeakCoverageOnly() const { return bWeakCoverageOnly; }
    void SetCoveragePresentation(bool AtMeasurementHeight, bool WeakOnly);
    UFUNCTION(BlueprintCallable, Category="RF Coverage") bool SetCoverageDisplayThreshold(float ThresholdDbm);
    void CommitCoverageDisplayThreshold();
    static constexpr int32 MaxMobilityAnchors = 16;
    static constexpr int32 MaxMobilitySamples = 32;
    UPROPERTY(BlueprintReadOnly, Category="RF Mobility") TArray<FVector> MobilityRoute;
    UPROPERTY(BlueprintReadOnly, Category="RF Mobility") bool bEditingMobilityRoute = false;
    UPROPERTY(BlueprintReadOnly, Category="RF Mobility") bool bMobilityPlaying = false;
    UPROPERTY(BlueprintReadOnly, Category="RF Mobility") int32 MobilityFrameIndex = 0;
    UPROPERTY(BlueprintReadOnly, Category="RF Mobility") double MobilityTimeSeconds = 0;
    double MobilitySpeedKmh = 5;
    bool bMobilityAllTransmitters = false;
    FRFHandoverSettings MobilityHandoverSettings;
    bool bMobilitySum = false;
    void SetMobilityViewActive(bool Active);
    void PauseMobilityForAnalysis();
    void ComputeMobilityAnalysis();
    void ChangeMobilitySpeed(double SpeedKmh);
    double MobilitySampleSpacingMeters = 0.;
    double MobilityWaypointHeightMeters = 1.5;
    void SetMobilitySampleSpacing(double Meters);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool SelectMobilityCarrier(const FString& Id);
    UFUNCTION(BlueprintPure, Category="RF Mobility") FString GetMobilityCarrierId() const { return MobilityCarrierId; }
    const FRFPreviewAntenna* GetMobilityCarrier() const;
    bool IsMobileTransmitter() const;
    void SetMobilityPeer(const FString& Id);
    void RefreshMobilityCoverage();
    bool IsMobilityInspectionPaused() const { return bMobilityDrivePaused; }
    void ResumeMobilityDriving();
    void ToggleMobilityDrivingPause();
    void SetMobilityAllTransmitters(bool All);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool AddMobilityWaypoint(const FVector& LocalPosition);
    void RemoveMobilityWaypoint();
    void ClearMobilityRoute();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void CalculateMobility();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void ToggleMobilityPlayback();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void SeekMobility(double Fraction);
    UFUNCTION(BlueprintPure, Category="RF Mobility") int32 GetMobilityFrameCount() const;
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void SeekMobilitySample(int32 Index);
    int32 GetMobilitySampleCount() const;
    const FRFMobilityResult* GetMobilityResult() const;
    const FRFMobilityFrame* GetMobilityFrame() const;
    const FRFMobilityFrame* GetMobilityDisplayFrame() const;
    int32 MobilityDisplayRevision() const;
    TArray<FString> GetMobilityRunFiles() const;
    const FString& GetOpenMobilityRunFile() const { return OpenMobilityRunFile; }
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool OpenMobilityRun(const FString& File);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool ExportMobilitySamples();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool ImportMobilityTrajectory(const FString& File);
    double GetMobilityDistanceMeters(double TimeSeconds) const;
    TOptional<FRFAntennaAim> GetAnalysisReceiverAim(const FRFMobilityFrame& Frame, const FString& Rx) const;
    double GetPlaybackFrequencyGhz() const { return OpenMobilityRunData ? OpenMobilityRunData->FrequencyGhz : FrequencyGhz; }
    double GetPlaybackSpeedKmh() const { return OpenMobilityRunData ? OpenMobilityRunData->SpeedKmh : MobilitySpeedKmh; }
    TConstArrayView<int32> GetVisibleMobilityPathIndices() const { return MobilityVisiblePathIndices; }
    TConstArrayView<int32> GetMobilityPathIndices() const { return MobilityInspectablePathIndices; }
    TArray<int32> FindMobilityPathsAtScreen(const APlayerController& Controller, const FVector2D& Pixel, float Tolerance) const;
    bool PauseMobilityForPathChoice();
    bool SelectMobilityPath(int32 Index, bool bFromResults = false);
    void ClearMobilityPathSelection();
    const FRFMobilityPathInspection* GetMobilityPathInspection() const;
    bool IsMobilityPathInspectionCurrent() const;
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool BeginMobilityDriving();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void FinishMobilityDriving();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void DriveMobilityRover(float Throttle, float Steering, float DeltaSeconds);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void DriveMobilityCarrier(float Throttle, float Steering, float Climb, float DeltaSeconds);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool SetMobilityOnboardView(bool Enabled);
    bool SetMobilityCameraView(ERFMobilityCameraView View, bool Remember = true);
    UFUNCTION(BlueprintPure, Category="RF Mobility") bool IsMobilityDriving() const { return bMobilityDriving; }
    UFUNCTION(BlueprintPure, Category="RF Mobility") bool IsMobilityOnboardView() const { return MobilityCameraView == ERFMobilityCameraView::Onboard; }
    UFUNCTION(BlueprintPure, Category="RF Mobility") bool IsMobilityFollowView() const { return MobilityCameraView == ERFMobilityCameraView::Follow; }
    bool UsesMobilityDeviceCamera() const { return MobilityCameraView != ERFMobilityCameraView::Overview; }
    UFUNCTION(BlueprintPure, Category="RF Mobility") bool HasMobilityRover() const;
    UFUNCTION(BlueprintPure, Category="RF Mobility") FVector GetMobilityRoverAntennaWorld() const;
    void ToggleMobilityPathLayer();
    void ToggleMobilityCoverageLayer();
    bool ShowsMobilityPaths() const { return bShowPaths; }
    bool ShowsMobilityCoverage() const { return bShowCoverage; }
    int32 GetMobilityVehicleCoverageCell() const;
    bool AddMobilityGroundWaypoint(const FVector& RayOrigin, const FVector& RayDirection);
    bool AddMobilityReceiverStart();
    const TOptional<FVector>& GetBlockedMobilityRoutePoint() const { return BlockedMobilityRoutePoint; }
    void LookMobilityRover(float YawDelta, float PitchDelta);
    void ZoomMobilityRover(int32 Steps);
    double GetMobilityDriveDistanceMeters() const { return MobilityDriveDistanceCm * .01; }
    const FString& GetMobilityRoverNotice() const { return MobilityRoverNotice; }
    // PX4 bridge
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void SendPx4Command(const FString& Cmd, float Value = 0.f);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void SendPx4Move(float Dx, float Dy, float Dz);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void SendPx4Route();
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void TogglePx4ManualControl();
    UFUNCTION(BlueprintPure, Category="RF Mobility") bool IsPx4ManualControl() const { return bPx4ManualControl; }
    UFUNCTION(BlueprintPure, Category="RF Mobility") FString GetPx4Status() const;
    UFUNCTION(BlueprintCallable, Category="RF Mobility") void ResetPx4Base() { bPx4BaseSet = false; }
    float GetCameraZoomStep() const;
    void SetFreeCameraPose(const FVector& WorldLocation, const FRotator& WorldRotation);
    UFUNCTION(BlueprintCallable, Category="RF Camera") void LookCamera(float YawDelta, float PitchDelta);
    UFUNCTION(BlueprintCallable, Category="RF Camera") void MoveFlyCamera(const FVector& LocalAxes, float DeltaSeconds, float SpeedMultiplier = 1.f);
    UFUNCTION(BlueprintPure, Category="RF Camera") FVector GetCameraWorldLocation() const;
    void AdjustFlySpeed(float Steps);

    void OrbitCamera(float DeltaYaw, float DeltaElevation);
    void ZoomCamera(float Amount);
    void ToggleCamera();
    bool IsTopView() const { return bTopView; }
    bool IsReceiverAllowed(const FVector& Point) const;
    static FLinearColor CoverageColor(float PowerDbm, float MinimumDbm = -90, float MaximumDbm = -25);

private:
    int32 DefaultCoverageSamples = 100000;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Walls;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Floor;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Furniture;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Worktops;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AntennaBodies;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AntennaStands;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> DirectLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ReflectedLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PathPoints;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PathLineComponents;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PathPointComponents;
    UPROPERTY() TObjectPtr<UMaterialInterface> ChannelCoreMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> ChannelEffectMaterial;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SelectedPathLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SelectedPathPoints;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SelectedPathPulse;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PathPulseTrail;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PathPulseGuides;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PathPulseRings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PathInteractionRings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PathInteractionArrows;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MobilityRouteLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MobilityRouteAnchors;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MobilityReceiverMarker;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MobilityFocusedPathLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MobilityFocusedPathPoints;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> MobilityPathLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glass;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CoveragePlane;
    UPROPERTY(VisibleAnywhere, Category="RF Demo") TObjectPtr<UCameraComponent> DemoCamera;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> CoverageTexture;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoverageMaterial;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ReconstructedMeshes;

    TArray<FRFPreviewSceneProfile> SceneProfiles;
    int32 ActiveProfileIndex = INDEX_NONE;
    int32 SceneLoadGeneration = 0;
    int32 ImportStartSceneGeneration = 0;
    TSharedPtr<FStreamableHandle> SceneLoadHandle;
    void LoadSceneCatalog();
    void FinishSceneSelection(int32 Index, int32 Generation);
    void SetOfficeVisible(bool Visible);

    TArray<float> CoverageValues;
    bool bCoverageAtMeasurementHeight = false;
    bool bWeakCoverageOnly = false;
    bool bCoverageTextureForMobility = false;
    float CameraYaw = -130.f;
    float CameraElevation = 52.f;
    float CameraDistance = 1900.f;
    float CaptureCountdown = -1.f;
    bool bTopView = false;
    bool bFreeCamera = false;
    FVector FreeCameraPosition = FVector::ZeroVector;
    FRotator FreeCameraRotation = FRotator::ZeroRotator;
    float FlySpeedMultiplier = 1;

    static constexpr int32 GridWidth = 100;
    static constexpr int32 GridHeight = 60;
    int32 CoverageWidth = GridWidth;
    int32 CoverageHeight = GridHeight;
    void UploadCoverage(const TArray<FColor>& Pixels, int32 Width, int32 Height);
    UFUNCTION() void ApplyBackendPaths();
    UFUNCTION() void ApplyBackendCoverage();
    void BuildRoom();
    void BuildAntennas();
    void UpdateDoor();
    void UpdatePaths();
    bool WantsActiveCoverage() const { return bShowCoverage && (bMobilityViewActive || !bMobilityDriving); }
    void UpdateComputationLayers();
    void UpdateCoverageVisibility();
    void InitializePathMaterials();
    void ClearPathDisplay();
    void ApplyPathVisibility();
    void AddDisplaySegment(ERFPathDisplayType Type, const FVector& Start, const FVector& End, bool MarkStart, float SignalLevel);
    void AddPathVisual(const FRFRenderedPathSegment& Segment, int32 PathIndex, bool bSelected = false);
    struct FDrawnPathLeg
    {
        FVector Start, End;
        int32 PathIndex;
    };

    TArray<int32> PickDrawnPaths(TConstArrayView<FDrawnPathLeg> Legs, const APlayerController& Controller,
        const FVector2D& Pixel, float Tolerance, const UWorld* Occluders, ECollisionChannel Channel) const;
    void ClearPathInstances();
    void RebuildPathInstances();
    bool CanInspectPaths() const;
    TConstArrayView<FRFPropagationPath> GetPathDefinitions() const;
    void UpdatePathInspectionVisibility();
    void UpdatePathPulse(float DeltaSeconds);
    void StopPathPulse(bool bRestorePaths = true);
    void StartPathPulses(bool bMobility, double PlaybackSeconds);
    bool AddPathPulse(int32 PathIndex, double DelayNs, TConstArrayView<FRFRenderedPathSegment> Segments);
    static void AddColoredInstance(UInstancedStaticMeshComponent* Component, const FTransform& Transform, const FLinearColor& Color);
    static void AddColoredSegment(UInstancedStaticMeshComponent* Component, const FVector& Start, const FVector& End,
        float Width, const FLinearColor& Color);
    void AddPathEffect(UInstancedStaticMeshComponent* Component, const FTransform& Transform,
        const FLinearColor& Color, float FromAlpha, float ToAlpha, bool bRing);
    void AddPathRing(UInstancedStaticMeshComponent* Component, const FVector& Center, const FVector& Normal,
        float Diameter, const FLinearColor& Color, float Opacity);
    void ClearPathInteractions();
    void BuildPathInteractions(TConstArrayView<FRFRenderedPathSegment> Segments);
    FVector PathInteractionNormal(const FRFRenderedPathSegment& Incoming, const FRFRenderedPathSegment& Outgoing) const;
    FRFRenderedPathSegment MakeMobilityPathSegment(const FRFBackendSegment& Segment, const FRFMobilityFrame& Frame,
        bool MarkStart, float Level) const;
    void PauseAtMobilityFrame(const FRFMobilityFrame& Frame);
    TArray<FVector> BuildMobilitySamples() const;
    void UpdateMobility(float DeltaSeconds);
    void UpdatePx4ManualControl(float DeltaSeconds);
    void RebuildMobilityRoute();
    void ResetMobilityPlayback();
    void RenderMobilityFrame();
    void UpdateMobilityDrivingPreview();
    void PauseLiveMobility(const FRFMobilityFrame* Frame);
    void LockMobilityFrame(const FRFMobilityFrame& Frame, int32 Revision);
    bool MatchesLiveMobilityPose(const FRFMobilityFrame& Frame) const;
    bool TraceMobilityGround(const FVector& Start, const FVector& End, FVector& Ground) const;
    bool CanMoveCarrier(ERFCarrierKind Kind, const FVector& From, const FVector& To, double Heading) const;
    bool FindCarrierFloor(const FVector& Start, const FVector& End, double SlopeDegrees, FHitResult& Hit) const;
    bool FindDroneLandingSupport(const FVector& At, const FQuat& Heading, double& SupportZ) const;
    bool SweepCarrier(ERFCarrierKind Kind, const FTransform& From, const FTransform& To) const;
    bool FindJackalSupport(const FVector& At, double Yaw, FTransform& Supported, FVector4& Heights) const;
    bool CanFollowCarrierLeg(ERFCarrierKind Kind, const FVector& From, const FVector& To, double Yaw,
        FVector& BlockedAt) const;
    void StepCarrierMotion(ERFCarrierKind Kind, double Throttle, double Steering, double Climb, double StepSeconds);
    void StepJackal(double Throttle, double Yaw, double StepSeconds);
    void StepDrone(double Throttle, double Yaw, double Climb, double StepSeconds);
    void StepHumanoid(double Throttle, double Yaw, double StepSeconds);
    void ResetCarrierMotion();
    void BuildMobilityValidationTerrain();
    void VerifyCarrierMotion();
    void PublishCarrierPose(const FVector& VelocityWorld);
    void RebuildRecordedMobilitySamples();
    const FRFCarrierTrajectory* GetPlaybackTrajectory() const;
    void UpdateMobilityRoverPose(const FRFMobilityResult& Result, bool AnimateWheels);
    TOptional<FVector> GetFrameCarrierWorld(const FRFMobilityFrame& Frame) const;
    void ReturnToOverview();
    void RecordMobilityRoverPose(bool bKeyFrame = false);
    void CommitMobilityPose();
    void RestoreMobilityPose();
    void SaveMobilityRoute();
    void ResetSceneCarriers();
    void SpawnSavedCarriers();
    ARFMobileRover* SpawnCarrier(ERFCarrierKind Kind, bool bTransmitter);
    UPROPERTY() TMap<FString, TObjectPtr<ARFMobileRover>> CarrierActors;
    UPROPERTY() TObjectPtr<ARFMobileRover> PlacementPreview;
    UPROPERTY(EditAnywhere, Category="RF Mobility") bool bUsePx4Bridge = true;
    UPROPERTY(Transient) TObjectPtr<URFPx4Bridge> Px4Bridge;
    bool bPx4BaseSet = false;
    bool bPx4ManualControl = false;
    double LastPx4VelSendSeconds = 0.0;
    FVector Px4BaseLocation = FVector::ZeroVector;
    double Px4BaseYaw = 0.0;
    double Px4BasePoseYaw = 0.0;
    UPROPERTY() TObjectPtr<ARFMobileRover> MobilityRover;
    UPROPERTY(Transient) TObjectPtr<ARFHumanoidMovementBody> MobilityHumanoid;
    ERFCarrierKind PreviewCarrierKind = ERFCarrierKind::Fixed;
    bool bPreviewCarrierTx = false;
    FString MobilityCarrierId;
    bool bMobilityDrivePaused = false;
    bool bPausedMobilityRequestSent = false;
    TOptional<FRFMobilityFrame> LockedMobilityFrame;
    FString OpenMobilityRunFile;
    TOptional<FRFMobilityRun> OpenMobilityRunData;
    double LastMobilityMotionSeconds = 0.;
    bool bMobilityDriving = false;
    ERFMobilityCameraView MobilityCameraView = ERFMobilityCameraView::Overview;
    ERFMobilityCameraView PreferredMobilityCamera = ERFMobilityCameraView::Follow;
    double MobilityDriveDistanceCm = 0.;
    FString MobilityRoverNotice;
    double MobilityDriveTimeSeconds = 0.;
    int32 MobilityPoseSequence = 0;
    double MobilityTurnSpeed = 0.;
    double JackalSpeed = 0.;
    FVector MobilityVelocity = FVector::ZeroVector;
    bool bCarrierGrounded = false;
    FRFCarrierPose LiveCarrierPose;
    TArray<FRFCarrierPose> MobilityDriveTrace;
    FRFCarrierTrajectory MobilityTrajectory;
    TOptional<FVector> BlockedMobilityRoutePoint;
    FRFMobilityResult MotionOnlyMobility;
    TArray<double> MobilityRecordedHeadings;
    bool bMobilityViewActive = false;
    FString MobilityRouteScene;
    int32 RenderedMobilityFrame = INDEX_NONE;
    FVector LastMobilityDrawnAntenna = FVector::ZeroVector;
    int32 RenderedMobilityRevision = INDEX_NONE;
    bool bRenderedMobilityDriving = false;
    TOptional<FRFMobilityPathInspection> MobilityPathInspection;
    TArray<FDrawnPathLeg> StaticDrawnPathLegs, MobilityDrawnPathLegs;
    TArray<int32> MobilityVisiblePathIndices, MobilityInspectablePathIndices;
    int32 LockedMobilityRevision = INDEX_NONE;
    uint32 StaticPathDrawRevision = 0, MobilityPathDrawRevision = 0;
    struct FPathPulse
    {
        TArray<FRFRenderedPathSegment> Segments;
        TArray<double> Distances;
        int32 PathIndex = INDEX_NONE;
        double DelayNs = 0.;
    };
    TArray<FPathPulse> PathPulses;
    double PathPulseSecondsPerNs = 0;
    double PathPulseTime = 0;
    int32 PathPulseSampleIndex = INDEX_NONE;
    bool bMobilityPathPulse = false;
    bool bSelectedPathDemo = false;
    TArray<FRFRenderedPathSegment> RenderedPathSegments;
    TArray<FRFPropagationPath> LocalPathDetails;
    TArray<int32> InspectablePathIndices;
    TArray<int32> FocusedPathIndices;
    bool bPathFocusActive = false;
    int32 SelectedPathIndex = INDEX_NONE;
    int32 PathInspectionMask = INDEX_NONE;
    uint32 PathDisplayGeneration = 0;
    void UpdateCoverage();
    void UpdateCamera();
    void VerifyDemo();
    float PathPower(const TArray<FVector>& Points, float ReflectionLossDb) const;
    float PowerAt(const FVector& Point) const;
    float SegmentLoss(const FVector& Start, const FVector& End) const;
    void AddBox(UInstancedStaticMeshComponent* Component, const FVector& Center, const FVector& Size);
    static FTransform SegmentTransform(const FVector& Start, const FVector& End, float Width);
    void AddSegment(UInstancedStaticMeshComponent* Component, const FVector& Start, const FVector& End, float Width);
    void AddAntennaVisual(const FVector& PhaseCenter, const FRFAntennaAim& Aim);
    void InitializeSceneAntennas();
    void SyncAntennaSelection();
    void SyncLegacyAntennaPositions();
    void MarkAntennaLayoutDirty();
    int32 NextTransmitterNumber=2,NextReceiverNumber=2;
    bool bAntennaLayoutDirty=false;
    float AntennaSaveCountdown=0;
};

UCLASS()
class RFPREVIEW_API ARFPreviewController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    ARFPreviewScene* GetDemoScene() const { return DemoScene; }

private:
    UPROPERTY() TObjectPtr<ARFPreviewScene> DemoScene;
    bool bDraggingAntenna = false;
    bool bDragFromExistingAntenna = false;
    FVector2D AntennaDragStart = FVector2D::ZeroVector;
};

UCLASS()
class RFPREVIEW_API ARFPreviewHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsEntranceOpen() const { return bEntranceOpen; }
    UFUNCTION(BlueprintCallable, Category="RF Scene") void ToggleSceneSelector();
    UFUNCTION(BlueprintCallable, Category="RF Scene") void SelectSceneOption(const FString& Key);
    UFUNCTION(BlueprintPure, Category="RF Scene") bool IsSceneSelectorOpen() const { return bSceneSelectorOpen; }
    UFUNCTION(BlueprintCallable, Category="RF Interface") void SetPropagationPage(bool Enabled);
    UFUNCTION(BlueprintCallable, Category="RF Interface") void SetCoveragePage(bool Enabled);
    UFUNCTION(BlueprintCallable, Category="RF Interface") void SetAntennaPage(bool Enabled);
    UFUNCTION(BlueprintCallable, Category="RF Interface") void TogglePathSampleSelector();
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsPathSampleSelectorOpen() const {return bPathSamplesOpen;}
    UFUNCTION(BlueprintCallable, Category="RF Interface") void ToggleCandidateCapacitySelector();
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsCandidateCapacitySelectorOpen() const {return bCandidateCapacityOpen;}
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsAntennaPage() const { return Page == EPage::Antennas; }
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsPropagationPage() const { return Page == EPage::Paths; }
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsCoveragePage() const { return Page == EPage::Coverage; }
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsMobilityPage() const { return Page == EPage::Mobility || Page == EPage::MobilityResults; }
    UFUNCTION(BlueprintCallable, Category="RF Interface") void SetMobilityPage(bool Enabled);
    UFUNCTION(BlueprintPure, Category="RF Interface") bool IsAntennaInspectorOpen() const { return bAntennaInspectorOpen; }
    UFUNCTION(BlueprintCallable, Category="RF Interface") void ActivateControl(FName Control) { NotifyHitBoxClick(Control); }
    void OpenAntennaInspector(const FString& ObjectId = FString());
    bool HandlePlacementInput(ARFPreviewScene& Demo, ARFPreviewController& Controller, bool bFly);
    bool IsImmersive() const { return bImmersive; }
    bool IsSceneWorkspace() const { return Page == EPage::Scene || IsAntennaPage(); }
    bool UsesMobilityContext() const { return IsMobilityPage() || bAnalyzeMobilityFrame; }
    bool HasPendingRunChange() const { return PendingRunChange != ERunChange::None; }
    UFUNCTION(BlueprintCallable, Category="RF Display") bool InspectPropagationViewport(const FVector2D& Pixel);
    bool DismissPathChoice();
    bool HandleCoverageViewportClick(ARFPreviewScene& Demo, const ARFPreviewController& Controller, const FVector2D& Pixel);
    UFUNCTION(BlueprintCallable, Category="RF Mobility") bool InspectMobilityViewport(const FVector2D& Pixel);
    bool HandleMobilityScrub(ARFPreviewScene& Demo, APlayerController& Controller);
    bool HandleMobilityScroll(const FVector2D& Pixel, int32 Direction);
    bool HandleCoverageThresholdDrag(ARFPreviewScene& Demo, APlayerController& Controller);
    UFUNCTION(BlueprintPure, Category="RF Coverage") int32 GetCoverageProbeCount() const { return CoverageProbes.Num(); }
    bool HandleConfigurationKeys(APlayerController& Controller);
    bool IsDepthEditing() const { return bDepthEditing; }
    void EditDepthDigit(int32 Digit);
    void DepthBackspace();
    void CommitDepth();
    void CancelDepth();
    void ScrollSceneSelector(int32 Direction);
    void ScrollAntennaList(int32 Direction);
    bool HandleAntennaListScroll(const FVector2D& Pixel, int32 Direction);

private:
    enum class EPage : uint8 { Scene, Coverage, Paths, Antennas, Mobility, MobilityResults };
    enum class ERunChange : uint8 { None, Scene, Carrier, Route, Record, ImportScene };
    EPage Page = EPage::Scene;
    EPage LastAnalysisPage = EPage::MobilityResults;
    bool bEntranceOpen = true;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> EntranceArtwork;
    void DrawEntrance();
    bool bAnalyzeMobilityFrame = false;
    bool bLayersOpen = false;
    ERunChange PendingRunChange = ERunChange::None;
    FString PendingRunTarget;
    bool IsAnalysisWorkspace() const { return IsPropagationPage() || IsCoveragePage() || Page == EPage::MobilityResults; }
    void RequestRunChange(ARFPreviewScene& Demo, ERunChange Change, const FString& Target = FString());
    bool HandleRunChange(FName Id, ARFPreviewScene& Demo);
    void DrawRunChange(const ARFPreviewScene& Demo);
    void StartCarrierControl(ARFPreviewScene& Demo, const FString& Id);
    void DrawLayerMenu(const ARFPreviewScene& Demo);
    float UiScale = 1.f;
    bool bSceneSelectorOpen = false;
    bool bPathSamplesOpen=false;
    bool bCandidateCapacityOpen=false;
    int32 AntennaListOffset=0;
    TOptional<bool> bAntennaListTransmitter;
    TArray<FString> GetSceneDeviceIds(const ARFPreviewScene& Demo) const;
    FString LastAntennaListSelection;
    bool bLastAntennaDeleteHovered=false;
    int32 AntennaListPageSize=7;
    FBox2D AntennaListBounds = FBox2D(ForceInit);
    bool bDepthEditing = false;
    bool bDepthReplace = true;
    FString DepthDraft;
    float ViewWidth = 1600, ViewHeight = 900;
    FVector2D Pointer = FVector2D(-1,-1);
    bool bHelpOpen = false, bDetailsOpen = false;
    int32 SceneSelectorOffset = 0;
    bool bAntennaInspectorOpen = false;
    bool bImmersive = false;
    bool bAdvancedPathSettings = false, bAdvancedCoverageSettings = false;
    bool bPathDetailsExpanded = false;
    bool bPathAnalysisOpen = false;
    bool bCoverageAnalysisOpen = false;
    bool bWorkspaceSettingsOpen = false;
    bool bResultDockOpen = false;
    FBox2D SettingsBounds = FBox2D(ForceInit);
    FBox2D InspectorBounds = FBox2D(ForceInit);
    FBox2D DockBounds = FBox2D(ForceInit);
    float PathChartHeight = 0.f;
    FBox2D MobilityScrubBounds = FBox2D(ForceInit);
    bool bMobilityScrubbing = false;
    FString CoverageProbeScene;
    TArray<FVector> CoverageProbes;
    TArray<float> CoverageSortedPower;
    uint32 CoverageChartGeneration = 0;
    FString CoverageChartTransmitter;
    int32 CoverageChartTotalCells = 0;
    FBox2D CoverageThresholdBounds = FBox2D(ForceInit);
    bool bCoverageThresholdDragging = false, bCoverageThresholdChanged = false;
    int32 PathListPage = 0;
    int32 PathPointPage = 0;
    uint32 PathListGeneration = 0;
    struct FArrivalSector
    {
        TArray<int32> Paths;
        double PowerDbm = 0;
        int32 StrongestPath = INDEX_NONE;
    };
    struct FPathChartLink
    {
        FString TxId, RxId;
        TArray<int32> Paths;
        TArray<int32> Strongest;
        TArray<FArrivalSector> ArrivalSectors;
        TOptional<double> TotalPowerDbm, RmsDelaySpreadNs;
        FString LosStatus;
        int32 ReturnedCount = 0, ChannelCount = -1;
        int32 TerminalTypes = 0;
        double FirstDelayNs = 0;
        double MaxDelayNs = 0;
        TArray<int32> JammerPaths;
        FString Key() const { return TxId + TEXT("|") + RxId; }
    };
    TArray<FPathChartLink> PathChartLinks;
    TArray<FString> ChartedTxIds, ChartedRxIds;
    int32 PathChartLinkIndex = 0;
    int32 ChartedPathCount = INDEX_NONE;
    int32 ChartedPathTypes = INDEX_NONE;
    bool bChartedPathsCurrent = false;
    enum class EPathView : uint8 { All, Link, Strongest };
    EPathView PathView = EPathView::Link;
    enum class EPathAnalysisView : uint8 { Matrix, Delay, Arrival, List };
    EPathAnalysisView PathAnalysisView = EPathAnalysisView::Delay;
    int32 ChartedMobilityRevision = INDEX_NONE;
    int32 ChartedMobilitySample = INDEX_NONE;
    bool bChartedMobility = false;
    const FRFPropagationPath* AnalysisPath(const ARFPreviewScene& Demo, int32 Index) const;
    TOptional<ERFPathDisplayType> AnalysisPathType(const ARFPreviewScene& Demo, int32 Index) const;
    bool CanPlotAnalysisPath(const ARFPreviewScene& Demo, int32 Index) const;
    bool AreAnalysisPathsCurrent(const ARFPreviewScene& Demo) const;
    void SelectAnalysisPath(ARFPreviewScene& Demo, int32 Index);
    int32 MatrixTxOffset = 0, MatrixRxOffset = 0;
    int32 SelectedArrivalSector = INDEX_NONE;
    FVector2D ArrivalChartCenter = FVector2D::ZeroVector;
    TArray<float> ArrivalSectorRadii;
    struct FPathChartMark { int32 Index; FVector2D Peak; };
    TArray<FPathChartMark> PathChartMarks;
    FBox2D PathChartBounds = FBox2D(ForceInit);
    FString InspectorSceneKey, InspectorAntennaId, InspectedObjectId;
    FVector AntennaPositionDraft = FVector::ZeroVector;
    FVector LastAntennaPosition = FVector::ZeroVector;
    FRFAntennaArrayConfig AntennaArrayDraft;
    FRFAntennaAim AntennaAimDraft;
    float AntennaPowerDraft = 20;
    FString CoverageDraftScene;
    FRFCoverageSettings CoverageDraft;
    FString AntennaError, CoverageError, FrequencyError;
    FName ActiveNumber;
    FString NumberDraft;
    bool bReplaceNumber = true;
    struct FChoice { FString Key, Label; };
    FName OpenChoice;
    TArray<FChoice> ChoiceItems;
    FString SelectedChoiceKey;
    FBox2D ChoiceAnchor = FBox2D(ForceInit);
    int32 ChoiceOffset = 0;
    bool bLocateSelectedChoice = false;
    void SetPage(EPage Next);
    void ToggleImmersive();
    void UpdateWorkspaceLayout(const ARFPreviewScene& Demo);
    void DrawWorkspaceHeader(ARFPreviewScene& Demo);
    void DrawViewportControls(ARFPreviewScene& Demo);
    void SetWorkspaceSettings(ARFPreviewScene& Demo, bool bOpen);
    void CloseWorkspacePanels(ARFPreviewScene& Demo);
    float GetSettingsPanelHeight(const ARFPreviewScene& Demo) const;
    void ViewportButton(FName Id, const FString& Title, float& X, float Y, float Width, bool bActive = false);
    void DrawAntennaTags(const ARFPreviewScene& Demo, const ARFPreviewController& Controller);
    void DrawPathPulseEffect(const ARFPreviewScene& Demo, const ARFPreviewController& Controller);
    void DrawCoverageLegend(const ARFPreviewScene& Demo);
    bool InWorldViewport(const FVector2D& Point, float Margin = 0.f) const;
    void ResetConfigurationInput();
    void UpdateCoverageDraft(const ARFPreviewScene& Demo);
    const FRFPreviewAntenna* UpdateAntennaDraft(const ARFPreviewScene& Demo);
    void DrawCoverageSettings(ARFPreviewScene* Demo);
    void DrawCoverageProbes(ARFPreviewScene& Demo, const ARFPreviewController& Controller);
    void DrawCoverageAnalysis(const ARFPreviewScene& Demo);
    void UpdateCoverageAnalysis(const ARFPreviewScene& Demo);
    int32 CoveragePassingCells(float ThresholdDbm) const;
    bool HandleCoverageAnalysisControl(FName Id, ARFPreviewScene& Demo);
    void SetCoverageThresholdFromPointer(ARFPreviewScene& Demo, float PixelX);
    bool HandleCoverageProbeControl(FName Id, ARFPreviewScene& Demo);
    bool HandleMobilityControl(FName Id, ARFPreviewScene& Demo);
    bool FinishMobilityDrive(ARFPreviewScene& Demo);
    bool PickMobilityPath(ARFPreviewScene& Demo, int32 Index);
    int32 GetMobilityInspectedCoverageCell(const ARFPreviewScene& Demo) const;
    void ClearMobilityInspection(ARFPreviewScene& Demo);
    void DrawMobilityInspection(ARFPreviewScene& Demo, const ARFPreviewController& Controller);
    void DrawMobilityLayers(ARFPreviewScene& Demo, float X, float Y);
    bool bMobilityRouteWorkspace = false;
    bool bMobilityCoveragePicking = false;
    TArray<FString> MobilityRunFiles;
    FString MobilityRunListScene;
    int32 MobilityRunListRevision = INDEX_NONE;
    enum class EMobilitySettings : uint8 { Task, Paths, Coverage };
    EMobilitySettings MobilitySettings = EMobilitySettings::Task;
    bool ShowsCoverageSettings() const { return IsCoveragePage() || (IsMobilityPage() && MobilitySettings == EMobilitySettings::Coverage); }
    bool ShowsPathSettings() const { return IsPropagationPage() || (IsMobilityPage() && MobilitySettings == EMobilitySettings::Paths); }
    enum class EPlacementStep : uint8 { Inactive, Carrier, Radio, Position };
    EPlacementStep PlacementStep = EPlacementStep::Inactive;
    ERFCarrierKind PlacementKind = ERFCarrierKind::Rover;
    bool bPlacementTx = false;
    FString PlacementSceneKey, PlacementBindingId;
    double PlacementHeightMeters = 1.5;
    double PlacementHeading = 0.;
    bool bPlacementValid = false;
    FString PlacementError;
    void CancelObjectPlacement(ARFPreviewScene& Demo);
    bool HandlePlacementControl(FName Id, ARFPreviewScene& Demo);
    void DrawPlacementPanel(ARFPreviewScene& Demo);
    void InspectObject(ARFPreviewScene& Demo, const FString& Id);
    bool bMobilityPathListOpen = false;
    bool bMobilityInspectVehicleCoverage = false;
    int32 MobilityPinnedCell = INDEX_NONE;
    uint32 MobilityPinnedCoverageGeneration = 0;
    FString MobilityPinnedCoverageTx;
    int32 MobilityInspectorOffset = 0;
    int32 MobilityInspectorMaxOffset = 0;
    void SeekMobilityAtPlot(ARFPreviewScene& Demo, float PixelX) const;
    void DrawMobilitySettings(ARFPreviewScene& Demo);
    void DrawMobilityPlayback(ARFPreviewScene& Demo, const ARFPreviewController& Controller);
    void DrawMobilityRunControls(const ARFPreviewScene& Demo);
    bool bHandoverSettingsOpen = false;
    bool bMobilityExecutionOpen = false;
    bool bMobilitySinr = false;
    bool CanConfigureHandover(const ARFPreviewScene& Demo) const;
    void DrawHandoverSettings(const ARFPreviewScene& Demo, bool Editable);
    void DrawHandoverTimeline(const ARFPreviewScene& Demo, const FRFMobilityResult& Track, const FRFMobilityFrame& Frame);
    const FRFMobilityHandover* ActiveHandover(const ARFPreviewScene& Demo) const;
    bool bResearchExportOpen = false, bResearchCrop = false;
    bool bResearchRouteCsv = false;
    FString ResearchExportScene;
    FRFResearchExportOptions ResearchExportOptions;
    bool HasResearchPanel(const ARFPreviewScene& Demo) const;
    bool HandleResearchExport(FName Id, ARFPreviewScene& Demo);
    void DrawResearchExport(const ARFPreviewScene& Demo);
    FIntRect ResearchGridRegion(const ARFPreviewScene& Demo) const;
    bool bRadioSettingsOpen = false;
    bool bLinkKpiOpen = false, bLinkKpiCharts = true, bKpiSpectrum = false;
    FString LinkKpiScene, LinkKpiSampleLabel;
    TArray<FRFPhyBerTarget> LinkKpiTargets;
    int32 LinkKpiTargetIndex = 0;
    bool HasLinkKpiPanel(const ARFPreviewScene& Demo) const;
    void OpenLinkKpi(ARFPreviewScene& Demo, bool bCharts);
    bool HandleLinkKpiControl(FName Id, ARFPreviewScene& Demo);
    void DrawLinkKpi(const ARFPreviewScene& Demo);
    void DrawKpiPlot(const FRFLinkKpiResult& Result, float X, float Y, float Width, float Height);
    FString RadioSettingsScene, MaterialId;
    bool HasRadioSettings(const ARFPreviewScene& Demo) const;
    bool HandleRadioSettings(FName Id, ARFPreviewScene& Demo);
    TOptional<double> RadioSettingNumber(FName Id, const ARFPreviewScene& Demo) const;
    bool ApplyRadioSettingNumber(FName Id, ARFPreviewScene& Demo, double Value);
    void SetMaterialField(ARFPreviewScene& Demo, const TCHAR* Field, TSharedPtr<FJsonValue> Value);
    void DrawRadioSettings(const ARFPreviewScene& Demo);
    void DrawRadioMetrics(const ARFPreviewScene& Demo, const FRFLinkRadioMetrics& Radio, float X, float Y, float Width, float Height);
    bool bPhyBerOpen = false, bPhyBerShowInterference = false;
    FRFPhyBerSettings PhyBerSettings;
    TArray<FRFPhyBerTarget> PhyBerTargets;
    int32 PhyBerTargetIndex = 0;
    int32 PhyBerPointIndex = INDEX_NONE;
    FString PhyBerSceneKey, PhyBerSampleLabel, LinkAnalysisInputError;
    bool HasPhyBerPanel(const ARFPreviewScene& Demo) const;
    bool HandleLinkAnalysisControl(FName Id, ARFPreviewScene& Demo);
    void OpenPhyBer(ARFPreviewScene& Demo);
    FRFPhyBerTarget MakeAnalysisTarget(const ARFPreviewScene& Demo, const FString& Tx, const FString& Rx,
        const FRFMobilityFrame* Frame = nullptr) const;
    TArray<FRFPhyBerTarget> LinkAnalysisTargets(ARFPreviewScene& Demo, FString& SampleLabel) const;
    void DrawPhyBer(const ARFPreviewScene& Demo);
    void DrawPhyBerChart(const FRFPhyBerResult& Result, float X, float Y, float Width, float Height);
    TOptional<double> LinkAnalysisNumber(FName Id, const ARFPreviewScene& Demo) const;
    bool SetLinkAnalysisNumber(FName Id, ARFPreviewScene& Demo, double Value);
    void DrawAntennaInspector(ARFPreviewScene* Demo);
    void DrawSelectedAntennaAim(ARFPreviewScene* Demo, ARFPreviewController& Controller);
    void DrawPathAnalysis(const ARFPreviewScene& Demo);
    void DrawPathList(const ARFPreviewScene& Demo, float X, float Y, float Width, float Height);
    void DrawPathDetail(const ARFPreviewScene& Demo, int32 Index, float X, float Y, float Width, float Height);
    bool HandlePathControl(FName Id, ARFPreviewScene& Demo);
    void OpenPathDetail(ARFPreviewScene& Demo, int32 Index);
    void OpenPathChoice(ARFPreviewScene& Demo, TArray<int32>&& Candidates, const FVector2D& Pixel, bool bMobility);
    void DrawPathChoice(const ARFPreviewScene& Demo);
    bool HandlePathChoiceControl(FName Id, ARFPreviewScene& Demo);
    bool IsPathChoiceCurrent(const ARFPreviewScene& Demo) const;
    TArray<int32> PathChoiceIndices;
    FVector2D PathChoiceAnchor = FVector2D::ZeroVector;
    uint32 PathChoiceRevision = 0;
    int32 PathChoicePage = 0;
    bool bMobilityPathChoice = false;
    int32 PathListPageSize(float Height) const;
    void UpdatePathChartLinks(const ARFPreviewScene& Demo);
    void ApplyPathChartFocus(ARFPreviewScene& Demo);
    void SelectPathChartLink(ARFPreviewScene& Demo, int32 Index);
    const FPathChartLink* ActivePathChartLink() const;
    void DrawPathChart(const ARFPreviewScene& Demo, float X, float Y, float Width, float Height);
    void DrawPowerDelayChart(const ARFPreviewScene& Demo, const FPathChartLink& Link, float X, float Y, float Width, float Height);
    void DrawLinkMatrix(const ARFPreviewScene& Demo, float X, float Y, float Width, float Height);
    void DrawArrivalChart(const ARFPreviewScene& Demo, const FPathChartLink& Link, float X, float Y, float Width, float Height);
    bool HandlePathAnalysisControl(FName Id, ARFPreviewScene& Demo);
    int32 FindArrivalSector(const FVector2D& Point) const;
    const FPathChartMark* FindPathChartMark(const FVector2D& Point) const;
    void DrawNumberSetting(FName Id, double Value, float X, float Y, float Width, bool Enabled = true, float Height = 34);
    void DrawChoiceSetting(FName Id, const FString& Value, TArray<FChoice> Choices, float X, float Y, float Width, bool Enabled = true);
    void DrawChoicePopup();
    void ConfigButton(FName Id, const FString& Text, float X, float Y, float Width, bool Primary, bool Enabled = true);
    bool HandleConfigurationControl(FName Id, ARFPreviewScene& Demo);
    bool CommitNumber();
    void ApplyChoice(FName Choice, const FString& Key, ARFPreviewScene& Demo);
    UPROPERTY(Transient) TObjectPtr<UFont> UserInterfaceFont;
    UPROPERTY(Transient) TObjectPtr<UFont> UserInterfaceBoldFont;
    UPROPERTY(Transient) TObjectPtr<UFont> UserInterfaceNumberFont;
    UFont* GetUserInterfaceFont(bool Bold = false);
    UFont* GetNumberFont();
    FVector4 TextInkBounds(const FString& Value,UFont* Font,float Size) const;
    void TextBox(const FString& Value,float X,float Y,float Width,float Height,float Size,FLinearColor Color,float Horizontal=.5f,bool Bold=false,UFont* Font=nullptr);
    void Readout(const TCHAR* Title, const FString& Value, const TCHAR* Unit, float X, float Y, float Width, bool Primary = false);
    void Disclosure(FName Id, const TCHAR* Title, float Y, bool Open);
    void LayerButton(FName Id, const TCHAR* Title, float X, float Y, float Width, bool Active);
    void Surface(float X,float Y,float Width,float Height,FLinearColor Fill,float Radius=8,FLinearColor Stroke=FLinearColor::Transparent);
    void Outline(float X,float Y,float Width,float Height,float Radius,FLinearColor Stroke);
    void Rule(float X,float Y,float Width);
    void UiLine(float X1,float Y1,float X2,float Y2,FLinearColor Color,float Thickness=1);
    bool Hover(float X,float Y,float Width,float Height) const;
    void Hit(FName Id,float X,float Y,float Width,float Height,int32 Priority=10);
    void RightLabel(const FString& Value,float Right,float Y,float Size,FLinearColor Color,bool Bold=false);
    void CenterLabel(const FString& Value,float X,float Y,float Width,float Size,FLinearColor Color,bool Bold=false);
    void Number(const FString& Value,float X,float Y,float Pixels,FLinearColor Color);
    void Switch(FName Id,const FString& Text,float Y,bool Enabled,FLinearColor Marker=FLinearColor::Transparent,const FString& Count=FString(),float Height=40);
    void DrawSceneSettings(ARFPreviewScene* Demo);
    void DrawInterfacePopover(ARFPreviewScene* Demo);
    void DrawPropagationSettings(ARFPreviewScene* Demo);
    void DrawPathSampleSelector(ARFPreviewScene* Demo);
    void DrawAntennaSettings(ARFPreviewScene* Demo);
    void DrawSceneSelector(ARFPreviewScene* Demo);
    void Label(const FString& Value, float X, float Y, float Size = .8f, FLinearColor Color = FLinearColor(.84f, .89f, .94f),float MaxWidth=0,bool Bold=false);
    void Button(FName Id, const FString& Value, float Y, bool bActive);
    void PathFilterRow(ARFPreviewScene* Demo, ERFPathDisplayType Type, float Y);
};

UCLASS()
class RFPREVIEW_API ARFPreviewGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARFPreviewGameMode();
};
