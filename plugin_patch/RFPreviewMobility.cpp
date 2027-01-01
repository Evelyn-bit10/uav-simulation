#include "RFPreviewScene.h"
#include "RFPx4Bridge.h"
#include "RFMobileRover.h"
#include "RFBackendClientComponent.h"
#include "RFBackendProtocol.h"
#include "Algo/AnyOf.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

TArray<FVector> ARFPreviewScene::BuildMobilitySamples() const
{
    TArray<FVector> Samples;
    if (MobilityRoute.IsEmpty()) return Samples;
    const FTransform& Transform = GetActorTransform();
    const auto Enu = [&Transform](const FVector& Local)
    {
        return RFBackendProtocol::ToBackendMeters(Transform.TransformPosition(Local));
    };
    if (MobilityTrajectory.IsRecorded() || MobilityRoute.Num() >= MaxMobilitySamples || (MobilitySampleSpacingMeters <= 0.
        && MobilityRecordedHeadings.Num() == MobilityRoute.Num()))
    {
        Samples.Reserve(MobilityRoute.Num());
        for (const FVector& Point : MobilityRoute) Samples.Add(Enu(Point));
        return Samples;
    }
    double Length = 0;
    for (int32 Index = 1; Index < MobilityRoute.Num(); ++Index)
        Length += FVector::Dist(Enu(MobilityRoute[Index - 1]), Enu(MobilityRoute[Index]));
    const double RequestedSpacing = MobilitySampleSpacingMeters > 0. ? MobilitySampleSpacingMeters : bIsReconstructedScene ? 2. : .65;
    const double Spacing = FMath::Max(RequestedSpacing, Length / (MaxMobilitySamples - MobilityRoute.Num()));
    Samples.Add(Enu(MobilityRoute[0]));
    for (int32 Index = 1; Index < MobilityRoute.Num(); ++Index)
    {
        const FVector Start = Enu(MobilityRoute[Index - 1]), End = Enu(MobilityRoute[Index]);
        const double Distance = FVector::Dist(Start, End);
        const int32 Parts = FMath::Max(1, FMath::CeilToInt(Distance / Spacing));
        for (int32 Part = 1; Part <= Parts; ++Part)
            Samples.Add(FMath::Lerp(Start, End, static_cast<double>(Part) / Parts));
    }
    return Samples;
}

int32 ARFPreviewScene::GetMobilitySampleCount() const
{
    return BuildMobilitySamples().Num();
}

const FRFMobilityResult* ARFPreviewScene::GetMobilityResult() const
{
    if (!bMobilityDriving && !bSceneSwitchPending && OpenMobilityRunData)
        return &OpenMobilityRunData->Result;
    const auto* Result = bUseBackend && !bMobilityDriving && !bSceneSwitchPending && MobilityRouteScene == ActiveSceneKey
        ? Backend->GetMobilityResult() : nullptr;
    if (Result && Result->ReceiverId == SelectedReceiverId) return Result;
    return !bMobilityDriving && !bSceneSwitchPending && MobilityRouteScene == ActiveSceneKey
        && !MotionOnlyMobility.Frames.IsEmpty() ? &MotionOnlyMobility : nullptr;
}

int32 ARFPreviewScene::GetMobilityFrameCount() const
{
    const auto* Result = GetMobilityResult();
    return Result ? Result->Frames.Num() : 0;
}

const FRFMobilityFrame* ARFPreviewScene::GetMobilityFrame() const
{
    const auto* Result = GetMobilityResult();
    return Result && Result->Frames.IsValidIndex(MobilityFrameIndex) ? &Result->Frames[MobilityFrameIndex] : nullptr;
}

const FRFMobilityFrame* ARFPreviewScene::GetMobilityDisplayFrame() const
{
    if (!bMobilityViewActive || bSceneSwitchPending) return nullptr;
    if (bMobilityDriving && bMobilityDrivePaused) return LockedMobilityFrame ? &*LockedMobilityFrame : nullptr;
    const auto* Frame = bMobilityDriving ? Backend->GetMobilityPreview() : GetMobilityFrame();
    if (!Frame || !HasMobilityRover()) return Frame;
    const auto Antenna = GetFrameCarrierWorld(*Frame);
    const double ToleranceCm = UsesMobilityDeviceCamera() ? 40. : 90.;
    if (!Antenna || FVector::DistSquared(*Antenna, GetMobilityRoverAntennaWorld()) > FMath::Square(ToleranceCm)) return nullptr;
    if (bMobilityDriving && IsMobileTransmitter() && Frame->CarrierHeading
        && FMath::Abs(FMath::FindDeltaAngleDegrees(*Frame->CarrierHeading, MobilityRover->GetActorRotation().Yaw)) > 6.) return nullptr;
    return Frame;
}

int32 ARFPreviewScene::MobilityDisplayRevision() const
{
    if (bMobilityDriving && bMobilityDrivePaused && LockedMobilityFrame) return LockedMobilityRevision;
    return bMobilityDriving ? Backend->GetMobilityPreviewRevision() : Backend->GetMobilityRevision();
}

bool ARFPreviewScene::IsMobilityPathInspectionCurrent() const
{
    return MobilityPathInspection && GetMobilityDisplayFrame()
        && MobilityPathInspection->bDriving == bMobilityDriving
        && MobilityPathInspection->Revision == MobilityDisplayRevision()
        && (bMobilityDriving || MobilityPathInspection->SampleIndex == MobilityFrameIndex);
}

const FRFMobilityPathInspection* ARFPreviewScene::GetMobilityPathInspection() const
{
    if (!bMobilityViewActive || !MobilityPathInspection) return nullptr;
    return (bMobilityDriving && MobilityPathInspection->bDriving) || IsMobilityPathInspectionCurrent()
        ? &*MobilityPathInspection : nullptr;
}

bool ARFPreviewScene::SelectMobilityPath(int32 Index, bool bFromResults)
{
    const auto* Frame = GetMobilityDisplayFrame();
    if (bEditingMobilityRoute || !Frame || !Frame->Paths.IsValidIndex(Index)) return false;
    if (!bFromResults && (!bShowPaths || RenderedMobilityRevision != MobilityDisplayRevision()
        || !MobilityInspectablePathIndices.Contains(Index))) return false;
    const auto& Span = Frame->Paths[Index];
    if (!Span.Path.HasSegments(Frame->Segments.Num())) return false;
    if (bMobilityPathPulse) StopPathPulse();
    FRFMobilityPathInspection Inspection;
    Inspection.Span = Span;
    Inspection.Segments.Append(Frame->Segments.GetData() + Span.Path.FirstSegment, Span.Path.SegmentCount);
    Inspection.PathIndex = Index;
    Inspection.Revision = MobilityDisplayRevision();
    Inspection.SampleIndex = bMobilityDriving ? INDEX_NONE : MobilityFrameIndex;
    Inspection.bDriving = bMobilityDriving;
    MobilityPathInspection = MoveTemp(Inspection);
    PauseAtMobilityFrame(*Frame);
    RenderMobilityFrame();
    return true;
}

bool ARFPreviewScene::PauseMobilityForPathChoice()
{
    const auto* Frame = GetMobilityDisplayFrame();
    if (!Frame || RenderedMobilityRevision != MobilityDisplayRevision()) return false;
    PauseAtMobilityFrame(*Frame);
    RenderMobilityFrame();
    return true;
}

void ARFPreviewScene::PauseAtMobilityFrame(const FRFMobilityFrame& Frame)
{
    if (bMobilityDriving)
        PauseLiveMobility(&Frame);
    else if (const auto* Result = GetMobilityResult())
    {
        bMobilityPlaying = false;
        MobilityTimeSeconds = Frame.TimeSeconds;
        UpdateMobilityRoverPose(*Result, false);
    }
}

bool ARFPreviewScene::MatchesLiveMobilityPose(const FRFMobilityFrame& Frame) const
{
    const auto World = GetFrameCarrierWorld(Frame);
    if (!World || !World->Equals(GetMobilityRoverAntennaWorld(), 2.)) return false;
    const auto* Carrier = GetMobilityCarrier();
    if (!Carrier || !(Carrier->bTransmitter ? Backend->SupportsTransmitterAim() : Backend->SupportsReceiverAim())) return true;
    if (!Frame.CarrierAim) return false;
    const auto Aim = GetEffectiveAim(*Carrier, Carrier->Aim, MobilityRover->GetActorQuat());
    return FMath::Abs(FMath::FindDeltaAngleDegrees(Aim.AzimuthDegrees, Frame.CarrierAim->AzimuthDegrees)) < .25
        && FMath::Abs(Aim.ElevationDegrees - Frame.CarrierAim->ElevationDegrees) < .25;
}

void ARFPreviewScene::PauseLiveMobility(const FRFMobilityFrame* Frame)
{
    if (bMobilityDrivePaused) return;
    LockedMobilityRevision = MobilityDisplayRevision();
    bMobilityDrivePaused = true;
    bPausedMobilityRequestSent = false;
    RecordMobilityRoverPose(true);
    if (IsValid(MobilityRover)) MobilityRover->SetMotionAnimationActive(false);
    if (Frame && MatchesLiveMobilityPose(*Frame))
    {
        LockMobilityFrame(*Frame, LockedMobilityRevision);
        return;
    }
    LockedMobilityFrame.Reset();
    MobilityPathInspection.Reset();
    if (bUseBackend && bShowPaths) MobilityRoverNotice = TEXT("正在计算暂停位置");
}

void ARFPreviewScene::LockMobilityFrame(const FRFMobilityFrame& Frame, int32 Revision)
{
    LockedMobilityFrame = Frame;
    LockedMobilityFrame->TimeSeconds = LiveCarrierPose.TimeSeconds;
    LockedMobilityFrame->DistanceCm = LiveCarrierPose.DistanceCm;
    LockedMobilityFrame->PoseSequence = LiveCarrierPose.Sequence;
    LockedMobilityRevision = Revision;
    MobilityRoverNotice.Reset();
}

void ARFPreviewScene::ClearMobilityPathSelection()
{
    if (bMobilityPathPulse) StopPathPulse();
    if (!MobilityPathInspection) return;
    MobilityPathInspection.Reset();
    RenderMobilityFrame();
}

void ARFPreviewScene::SetMobilityViewActive(bool Active)
{
    if (bMobilityViewActive == Active) return;
    StopPathPulse();
    ClearPathInteractions();
    if (!Active && bMobilityDriving) PauseMobilityForAnalysis();
    bMobilityViewActive = Active;
    if (!Active)
    {
        bMobilityPlaying = false;
        bEditingMobilityRoute = false;
        MobilityPathInspection.Reset();
        BlockedMobilityRoutePoint.Reset();
        if (!bMobilityDriving) RestoreMobilityPose();
        ReturnToOverview();
    }
    if (Active && GetMobilityCarrier())
    {
        if (bMobilityDriving) SetMobilityCameraView(PreferredMobilityCamera, false);
        else SelectMobilityCarrier(FString(MobilityCarrierId));
    }
    RebuildMobilityRoute();
    RenderMobilityFrame();
    ApplyPathVisibility();
    UpdateComputationLayers();
}

void ARFPreviewScene::PauseMobilityForAnalysis()
{
    if (bMobilityDriving)
    {
        if (bMobilityDrivePaused) return;
        PauseLiveMobility(GetMobilityDisplayFrame());
    }
    else if (bMobilityPlaying)
        SeekMobilitySample(MobilityFrameIndex);
    else return;
    RenderMobilityFrame();
}

void ARFPreviewScene::ComputeMobilityAnalysis()
{
    if (!bMobilityDriving || !bUseBackend || !Backend->IsConnected || Backend->IsBusy || bSceneSwitchPending) return;
    PauseMobilityForAnalysis();
    if (!bShowPaths) TogglePaths();
    if (!LockedMobilityFrame) bPausedMobilityRequestSent = false;
}

bool ARFPreviewScene::AddMobilityWaypoint(const FVector& LocalPosition)
{
    const auto* Carrier = GetMobilityCarrier();
    if (!Carrier || bSceneSwitchPending || bMobilityDriving || Backend->IsMobilityBusy || MobilityRoute.Num() >= MaxMobilityAnchors
        || LocalPosition.ContainsNaN() || !IsReceiverAllowed(LocalPosition)) return false;
    if (MobilityRouteScene != ActiveSceneKey) ClearMobilityRoute();
    if (!MobilityRoute.IsEmpty())
    {
        if (MobilityRoute.Last().Equals(LocalPosition, 5)) return false;
        const FVector MountOffset(0, 0, ARFMobileRover::AntennaHeight(Carrier->Carrier));
        const FTransform Scene = GetActorTransform();
        const FVector From = Scene.TransformPosition(MobilityRoute.Last()) - MountOffset;
        const FVector To = Scene.TransformPosition(LocalPosition) - MountOffset;
        FVector BlockedAt;
        if (!CanFollowCarrierLeg(Carrier->Carrier, From, To, (To - From).Rotation().Yaw, BlockedAt))
        {
            BlockedMobilityRoutePoint = BlockedAt;
            MobilityRoverNotice = TEXT("路线在标记处受阻");
            return false;
        }
    }
    BlockedMobilityRoutePoint.Reset();
    MobilityRoverNotice.Reset();
    MobilityRoute.Add(LocalPosition);
    MobilityRecordedHeadings.Reset();
    MobilityTrajectory = {};
    MotionOnlyMobility = {};
    SaveMobilityRoute();
    ResetMobilityPlayback();
    RebuildMobilityRoute();
    return true;
}

void ARFPreviewScene::RemoveMobilityWaypoint()
{
    if (MobilityRoute.IsEmpty() || bMobilityDriving || Backend->IsMobilityBusy) return;
    BlockedMobilityRoutePoint.Reset();
    MobilityRoverNotice.Reset();
    MobilityRoute.Pop();
    if (!MobilityRecordedHeadings.IsEmpty()) MobilityRecordedHeadings.Pop();
    MobilityTrajectory = {};
    MotionOnlyMobility = {};
    SaveMobilityRoute();
    ResetMobilityPlayback();
    RebuildMobilityRoute();
}

void ARFPreviewScene::ClearMobilityRoute()
{
    if (bMobilityDriving || (Backend->IsMobilityBusy && MobilityRouteScene == ActiveSceneKey)) return;
    BlockedMobilityRoutePoint.Reset();
    MobilityRoverNotice.Reset();
    MobilityRouteScene = ActiveSceneKey;
    MobilityRoute.Reset();
    MobilityRecordedHeadings.Reset();
    MobilityTrajectory = {};
    MotionOnlyMobility = {};
    SaveMobilityRoute();
    ResetMobilityPlayback();
    RebuildMobilityRoute();
}

void ARFPreviewScene::ChangeMobilitySpeed(double Value)
{
    if (!FMath::IsFinite(Value) || Value <= 0 || Value == MobilitySpeedKmh || bMobilityDriving || Backend->IsMobilityBusy) return;
    MobilitySpeedKmh = Value;
    SaveMobilityRoute();
    ResetMobilityPlayback();
}

void ARFPreviewScene::SetMobilitySampleSpacing(double Meters)
{
    if (!FMath::IsFinite(Meters) || Meters < 0. || bMobilityDriving || Backend->IsMobilityBusy
        || Meters == MobilitySampleSpacingMeters) return;
    MobilitySampleSpacingMeters = Meters;
    if (MobilityTrajectory.IsRecorded())
    {
        const auto& End = MobilityTrajectory.Poses.Last();
        const int32 Count = Meters > 0. ? FMath::Clamp(FMath::CeilToInt(FMath::Max(
            End.DistanceCm * .01 / Meters, End.TimeSeconds / 2.)) + 1, 2, MaxMobilitySamples) : MaxMobilitySamples;
        MobilityTrajectory.SelectSamples(Count);
        RebuildRecordedMobilitySamples();
        SaveMobilityRoute();
    }
    ResetMobilityPlayback();
}

void ARFPreviewScene::SetMobilityAllTransmitters(bool All)
{
    if (All == bMobilityAllTransmitters || bMobilityDriving || Backend->IsMobilityBusy) return;
    bMobilityAllTransmitters = All;
    ResetMobilityPlayback();
}

void ARFPreviewScene::ToggleMobilityPathLayer()
{
    TogglePaths();
}

void ARFPreviewScene::ToggleMobilityCoverageLayer()
{
    if (bUseBackend) ToggleCoverage();
}

void ARFPreviewScene::RefreshMobilityCoverage()
{
    if (!bUseBackend || bSceneSwitchPending || Backend->IsBusy) return;
    if (bMobilityDriving && IsMobileTransmitter()) CommitMobilityPose();
    bShowCoverage = true;
    UpdateComputationLayers();
    Backend->RequestCoverage(false);
}

int32 ARFPreviewScene::GetMobilityVehicleCoverageCell() const
{
    if (!CanInspectCoverage()) return INDEX_NONE;
    if (const auto* Rx = FindAntenna(SelectedReceiverId))
        return FindCoverageCell(RFBackendProtocol::ToBackendMeters(GetAntennaWorld(*Rx)));
    return INDEX_NONE;
}

void ARFPreviewScene::ResetMobilityPlayback()
{
    OpenMobilityRunData.Reset();
    OpenMobilityRunFile.Reset();
    Backend->ClearMobilityResult();
    MobilityPathInspection.Reset();
    MobilityFrameIndex = 0;
    MobilityTimeSeconds = 0;
    bMobilityPlaying = false;
    if (bMobilityViewActive) RenderMobilityFrame();
}

void ARFPreviewScene::CalculateMobility()
{
    const auto* Carrier = GetMobilityCarrier();
    if (!Carrier || bSceneSwitchPending || bMobilityDriving || !bUseBackend || MobilityRouteScene != ActiveSceneKey || Backend->IsBusy) return;
    TArray<FVector> Samples = BuildMobilitySamples();
    if (Samples.Num() < 2) return;
    bool bRequested = false;
    if (Carrier->bTransmitter)
    {
        TArray<double> Headings = MobilityRecordedHeadings;
        if (Headings.Num() != Samples.Num())
        {
            Headings.Reset(Samples.Num());
            for (int32 Index = 0; Index < Samples.Num(); ++Index)
            {
                const int32 From = FMath::Min(Index, Samples.Num() - 2);
                const FVector Direction = RFBackendProtocol::ToUeCentimeters(Samples[From + 1] - Samples[From]);
                Headings.Add(Direction.SizeSquared2D() > UE_SMALL_NUMBER ? Direction.Rotation().Yaw : Carrier->HeadingDegrees);
            }
        }
        TArray<FRFAntennaAim> Aims;
        for (int32 Index : MobilityTrajectory.Samples)
        {
            const FTransform Mount = MobilityTrajectory.Poses[Index].AntennaLocal * GetActorTransform();
            Aims.Add(GetEffectiveAim(*Carrier, Carrier->Aim, Mount.GetRotation()));
        }
        bRequested = Backend->RequestTransmitterMobility(MoveTemp(Samples), MoveTemp(Headings), MobilitySpeedKmh,
            Carrier->HeadingDegrees, SelectedTransmitterId, SelectedReceiverId, ActiveSceneKey, MobilityTrajectory, MoveTemp(Aims));
    }
    else bRequested = Backend->RequestMobility(MoveTemp(Samples), MobilitySpeedKmh, SelectedTransmitterId,
        SelectedReceiverId, bMobilityAllTransmitters, ActiveSceneKey, MobilityTrajectory, MobilityHandoverSettings, bMobilityAllTransmitters && bMobilitySum);
    if (!bRequested) return;
    OpenMobilityRunData.Reset();
    OpenMobilityRunFile.Reset();
    SaveAntennaLayout();
    MobilityPathInspection.Reset();
    bEditingMobilityRoute = false;
    MobilityFrameIndex = 0;
    MobilityTimeSeconds = 0;
    bMobilityPlaying = false;
    RenderMobilityFrame();
}

void ARFPreviewScene::ToggleMobilityPlayback()
{
    const auto* Result = GetMobilityResult();
    if (!bMobilityViewActive || !Result) return;
    if (bMobilityPlaying)
    {
        bMobilityPlaying = false;
        return;
    }
    if (MobilityTimeSeconds >= Result->Frames.Last().TimeSeconds) SeekMobility(0);
    ClearMobilityPathSelection();
    bMobilityPlaying = true;
}

void ARFPreviewScene::SeekMobility(double Fraction)
{
    const auto* Result = GetMobilityResult();
    if (!Result || !FMath::IsFinite(Fraction)) return;
    MobilityTimeSeconds = FMath::Clamp(Fraction, 0., 1.) * Result->Frames.Last().TimeSeconds;
    bMobilityPlaying = false;
    ClearMobilityPathSelection();
    UpdateMobility(0);
}

void ARFPreviewScene::SeekMobilitySample(int32 Index)
{
    const auto* Result = GetMobilityResult();
    if (!Result || !Result->Frames.IsValidIndex(Index)) return;
    MobilityTimeSeconds = Result->Frames[Index].TimeSeconds;
    bMobilityPlaying = false;
    ClearMobilityPathSelection();
    UpdateMobility(0);
}

void ARFPreviewScene::RebuildMobilityRoute()
{
    MobilityRouteLines->ClearInstances();
    MobilityRouteAnchors->ClearInstances();
    if (!bMobilityViewActive || IsMobilityOnboardView() || bMobilityDriving
        || bSceneSwitchPending || MobilityRouteScene != ActiveSceneKey) return;
    const float Width = FMath::Clamp(1.4f * GetPathVisualScale(), 1.4f, IsMobilityFollowView() ? 1.5f : 3.2f);
    const double AnchorScale = bEditingMobilityRoute ? .07 : .05;
    const auto* Carrier = GetMobilityCarrier();
    if (!Carrier) return;
    const double Offset = Carrier->Carrier == ERFCarrierKind::Drone ? ARFMobileRover::AntennaHeight(Carrier->Carrier)
        : ARFMobileRover::AntennaHeight(Carrier->Carrier) - 5.;
    const FVector GroundOffset = GetActorTransform().InverseTransformVector(FVector(0, 0, Offset));
    for (int32 Index = 0; Index < MobilityRoute.Num(); ++Index)
    {
        const FVector Ground = MobilityRoute[Index] - GroundOffset;
        if (Index > 0) AddSegment(MobilityRouteLines, MobilityRoute[Index - 1] - GroundOffset, Ground, Width);
        if (bEditingMobilityRoute || Index == 0 || Index == MobilityRoute.Num() - 1)
            MobilityRouteAnchors->AddInstance(FTransform(FQuat::Identity, Ground, FVector(AnchorScale)));
    }
}

FRFRenderedPathSegment ARFPreviewScene::MakeMobilityPathSegment(const FRFBackendSegment& Segment,
    const FRFMobilityFrame& Frame, bool MarkStart, float Level) const
{
    const FTransform& Transform = GetActorTransform();
    FVector Start = RFBackendProtocol::ToUeCentimeters(Segment.StartMeters);
    FVector End = RFBackendProtocol::ToUeCentimeters(Segment.EndMeters);
    if (HasMobilityRover() && ((bMobilityDriving && !bMobilityDrivePaused) || bMobilityPlaying))
    {
        if (IsMobileTransmitter() && Frame.TransmitterMeters && Segment.StartMeters.Equals(*Frame.TransmitterMeters, .02))
            Start = GetMobilityRoverAntennaWorld();
        if (!IsMobileTransmitter() && Segment.EndMeters.Equals(Frame.ReceiverMeters, .02))
            End = GetMobilityRoverAntennaWorld();
    }
    return {Transform.InverseTransformPosition(Start), Transform.InverseTransformPosition(End),
        FRFPathDisplay::Classify(Segment, Segment.StartMeters, Frame.ReceiverMeters), MarkStart, Level};
}

void ARFPreviewScene::RenderMobilityFrame()
{
    for (const auto& Lines : MobilityPathLines) Lines->ClearInstances();
    MobilityFocusedPathLines->ClearInstances();
    MobilityFocusedPathPoints->ClearInstances();
    if (bMobilityViewActive) ClearPathInteractions();

    MobilityDrawnPathLegs.Reset();
    MobilityVisiblePathIndices.Reset();
    MobilityInspectablePathIndices.Reset();
    ++MobilityPathDrawRevision;
    MobilityReceiverMarker->ClearInstances();
    LastMobilityDrawnAntenna = GetMobilityRoverAntennaWorld();
    const auto* Frame = GetMobilityDisplayFrame();
    RenderedMobilityFrame = Frame ? MobilityFrameIndex : INDEX_NONE;
    RenderedMobilityRevision = Frame ? MobilityDisplayRevision() : INDEX_NONE;
    bRenderedMobilityDriving = bMobilityDriving;
    BuildAntennas();
    ApplyPathVisibility();
    if (!Frame || !bShowPaths || Frame->Segments.IsEmpty()) return;
    const FTransform& Transform = GetActorTransform();
    if (!IsMobilityOnboardView())
        if (const auto World = GetFrameCarrierWorld(*Frame))
            MobilityReceiverMarker->AddInstance(FTransform(FQuat::Identity, Transform.InverseTransformPosition(*World), FVector(.045)));

    const bool bDeviceView = UsesMobilityDeviceCamera();
    const bool bReplay = !bMobilityDriving;
    const float Scale = GetPathVisualScale();
    const float Width = bDeviceView ? FMath::Min(Scale * 1.1f, bReplay ? 1.05f : 2.1f)
        : FMath::Min(Scale * 2.45f, 11.f) * (bReplay ? .67f : 1.f);
    const float Brightness = bReplay ? .43f : (bDeviceView ? .68f : 1.f);
    const double ContactScale = FMath::Clamp(Scale * .052, .04, .14) * (bDeviceView || bReplay ? .60 : 1.);
    const int32 Focus = IsMobilityPathInspectionCurrent() ? MobilityPathInspection->PathIndex : INDEX_NONE;
    const auto AddLine = [&](const FRFRenderedPathSegment& Segment, int32 PathIndex)
    {
        if (!IsPathTypeEnabled(Segment.Type) || Segment.Start.ContainsNaN() || Segment.End.ContainsNaN()
            || Segment.Start.Equals(Segment.End)) return;
        const bool bSelected = PathIndex != INDEX_NONE && PathIndex == Focus;
        auto* Lines = bSelected ? MobilityFocusedPathLines.Get() : MobilityPathLines[static_cast<int32>(Segment.Type)].Get();
        const float LineWidth = Width * (bSelected ? 1.52f : FMath::Lerp(.54f, 1.30f, Segment.SignalLevel));
        auto Color = bSelected ? FMath::Lerp(FRFPathDisplay::Color(Segment.Type), FLinearColor::White, .18f) * 2.05f
            : FRFPathDisplay::SignalColor(Segment.Type, Segment.SignalLevel) * (Focus == INDEX_NONE ? 1.f : .52f);
        if (bReplay && !bSelected) Color = Color.Desaturate(.20f);
        Color *= Brightness;
        AddColoredSegment(Lines, Segment.Start, Segment.End, LineWidth, Color);
        MobilityDrawnPathLegs.Add({Segment.Start, Segment.End, PathIndex});
        if (bSelected && Segment.MarkStart)
            AddColoredInstance(MobilityFocusedPathPoints,
                FTransform(FQuat::Identity, Segment.Start, FVector(ContactScale)), Color);
    };

    if (Frame->Paths.IsEmpty())
    {
        for (const auto& Segment : Frame->Segments)
            AddLine(MakeMobilityPathSegment(Segment, *Frame, false, FRFPathDisplay::SignalLevel({})), INDEX_NONE);
        return;
    }
    int32 First = INDEX_NONE;
    for (int32 Index = 0; Index < Frame->Paths.Num(); ++Index)
    {
        const auto& Span = Frame->Paths[Index];
        const auto& Path = Span.Path;
        if (!Path.HasSegments(Frame->Segments.Num())) continue;
        const auto Segments = MakeArrayView(Frame->Segments.GetData() + Path.FirstSegment, Path.SegmentCount);
        if (!Algo::AnyOf(Segments, [&](const FRFBackendSegment& Segment)
        {
            return !Segment.StartMeters.Equals(Segment.EndMeters)
                && IsPathTypeEnabled(FRFPathDisplay::Classify(Segment, Segment.StartMeters, Frame->ReceiverMeters));
        })) continue;
        MobilityInspectablePathIndices.Add(Index);
        if (Span.HasDelay && Path.DelayNs > 0.
            && (First == INDEX_NONE || Path.DelayNs < Frame->Paths[First].Path.DelayNs)) First = Index;
    }
    MobilityInspectablePathIndices.StableSort([Frame](int32 A, int32 B)
    {
        return Frame->Paths[A].RankingPower() > Frame->Paths[B].RankingPower();
    });
    const int32 Limit = bDeviceView ? 8 : 12;
    const auto Draw = [&](int32 Index)
    {
        const auto& Span = Frame->Paths[Index];
        const auto& Path = Span.Path;
        const float Level = FRFPathDisplay::SignalLevel(Span.HasPower ? TOptional<double>(Path.ReceivedPowerDbm) : TOptional<double>());
        const int32 Before = MobilityDrawnPathLegs.Num();
        TArray<FRFRenderedPathSegment, TInlineAllocator<16>> Contacts;
        for (int32 Offset = 0; Offset < Path.SegmentCount; ++Offset)
        {
            const auto Segment = MakeMobilityPathSegment(Frame->Segments[Path.FirstSegment + Offset], *Frame, Offset > 0, Level);
            AddLine(Segment, Index);
            if (Index == Focus) Contacts.Add(Segment);
        }
        if (bMobilityViewActive && Index == Focus) BuildPathInteractions(MakeArrayView(Contacts));
        if (MobilityDrawnPathLegs.Num() > Before) MobilityVisiblePathIndices.Add(Index);
    };
    const int32 Priority = Focus != INDEX_NONE ? Focus : First;
    if (MobilityInspectablePathIndices.Contains(Priority)) Draw(Priority);
    for (const int32 Index : MobilityInspectablePathIndices)
    {
        if (MobilityVisiblePathIndices.Num() >= Limit) break;
        if (Index != Priority) Draw(Index);
    }
}

void ARFPreviewScene::UpdateMobilityDrivingPreview()
{
    if (const auto* Carrier = GetMobilityCarrier(); Carrier && bUseBackend)
    {
        const bool bFollowRx = !Carrier->bTransmitter && Backend->GetCoverageSettings().bFollowReceiver;
        const FVector Position = RFBackendProtocol::ToBackendMeters((LiveCarrierPose.AntennaLocal * GetActorTransform()).GetLocation());
        const bool bHeightChanged = bFollowRx && FMath::Abs(Backend->GetCoveragePlaneZMeters() - Position.Z) >= .10;
        if (bShowCoverage && (Carrier->bTransmitter || bHeightChanged)
            && (bMobilityDrivePaused || FPlatformTime::Seconds() - LastMobilityMotionSeconds > .75))
            CommitMobilityPose();
        if (bShowPaths && (!bMobilityDrivePaused || !LockedMobilityFrame))
        {
            const FQuat Attitude = (LiveCarrierPose.AntennaLocal * GetActorTransform()).GetRotation();
            const auto* Preview = Backend->GetMobilityPreview();
            if (bMobilityDrivePaused && Preview && MatchesLiveMobilityPose(*Preview))
            {
                LockMobilityFrame(*Preview, Backend->GetMobilityPreviewRevision());
            }
            else if ((!bMobilityDrivePaused || !bPausedMobilityRequestSent) && (!Preview || !MatchesLiveMobilityPose(*Preview)))
            {
                bPausedMobilityRequestSent = Backend->RequestMobilityPreview(Position, Carrier->bTransmitter,
                    Attitude.Rotator().Yaw, GetEffectiveAim(*Carrier, Carrier->Aim, Attitude),
                    LiveCarrierPose.Sequence, LiveCarrierPose.TimeSeconds, LiveCarrierPose.DistanceCm, bMobilityDrivePaused);
            }
        }
    }
    const int32 Revision = GetMobilityDisplayFrame() ? MobilityDisplayRevision() : INDEX_NONE;
    if (Revision != RenderedMobilityRevision || !bRenderedMobilityDriving
        || (Revision != INDEX_NONE && !bMobilityDrivePaused
            && !LastMobilityDrawnAntenna.Equals(GetMobilityRoverAntennaWorld(), 1.))) RenderMobilityFrame();
}

void ARFPreviewScene::UpdateMobility(float DeltaSeconds)
{
    if (bSceneSwitchPending) return;
    if (!bMobilityViewActive) return;
    if (bUsePx4Bridge && Px4Bridge)
    {
        Px4Bridge->Poll();
        if (Px4Bridge->HasFreshPose() && MobilityRover && GetMobilityCarrier())
        {
            if (!bPx4BaseSet)
            {
                Px4BaseLocation = MobilityRover->GetActorLocation();
                Px4BaseYaw = MobilityRover->GetActorRotation().Yaw;
                Px4BasePoseYaw = Px4Bridge->Yaw;
                bPx4BaseSet = true;
            }
            const FVector LocalOffset(Px4Bridge->DX, Px4Bridge->DY, Px4Bridge->DZ);
            const FVector WorldOffset = GetActorTransform().TransformVectorNoScale(LocalOffset);
            FVector Loc = Px4BaseLocation + WorldOffset;
            // 防止模型沉入地面：向下探测场景地表，若低于地表则抬回地表
            FHitResult GroundHit;
            if (GetWorld() && GetWorld()->LineTraceSingleByChannel(GroundHit,
                FVector(Loc.X, Loc.Y, Loc.Z + 5000.0), FVector(Loc.X, Loc.Y, Loc.Z - 5000.0),
                RFCarrierCollisionChannel))
            {
                if (Loc.Z < GroundHit.ImpactPoint.Z)
                {
                    Loc.Z = GroundHit.ImpactPoint.Z;
                }
            }
            const double Yaw = Px4BaseYaw + (Px4Bridge->Yaw - Px4BasePoseYaw);
            MobilityRover->SetCarrierPose(FTransform(FRotator(0.0, Yaw, 0.0), Loc), true);
            return;
        }
    }
    if (bMobilityDriving)
    {
        UpdateMobilityDrivingPreview();
        return;
    }
    const auto* Result = GetMobilityResult();
    if (!Result)
    {
        bMobilityPlaying = false;
        if (RenderedMobilityRevision != INDEX_NONE) RenderMobilityFrame();
        return;
    }
    const bool WasPlaying = bMobilityPlaying;
    if (WasPlaying)
    {
        MobilityTimeSeconds = FMath::Min(MobilityTimeSeconds + DeltaSeconds, Result->Frames.Last().TimeSeconds);
        if (MobilityTimeSeconds >= Result->Frames.Last().TimeSeconds) bMobilityPlaying = false;
    }
    MobilityFrameIndex = 0;
    while (MobilityFrameIndex + 1 < Result->Frames.Num())
    {
        const auto& Current = Result->Frames[MobilityFrameIndex];
        const auto& Next = Result->Frames[MobilityFrameIndex + 1];
        // Match the A3 service interval even when the next solve sample is already closer.
        const double Boundary = Result->Handover && Current.ServingTxId != Next.ServingTxId
            ? Next.TimeSeconds : (Current.TimeSeconds + Next.TimeSeconds) * .5;
        if (Boundary > MobilityTimeSeconds) break;
        ++MobilityFrameIndex;
    }
    if (WasPlaying || MobilityFrameIndex != RenderedMobilityFrame || RenderedMobilityRevision != MobilityDisplayRevision()
        || DeltaSeconds <= 0.f)
        UpdateMobilityRoverPose(*Result, DeltaSeconds > 0.f && WasPlaying);
    const auto* Display = GetMobilityDisplayFrame();
    if ((Display ? MobilityFrameIndex : INDEX_NONE) != RenderedMobilityFrame
        || (Display ? MobilityDisplayRevision() : INDEX_NONE) != RenderedMobilityRevision
        || (Display && WasPlaying && !LastMobilityDrawnAntenna.Equals(GetMobilityRoverAntennaWorld(), 1.))) RenderMobilityFrame();
}

void ARFPreviewScene::SendPx4Command(const FString& Cmd, float Value)
{
    if (!Px4Bridge)
    {
        return;
    }
    FString Json;
    if (Cmd == TEXT("takeoff"))
    {
        Json = FString::Printf(TEXT("{\"cmd\":\"takeoff\",\"height\":%.2f}"), Value > 0.f ? Value : 2.0f);
    }
    else
    {
        Json = FString::Printf(TEXT("{\"cmd\":\"%s\"}"), *Cmd);
    }
    Px4Bridge->SendCommand(Json);
}

void ARFPreviewScene::SendPx4Move(float Dx, float Dy, float Dz)
{
    if (!Px4Bridge)
    {
        return;
    }
    const FString Json = FString::Printf(TEXT("{\"cmd\":\"move\",\"dx\":%.1f,\"dy\":%.1f,\"dz\":%.1f}"), Dx, Dy, Dz);
    Px4Bridge->SendCommand(Json);
}

void ARFPreviewScene::SendPx4Route()
{
    if (!Px4Bridge || MobilityRoute.Num() == 0)
    {
        return;
    }
    const FTransform SceneT = GetActorTransform();
    const FVector BaseWorld = bPx4BaseSet ? Px4BaseLocation
        : (MobilityRover ? MobilityRover->GetActorLocation() : SceneT.TransformPosition(MobilityRoute[0]));
    const FVector BaseLocal = SceneT.InverseTransformPosition(BaseWorld);
    const double Mount = ARFMobileRover::AntennaHeight(ERFCarrierKind::Drone);

    FString Points;
    for (int32 i = 0; i < MobilityRoute.Num(); ++i)
    {
        const FVector Rel = MobilityRoute[i] - BaseLocal - FVector(0.0, 0.0, Mount);
        if (i > 0)
        {
            Points += TEXT(",");
        }
        Points += FString::Printf(TEXT("[%.1f,%.1f,%.1f]"), Rel.X, Rel.Y, Rel.Z);
    }
    const FString Json = FString::Printf(TEXT("{\"cmd\":\"route\",\"points\":[%s]}"), *Points);
    Px4Bridge->SendCommand(Json);
}

FString ARFPreviewScene::GetPx4Status() const
{
    if (!Px4Bridge)
    {
        return TEXT("PX4 bridge: not initialized");
    }
    if (!Px4Bridge->bRunning)
    {
        return TEXT("PX4 bridge: ") + Px4Bridge->LastError;
    }
    if (!Px4Bridge->HasFreshPose())
    {
        return TEXT("PX4: waiting for pose...");
    }
    return FString::Printf(TEXT("PX4: %s  %d%%  seq=%d"), *Px4Bridge->Mode, Px4Bridge->Battery, Px4Bridge->Sequence);
}

void ARFPreviewScene::TogglePx4ManualControl()
{
    bPx4ManualControl = !bPx4ManualControl;
    if (!bPx4ManualControl && Px4Bridge)
    {
        Px4Bridge->SendCommand(TEXT("{\"cmd\":\"vel_stop\"}"));
    }
}

void ARFPreviewScene::UpdatePx4ManualControl(float DeltaSeconds)
{
    if (!bPx4ManualControl || !Px4Bridge)
    {
        return;
    }
    APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC)
    {
        return;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now - LastPx4VelSendSeconds < 0.05)
    {
        return;
    }
    LastPx4VelSendSeconds = Now;

    const float Fwd = (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f);
    const float Right = (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f);
    const float Yaw = (PC->IsInputKeyDown(EKeys::E) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::Q) ? 1.f : 0.f);
    const float Up = (PC->IsInputKeyDown(EKeys::R) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::F) ? 1.f : 0.f);

    const float Speed = 2.0f;
    const float YawRate = 45.f;
    const float Climb = 1.5f;
    const FString Json = FString::Printf(TEXT("{\"cmd\":\"vel\",\"f\":%.2f,\"r\":%.2f,\"d\":%.2f,\"y\":%.2f}"),
        Fwd * Speed, Right * Speed, -Up * Climb, Yaw * YawRate);
    Px4Bridge->SendCommand(Json);
}
