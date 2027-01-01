#include "RFPreviewScene.h"
#include "RFBackendClientComponent.h"
#include "RFBackendProtocol.h"
#include "RFInterfaceTheme.h"
#include "Algo/BinarySearch.h"
#include "InputCoreTypes.h"
#if WITH_EDITOR
#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "IDesktopPlatform.h"
#endif

bool ARFPreviewHUD::InspectMobilityViewport(const FVector2D& Pixel)
{
    const auto* Controller = Cast<ARFPreviewController>(PlayerOwner);
    auto* Scene = Controller ? Controller->GetDemoScene() : nullptr;
    if (!Scene || !UsesMobilityContext() || bImmersive || !InWorldViewport(Pixel / UiScale) || GetHitBoxAtCoordinates(Pixel)) return false;
    auto& Demo = *Scene;
    if (Demo.IsPathPulsePlaying()) return true;
    if (Demo.bEditingMobilityRoute)
    {
        FVector Origin, Direction;
        if (Controller->DeprojectScreenPositionToWorld(Pixel.X, Pixel.Y, Origin, Direction))
            Demo.AddMobilityGroundWaypoint(Origin, Direction);
        return true;
    }
    if (!bMobilityCoveragePicking)
    {
        auto Candidates = Demo.FindMobilityPathsAtScreen(*Controller, Pixel, 9.f * UiScale);
        if (Candidates.Num() > 1)
        {
            OpenPathChoice(Demo, MoveTemp(Candidates), Pixel, true);
            return true;
        }
        if (Candidates.Num() == 1 && PickMobilityPath(Demo, Candidates[0])) return true;
        const FString ObjectId = Demo.FindCarrierAtScreen(*Controller, Pixel);
        if (!ObjectId.IsEmpty())
        {
            InspectObject(Demo, ObjectId);
            return true;
        }
    }
    const int32 Cell = Demo.FindCoverageCellAtScreen(*Controller, Pixel);
    ClearMobilityInspection(Demo);
    if (Cell != INDEX_NONE)
    {
        Demo.PauseMobilityForAnalysis();
        bAntennaInspectorOpen = false;
        SetWorkspaceSettings(Demo, false);
        MobilityPinnedCell = Cell;
        MobilityPinnedCoverageGeneration = Demo.Backend->GetCoverageResultGeneration();
        MobilityPinnedCoverageTx = Demo.Backend->CoverageResult.SelectedTransmitterId;
    }
    return true;
}

bool ARFPreviewHUD::HandleMobilityScrub(ARFPreviewScene& Demo, APlayerController& Controller)
{
    if (!IsMobilityPage()) return false;
    if (Controller.WasInputKeyJustPressed(EKeys::Escape))
    {
        if (Demo.bEditingMobilityRoute) Demo.bEditingMobilityRoute = false;
        else if (bMobilityCoveragePicking) bMobilityCoveragePicking = false;
        ClearMobilityInspection(Demo);
    }
    if (Controller.WasInputKeyJustPressed(EKeys::SpaceBar)) Demo.ToggleMobilityPlayback();
    if (!Controller.IsInputKeyDown(EKeys::LeftMouseButton)) bMobilityScrubbing = false;
    if (!bMobilityScrubbing || !MobilityScrubBounds.bIsValid) return false;
    float X = 0, Y = 0;
    if (Controller.GetMousePosition(X, Y))
        SeekMobilityAtPlot(Demo, X);
    return true;
}

void ARFPreviewHUD::SeekMobilityAtPlot(ARFPreviewScene& Demo, float PixelX) const
{
    const auto* Track = Demo.GetMobilityResult();
    if (!Track || Track->Frames.IsEmpty() || !MobilityScrubBounds.bIsValid) return;
    const double Fraction = FMath::Clamp((PixelX / UiScale - MobilityScrubBounds.Min.X) / MobilityScrubBounds.GetSize().X, 0., 1.);
    const double Time = Fraction * Track->Frames.Last().TimeSeconds;
    int32 Index = Algo::LowerBoundBy(Track->Frames, Time, &FRFMobilityFrame::TimeSeconds);
    Index = FMath::Min(Index, Track->Frames.Num() - 1);
    if (Index > 0 && Time - Track->Frames[Index - 1].TimeSeconds < Track->Frames[Index].TimeSeconds - Time)
        --Index;
    Demo.SeekMobilitySample(Index);
}

bool ARFPreviewHUD::FinishMobilityDrive(ARFPreviewScene& Demo)
{
    if (!Demo.IsMobilityDriving()) return false;
    Demo.FinishMobilityDriving();
    ClearMobilityInspection(Demo);
    bMobilityRouteWorkspace = Demo.MobilityRoute.Num() >= 2;
    return true;
}

bool ARFPreviewHUD::HandleMobilityControl(FName Id, ARFPreviewScene& Demo)
{
    if (Id == TEXT("MobilityDrive") && Demo.IsMobilityDriving() && Demo.IsMobilityInspectionPaused())
    {
        StartCarrierControl(Demo, Demo.GetMobilityCarrierId());
        return true;
    }
    if (Id == TEXT("MobilityFinish") && Demo.IsMobilityDriving())
    {
        FinishMobilityDrive(Demo);
        SetMobilityPage(true);
        SetWorkspaceSettings(Demo, true);
        return true;
    }
    if (!UsesMobilityContext()) return false;
    if (Id == TEXT("Px4Takeoff")) { Demo.SendPx4Command(TEXT("takeoff"), 2.0f); return true; }
    if (Id == TEXT("Px4Land")) { Demo.SendPx4Command(TEXT("land")); return true; }
    if (Id == TEXT("Px4Hover")) { Demo.SendPx4Command(TEXT("hover")); return true; }
    if (Id == TEXT("Px4Forward")) { Demo.SendPx4Move(0.f, -500.f, 0.f); return true; }
    if (Id == TEXT("Px4Back")) { Demo.SendPx4Move(0.f, 500.f, 0.f); return true; }
    if (Id == TEXT("Px4Manual")) { Demo.TogglePx4ManualControl(); return true; }
    if (Id == TEXT("Px4FlyRoute")) { Demo.SendPx4Route(); return true; }
    if (Id == TEXT("HandoverSettings"))
    {
        bHandoverSettingsOpen = !bHandoverSettingsOpen && CanConfigureHandover(Demo);
        ResetConfigurationInput();
    }
    else if (Id == TEXT("HandoverDefaults"))
    {
        if (CanConfigureHandover(Demo) && !Demo.Backend->IsMobilityBusy)
            Demo.MobilityHandoverSettings = {};
        LinkAnalysisInputError.Reset();
    }
    else if (Id == TEXT("MobilityExecution")) bMobilityExecutionOpen = !bMobilityExecutionOpen;
    else if (Id == TEXT("MobilityManual") || Id == TEXT("MobilityReplay"))
    {
        const bool SelectReplay = Id == TEXT("MobilityReplay");
        if (SelectReplay && Demo.IsMobilityDriving())
        {
            RequestRunChange(Demo, ERunChange::Route);
            return true;
        }
        if (!SelectReplay)
        {
            Demo.bMobilityPlaying = false;
            Demo.bEditingMobilityRoute = false;
        }
        if (bMobilityRouteWorkspace != SelectReplay) ClearMobilityInspection(Demo);
        bMobilityRouteWorkspace = SelectReplay;
    }
    else if (Id == TEXT("MobilityDrive"))
    {
        if (Demo.IsMobilityDriving()) Demo.ToggleMobilityDrivingPause();
        else if (Demo.BeginMobilityDriving())
        {
            ClearMobilityInspection(Demo);
            bMobilityRouteWorkspace = false;
            bAntennaInspectorOpen = false;
        }
    }
    else if (Id == TEXT("MobilityPulse")) Demo.ToggleMobilityPathPulse();
    else if (Id == TEXT("StopMobilityPulse") && Demo.IsPathPulsePlaying())
    {
        if (Demo.IsSelectedPathDemoPlaying()) Demo.ToggleSelectedMobilityPathDemo();
        else Demo.ToggleMobilityPathPulse();
    }
    else if (Id == TEXT("MobilityPathDemo")) Demo.ToggleSelectedMobilityPathDemo();
    else if (Id == TEXT("MobilityExport")) Demo.ExportMobilitySamples();
#if WITH_EDITOR
    else if (Id == TEXT("MobilityImportFlight"))
    {
        if (auto* Desktop = FDesktopPlatformModule::Get())
        {
            TArray<FString> Files;
            if (Desktop->OpenFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr),
                TEXT("导入飞行轨迹"), FPaths::ProjectSavedDir(), TEXT(""), TEXT("飞行轨迹 JSON (*.json)|*.json"), 0, Files)
                && Files.Num() == 1) Demo.ImportMobilityTrajectory(Files[0]);
        }
    }
#endif
    else if (Id == TEXT("MobilityEditRoute"))
    {
        if (Demo.IsMobilityDriving())
        {
            RequestRunChange(Demo, ERunChange::Route);
            return true;
        }
        SetMobilityPage(true);
        bMobilityRouteWorkspace = true;
        SetWorkspaceSettings(Demo, true);
    }
    else if (Id == TEXT("MobilityPathSettings") || Id == TEXT("MobilityCoverageSettings") || Id == TEXT("MobilityTaskSettings"))
    {
        const auto Requested = Id == TEXT("MobilityTaskSettings") ? EMobilitySettings::Task
            : Id == TEXT("MobilityPathSettings") ? EMobilitySettings::Paths : EMobilitySettings::Coverage;
        SetWorkspaceSettings(Demo, true);
        MobilitySettings = Requested;
        ResetConfigurationInput();
        bPathSamplesOpen = false;
        bCandidateCapacityOpen = false;
    }
    else if (Id == TEXT("MobilityCoveragePicking"))
    {
        const bool Enable = !bMobilityCoveragePicking;
        ClearMobilityInspection(Demo);
        bMobilityCoveragePicking = Enable;
    }
    else if (Id == TEXT("MobilityCoverageRefresh")) Demo.RefreshMobilityCoverage();
    else if (Id == TEXT("MobilityOverview")) Demo.SetMobilityOnboardView(false);
    else if (Id == TEXT("MobilityOnboard")) Demo.SetMobilityOnboardView(true);
    else if (Id == TEXT("MobilityFollow")) Demo.SetMobilityCameraView(ERFMobilityCameraView::Follow);
    else if (Id == TEXT("MobilityShowPaths"))
    {
        Demo.ToggleMobilityPathLayer();
        if (!Demo.ShowsMobilityPaths()) bMobilityPathListOpen = false;
    }
    else if (Id == TEXT("MobilityShowCoverage"))
    {
        Demo.ToggleMobilityCoverageLayer();
        if (!Demo.ShowsMobilityCoverage())
        {
            MobilityPinnedCell = INDEX_NONE;
            bMobilityInspectVehicleCoverage = false;
            bMobilityCoveragePicking = false;
        }
    }
    else if (Id == TEXT("MobilityPathList"))
    {
        if (!Demo.ShowsMobilityPaths()) return true;
        const bool Open = !bMobilityPathListOpen;
        ClearMobilityInspection(Demo);
        bMobilityPathListOpen = Open;
        if (Open)
        {
            SetWorkspaceSettings(Demo, false);
            bAntennaInspectorOpen = false;
        }
    }
    else if (Id == TEXT("MobilityVehicleCoverage"))
    {
        if (!Demo.CanInspectCoverage()) return true;
        const bool Open = !bMobilityInspectVehicleCoverage;
        ClearMobilityInspection(Demo);
        bMobilityInspectVehicleCoverage = Open;
        if (Open)
        {
            SetWorkspaceSettings(Demo, false);
            bAntennaInspectorOpen = false;
        }
    }
    else if (Id == TEXT("MobilityInspectClose")) ClearMobilityInspection(Demo);
    else if (Id == TEXT("MobilityInspectPrev") || Id == TEXT("MobilityInspectNext"))
        MobilityInspectorOffset = FMath::Clamp(MobilityInspectorOffset + (Id == TEXT("MobilityInspectPrev") ? -1 : 1),
            0, MobilityInspectorMaxOffset);
    else if (Id == TEXT("MobilityDraw"))
    {
        if (!Demo.Backend->IsMobilityBusy && !Demo.IsMobilityDriving())
        {
            Demo.SetMobilityCameraView(ERFMobilityCameraView::Overview, false);
            Demo.bMobilityPlaying = false;
            ClearMobilityInspection(Demo);
            Demo.bEditingMobilityRoute = !Demo.bEditingMobilityRoute;
        }
    }
    else if (Id == TEXT("MobilityAnchorRx")) Demo.AddMobilityReceiverStart();
    else if (Id == TEXT("MobilityUndo")) Demo.RemoveMobilityWaypoint();
    else if (Id == TEXT("MobilityClear")) Demo.ClearMobilityRoute();
    else if (Id == TEXT("MobilityCalculate"))
    {
        if (Demo.IsMobilityDriving() || Demo.Backend->IsBusy || Demo.bSceneSwitchPending) return true;
        bMobilityRouteWorkspace = true;
        ClearMobilityInspection(Demo);
        Demo.CalculateMobility();
        if (CanConfigureHandover(Demo) && Demo.Backend->IsMobilityBusy) bResultDockOpen = true;
    }
    else if (Id == TEXT("MobilityPlay"))
    {
        bMobilityRouteWorkspace = true;
        Demo.ToggleMobilityPlayback();
    }
    else if (Id == TEXT("MobilityStart")) Demo.SeekMobility(0);
    else if (Id == TEXT("MobilityScrub"))
    {
        float X = 0, Y = 0;
        if (MobilityScrubBounds.bIsValid && PlayerOwner && PlayerOwner->GetMousePosition(X, Y))
        {
            bMobilityScrubbing = true;
            SeekMobilityAtPlot(Demo, X);
        }
    }
    else
    {
        const FString Name = Id.ToString();
        if (Name.StartsWith(TEXT("HandoverEvent_")))
        {
            if (const auto* Track = Demo.GetMobilityResult(); Track && bMobilityRouteWorkspace)
            {
                const int32 FrameIndex = FCString::Atoi(*Name.RightChop(14));
                if (Track->Handovers.ContainsByPredicate([&](const auto& Event) { return Event.FrameIndex == FrameIndex; }))
                {
                    ClearMobilityInspection(Demo);
                    Demo.SeekMobilitySample(FrameIndex);
                }
            }
        }
        else if (Name.StartsWith(TEXT("MobilityPathRow_")))
        {
            if (bMobilityPathListOpen) PickMobilityPath(Demo, FCString::Atoi(*Name.RightChop(16)));
        }
        else return false;
    }
    return true;
}

void ARFPreviewHUD::DrawMobilitySettings(ARFPreviewScene& Demo)
{
    const auto* Client = Demo.Backend.Get();
    const bool Results = Page == EPage::MobilityResults;
    const bool Driving = Demo.IsMobilityDriving();
    const bool Editable = !Demo.bSceneSwitchPending && !Client->IsMobilityBusy && !Driving;
    const auto* Carrier = Demo.GetMobilityCarrier();
    constexpr float X = RFUI::Inset, Width = RFUI::SidebarWidth;
    const float Header = RFUI::WorkspaceTop + (Results ? 0.f : 41.f);
    const float Top = Header + 49;
    constexpr float Left = RFUI::FieldX, FieldWidth = RFUI::FieldWidth;
    if (bHandoverSettingsOpen && CanConfigureHandover(Demo))
    {
        DrawHandoverSettings(Demo, Editable);
        return;
    }
    if (Results)
    {
        TextBox(TEXT("路线记录"), X, RFUI::WorkspaceTop + 11, Width, 30, .68f, RFUI::Text, 0, true);
        const int32 Revision = Client->GetMobilityRevision() * 2 + (Client->GetMobilityResult() != nullptr ? 1 : 0);
        if (MobilityRunListScene != Demo.ActiveSceneKey || MobilityRunListRevision != Revision)
        {
            MobilityRunListScene = Demo.ActiveSceneKey;
            MobilityRunListRevision = Revision;
            MobilityRunFiles = Demo.GetMobilityRunFiles();
        }
        TArray<FChoice> Runs;
        for (const auto& File : MobilityRunFiles)
        {
            TArray<FString> Parts;
            File.ParseIntoArray(Parts, TEXT("~"));
            if (Parts.Num() == 4) Runs.Add({File, Parts[0].Mid(5, 11) + TEXT(" · ")
                + Demo.GetAntennaLabel(Parts[1]) + TEXT(" → ") + Demo.GetAntennaLabel(Parts[2])});
        }
        const FString Run = Demo.GetOpenMobilityRunFile().IsEmpty() ? TEXT("选择运行记录") : Demo.GetOpenMobilityRunFile();
        const bool bHasRecords = !Runs.IsEmpty();
        if (bHasRecords) DrawChoiceSetting(TEXT("MobilityRun"), Run, MoveTemp(Runs), X, Top + 8, Width);
        else TextBox(TEXT("计算路线后显示运行记录"), X, Top + 8, Width, 34, .56f, RFUI::Muted, 0);
        ConfigButton(TEXT("MobilityEditRoute"), TEXT("规划路线"), X, Top + 55, Width, false);
        float NoticeY = Top + 101;
#if WITH_EDITOR
        if (Carrier && Carrier->Carrier == ERFCarrierKind::Drone)
        {
            ConfigButton(TEXT("MobilityImportFlight"), TEXT("导入飞行轨迹"), X, NoticeY, Width, false);
            NoticeY += 46;
        }
#endif
        ConfigButton(TEXT("Px4Takeoff"), TEXT("PX4 起飞"), X, NoticeY, Width, false);
        NoticeY += 46;
        ConfigButton(TEXT("Px4Land"), TEXT("PX4 降落"), X, NoticeY, Width, false);
        NoticeY += 46;
        ConfigButton(TEXT("Px4Hover"), TEXT("PX4 悬停"), X, NoticeY, Width, false);
        NoticeY += 46;
        ConfigButton(TEXT("Px4Forward"), TEXT("PX4 前进 5m"), X, NoticeY, (Width - 8) / 2, false);
        ConfigButton(TEXT("Px4Back"), TEXT("PX4 后退 5m"), X + (Width + 8) / 2, NoticeY, (Width - 8) / 2, false);
        NoticeY += 46;
        ConfigButton(TEXT("Px4Manual"), Demo.IsPx4ManualControl() ? TEXT("PX4 手动控制: 开") : TEXT("PX4 手动控制: 关"),
            X, NoticeY, Width, Demo.IsPx4ManualControl());
        NoticeY += 46;
        if (Demo.IsPx4ManualControl())
        {
            TextBox(TEXT("W/S 前后  A/D 左右  Q/E 转向  R/F 升降"), X, NoticeY, Width, 30, .5f, RFUI::Muted, 0);
            NoticeY += 30;
        }
        ConfigButton(TEXT("Px4FlyRoute"), TEXT("PX4 飞路线"), X, NoticeY, Width, false, Demo.MobilityRoute.Num() > 0);
        NoticeY += 46;
        TextBox(Demo.GetPx4Status(), X, NoticeY, Width, 34, .52f, RFUI::Muted, 0);
        NoticeY += 34;
        if (!Demo.GetMobilityRoverNotice().IsEmpty()) TextBox(Demo.GetMobilityRoverNotice(), X, NoticeY, Width, 34, .52f, RFUI::Muted, 0);
        return;
    }
    else
    {
        LayerButton(TEXT("MobilityManual"), TEXT("手动控制"), X, Header + 8, 104, !bMobilityRouteWorkspace);
        LayerButton(TEXT("MobilityReplay"), TEXT("规划路线"), X + 112, Header + 8, 104, bMobilityRouteWorkspace);
    }
    const auto Label = [this](const TCHAR* Text, float Y)
    {
        TextBox(Text, X, Y, Left - X - 5, 34, .58f, RFUI::Muted, 0);
    };
    TArray<FChoice> Carriers;
    for (const auto& Antenna : Demo.Antennas)
        if (Antenna.Carrier != ERFCarrierKind::Fixed) Carriers.Add({Antenna.Id, Demo.GetObjectLabel(Antenna.Id)});
    if (!Carrier)
    {
        if (!Carriers.IsEmpty())
            DrawChoiceSetting(TEXT("MobilityCarrier"), TEXT("选择载具"), MoveTemp(Carriers), X, Top + 12, Width, Editable);
        else
            TextBox(TEXT("请先放置载具"), X, Top + 12, Width, 34, .58f, RFUI::Muted, 0);
        return;
    }
    Label(TEXT("控制对象"), Top + 8);
    DrawChoiceSetting(TEXT("MobilityCarrier"), Demo.GetMobilityCarrierId(), MoveTemp(Carriers), Left, Top + 8, FieldWidth,
        !Demo.bSceneSwitchPending && !Client->IsMobilityBusy);
    const bool Drone = Carrier->Carrier == ERFCarrierKind::Drone;
    TArray<FChoice> Peers;
    for (const auto& Antenna : Demo.Antennas)
        if (Antenna.bTransmitter != Carrier->bTransmitter && !Antenna.bJammer) Peers.Add({Antenna.Id, Demo.GetAntennaLabel(Antenna.Id)});
    if (bMobilityRouteWorkspace && !Carrier->bTransmitter && Peers.Num() > 1) Peers.Add({TEXT("all"), TEXT("全部 TX")});
    Label(Carrier->bTransmitter ? TEXT("观测接收机") : TEXT("观测发射机"), Top + 49);
    const FString PeerId = Carrier->bTransmitter ? Demo.SelectedReceiverId
        : bMobilityRouteWorkspace && Demo.bMobilityAllTransmitters ? TEXT("all") : Demo.SelectedTransmitterId;
    DrawChoiceSetting(TEXT("MobilityPeer"), PeerId, MoveTemp(Peers), Left, Top + 49, FieldWidth, Editable);
    const FString Link = Demo.GetAntennaLabel(Demo.SelectedTransmitterId) + TEXT("  →  ") + Demo.GetAntennaLabel(Demo.SelectedReceiverId);
    TextBox(Link, X, Top + 90, Width, 25, .56f, RFUI::Accent, 0);
    Label(TEXT("移动速度"), Top + 122);
    DrawChoiceSetting(TEXT("MobilitySpeed"), FString::SanitizeFloat(Demo.MobilitySpeedKmh, 0),
        {{TEXT("3"), TEXT("3 km/h")}, {TEXT("5"), TEXT("5 km/h")}, {TEXT("12"), TEXT("12 km/h")},
         {TEXT("30"), TEXT("30 km/h")}, {TEXT("60"), TEXT("60 km/h")}}, Left, Top + 122, FieldWidth, Editable);
    Rule(X, Top + 174, Width);

    const FString& Notice = Demo.GetMobilityRoverNotice().IsEmpty() ? Client->MobilityError : Demo.GetMobilityRoverNotice();
    if ((!Results && !bMobilityRouteWorkspace) || Driving)
    {
        if (!Notice.IsEmpty()) TextBox(Notice, X, Top + 184, Width, 34, .52f, RFUI::Warning, 0);
        return;
    }

    float Y = Top + 183;
    TextBox(TEXT("路线"), X, Y, 75, 28, .61f, RFUI::Text, 0, true);
    TextBox(FString::Printf(TEXT("%d 点 · %d 个采样"), Demo.MobilityRoute.Num(), Demo.GetMobilitySampleCount()),
        X + 72, Y, Width - 72, 28, .53f, RFUI::Muted, 1);
    Y += 36;
    if (!Carrier->bTransmitter && Demo.bMobilityAllTransmitters)
    {
        Label(TEXT("链路合并"), Y);
        DrawChoiceSetting(TEXT("MobilityCombine"), Demo.bMobilitySum ? TEXT("sum") : TEXT("best_server"),
            {{TEXT("best_server"), TEXT("最强服务")}, {TEXT("sum"), TEXT("功率合并")}}, Left, Y, FieldWidth, Editable);
        Y += 42;
    }
    Label(TEXT("采样间距"), Y);
    DrawChoiceSetting(TEXT("MobilitySpacing"), FString::SanitizeFloat(Demo.MobilitySampleSpacingMeters, 0),
        {{TEXT("0"), TEXT("自动")}, {TEXT("0.5"), TEXT("0.5 m")}, {TEXT("1"), TEXT("1 m")},
         {TEXT("2"), TEXT("2 m")}, {TEXT("5"), TEXT("5 m")}, {TEXT("10"), TEXT("10 m")}}, Left, Y, FieldWidth, Editable);
    Y += 42;
    if (Drone)
    {
        Label(TEXT("航点离地高度"), Y);
        DrawChoiceSetting(TEXT("MobilityWaypointHeight"), FString::SanitizeFloat(Demo.MobilityWaypointHeightMeters, 0),
            {{TEXT("0.5"), TEXT("0.5 m")}, {TEXT("1.5"), TEXT("1.5 m")}, {TEXT("3"), TEXT("3 m")},
             {TEXT("6"), TEXT("6 m")}, {TEXT("15"), TEXT("15 m")}, {TEXT("30"), TEXT("30 m")}}, Left, Y, FieldWidth, Editable);
        Y += 42;
    }
    ConfigButton(TEXT("MobilityDraw"), Demo.bEditingMobilityRoute ? TEXT("结束布点") : TEXT("在地图上添加路线点"),
        X, Y, Width, Demo.bEditingMobilityRoute, Editable);
    const bool HasRoute = !Demo.MobilityRoute.IsEmpty();
    ConfigButton(TEXT("MobilityAnchorRx"), TEXT("用布置位置"), X, Y + 43, 100, false,
        Editable && Demo.MobilityRoute.Num() < ARFPreviewScene::MaxMobilityAnchors);
    ConfigButton(TEXT("MobilityUndo"), TEXT("撤销"), X + 106, Y + 43, 51, false, Editable && HasRoute);
    ConfigButton(TEXT("MobilityClear"), TEXT("清空"), X + 165, Y + 43, 51, false, Editable && HasRoute);
    const bool Ready = Editable && Demo.bUseBackend && (Carrier->bTransmitter ? Client->UsesStatelessApi() : Client->SupportsMobility())
        && Client->IsConnected && !Client->IsBusy && Demo.MobilityRoute.Num() >= 2;
    ConfigButton(TEXT("MobilityCalculate"), Client->IsMobilityBusy ? TEXT("正在计算…") : TEXT("计算路线结果"),
        X, Y + 89, Width, true, Ready);
    Y += 131;
    if (CanConfigureHandover(Demo))
    {
        ConfigButton(TEXT("HandoverSettings"), TEXT("切换设置"), X, Y, Width, false, Editable);
        Y += 38;
    }
    if (!Notice.IsEmpty()) TextBox(Notice, X, Y, Width, 33, .52f, RFUI::Danger, 0);

}

void ARFPreviewHUD::DrawMobilityRunControls(const ARFPreviewScene& Demo)
{
    if (!DockBounds.bIsValid) return;
    const float X = DockBounds.Min.X, Y = DockBounds.Max.Y - 40.f;
    const float Width = FMath::Min(620.f, DockBounds.GetSize().X);
    Surface(X, Y, Width, 40, RFUI::WithOpacity(RFUI::Panel, .98f), 6);
    Hit(TEXT("MobilityControlSurface"), X, Y, Width, 40, 4);
    float Action = X + 5.f;
    const bool Paused = Demo.IsMobilityInspectionPaused();
    ViewportButton(TEXT("MobilityDrive"), Paused ? TEXT("继续控制") : TEXT("暂停"), Action, Y + 4, Paused ? 86 : 56, true);
    ViewportButton(TEXT("MobilityFinish"), TEXT("结束并保存路线"), Action, Y + 4, 126);
    const FString Distance = FString::Printf(TEXT("%.1f m"), Demo.GetMobilityDriveDistanceMeters());
    TextBox(Distance, Action + 4, Y + 4, 86, 31, .57f, RFUI::Text, 0, false, GetNumberFont());
    Action += 87;
    const auto* Frame = Demo.GetMobilityDisplayFrame();
    FString Status = Demo.GetObjectLabel(Demo.GetMobilityCarrierId());
    if (Frame)
    {
        Status = Demo.GetAntennaLabel(Frame->ServingTxId) + TEXT(" → ") + Demo.GetAntennaLabel(Demo.SelectedReceiverId);
        if (Frame->PowerDbm) Status += FString::Printf(TEXT("  ·  %.1f dBm"), *Frame->PowerDbm);
        else if (Frame->SolveRequest) Status += TEXT("  ·  无有效路径");
    }
    else if (UsesMobilityContext() && Demo.ShowsMobilityPaths() && Demo.bUseBackend)
        Status += Demo.Backend->MobilityPreviewError.IsEmpty() ? TEXT("  ·  更新链路") : TEXT("  ·  链路计算失败");
    TextBox(Status, Action, Y + 4, X + Width - Action - 9, 31, .56f, Paused ? RFUI::Muted : RFUI::Text, 0);
}

void ARFPreviewHUD::DrawMobilityPlayback(ARFPreviewScene& Demo, const ARFPreviewController& Controller)
{
    MobilityScrubBounds = FBox2D(ForceInit);
    if (Demo.bEditingMobilityRoute)
    {
        for (int32 Index = 0; Index < Demo.MobilityRoute.Num(); ++Index)
        {
            FVector2D Point;
            if (!Controller.ProjectWorldLocationToScreen(Demo.GetActorTransform().TransformPosition(Demo.MobilityRoute[Index]), Point)) continue;
            Point /= UiScale;
            if (!InWorldViewport(Point, 38)) continue;
            Surface(Point.X - 12, Point.Y - 33, 24, 22, RFUI::Panel, 5, RFUI::Accent);
            TextBox(FString::FromInt(Index + 1), Point.X - 12, Point.Y - 33, 24, 22, .54f, RFUI::Text);
        }
        if (const auto& Blocked = Demo.GetBlockedMobilityRoutePoint(); Blocked)
        {
            FVector2D Point;
            if (Controller.ProjectWorldLocationToScreen(*Blocked, Point))
            {
                Point /= UiScale;
                if (InWorldViewport(Point, 38))
                {
                    Surface(Point.X - 11, Point.Y - 22, 22, 22, RFUI::Panel, 5, RFUI::Danger);
                    TextBox(TEXT("×"), Point.X - 11, Point.Y - 22, 22, 22, .65f, RFUI::Danger);
                }
            }
        }
    }
    const auto* Track = bMobilityRouteWorkspace ? Demo.GetMobilityResult() : nullptr;
    const auto* Frame = Track ? Demo.GetMobilityFrame() : nullptr;
    if (!DockBounds.bIsValid) return;
    const float X = DockBounds.Min.X, DockY = DockBounds.Min.Y;
    const float DockWidth = DockBounds.GetSize().X, DockHeight = DockBounds.GetSize().Y;
    const float Bottom = DockBounds.Max.Y, Right = DockBounds.Max.X - 13.f;
    Surface(X, DockY, DockWidth, DockHeight, RFUI::WithOpacity(RFUI::Panel, .98f), 6);
    Hit(TEXT("MobilityTimelineSurface"), X, DockY, DockWidth, DockHeight, 4);
    float Action = X + 5.f;
    if (!Track || !Frame || Track->Frames.Num() < 2)
    {
        const auto* Carrier = Demo.GetMobilityCarrier();
        if (Carrier)
        {
            if (!Demo.bSceneSwitchPending && !Demo.Backend->IsMobilityBusy)
                ViewportButton(TEXT("MobilityDrive"), TEXT("开始控制"), Action, DockY + 4, 82, true);
            else
            {
                TextBox(TEXT("等待就绪"), Action, DockY + 4, 82, 31, .55f, RFUI::Muted);
                Action += 87.f;
            }
            TextBox(Demo.GetObjectLabel(Carrier->Id), Action + 4, DockY + 4, Right - Action - 4, 31, .58f, RFUI::Text, 0);
        }
        else ViewportButton(TEXT("AddSceneObject"), TEXT("+ 放置载具"), Action, DockY + 4, 113, true);
        return;
    }

    ViewportButton(TEXT("MobilityPlay"), Demo.bMobilityPlaying ? TEXT("暂停播放") : TEXT("播放路线"), Action, DockY + 4, 79, true);
    ViewportButton(TEXT("MobilityStart"), TEXT("回到起点"), Action, DockY + 4, 76, false);
    const bool bHasSinr = Track->Frames.ContainsByPredicate([](const auto& Sample) { return Sample.Radio.SinrDb.IsSet(); });
    if (!bHasSinr) bMobilitySinr = false;
    if (bResultDockOpen && bHasSinr)
        ViewportButton(TEXT("MobilitySinr"), bMobilitySinr ? TEXT("SINR") : TEXT("接收功率"), Action, DockY + 4, 67, bMobilitySinr);
    if (Page == EPage::Mobility && Frame->SolveRequest)
        ViewportButton(TEXT("PropagationPage"), TEXT("分析该采样"), Action, DockY + 4, 92);
    const auto& SummaryReading = bMobilitySinr ? Frame->Radio.SinrDb : Frame->PowerDbm;
    const FString Power = SummaryReading ? FString::Printf(TEXT("%.1f %s"), *SummaryReading, bMobilitySinr ? TEXT("dB") : TEXT("dBm")) : TEXT("—");
    const FString Link = Demo.GetAntennaLabel(Frame->ServingTxId) + TEXT(" → ") + Demo.GetAntennaLabel(Track->ReceiverId);
    const FLinearColor LinkColor = Frame->LosStatus == TEXT("NLOS") ? RFUI::NlosAmber : RFUI::Text;
    TextBox(Link, Action + 5, DockY + 4, 139, 31, .56f, LinkColor, 0);
    TextBox(Power, Action + 148, DockY + 4, 99, 31, .61f, RFUI::Text, 0, true, GetNumberFont());
    const FString FrameNumber = FString::Printf(TEXT("%d / %d"), Demo.MobilityFrameIndex + 1, Track->Frames.Num());
    TextBox(FrameNumber, Right - 92, DockY + 4, 92, 31, .55f, RFUI::Muted, 1, false, GetNumberFont());
    if (!bResultDockOpen) return;

    const FString Spread = Frame->RmsDelaySpreadNs ? FString::Printf(TEXT("%.2f ns"), *Frame->RmsDelaySpreadNs) : TEXT("—");
    FString Detail = FString::Printf(TEXT("RMS %s  ·  %d 条路径  ·  %s"), *Spread, Frame->ChannelPathCount,
        Frame->LosStatus.IsEmpty() ? TEXT("—") : *Frame->LosStatus);
    if (Frame->MaxDopplerHz) Detail += FString::Printf(TEXT("  ·  多普勒 %.1f Hz"), *Frame->MaxDopplerHz);
    if (Frame->Radio.InterferenceDbm) Detail += FString::Printf(TEXT("  ·  干扰 %.1f dBm"), *Frame->Radio.InterferenceDbm);
    float DetailRight = Right - 101;
    if (Track->Execution)
    {
        DetailRight -= 76;
        float ButtonX = DetailRight + 4;
        ViewportButton(TEXT("MobilityExecution"), TEXT("计算信息"), ButtonX, DockY + 4, 71, bMobilityExecutionOpen);
        if (bMobilityExecutionOpen)
        {
            const auto& Execution = *Track->Execution;
            const TCHAR* Strategy = Execution.Strategy == TEXT("single_batched_dispatch") ? TEXT("批量求解")
                : Execution.Strategy == TEXT("serial_pair_fallback") ? TEXT("逐链路回退") : TEXT("逐链路求解");
            Detail = FString::Printf(TEXT("%s · %d 对 · %.1f ms"), Strategy, Execution.PairCount, Execution.SolveTimeMs);
        }
    }
    TextBox(Detail, Action + 252, DockY + 4, DetailRight - Action - 252, 31, .54f, RFUI::Muted, 0);
    if (Track->Handover && !bMobilitySinr)
    {
        DrawHandoverTimeline(Demo, *Track, *Frame);
        return;
    }
    const double Duration = FMath::Max(.001, Track->Frames.Last().TimeSeconds);
    const bool bRecordedTime = Track->Frames.Last().PoseSequence != INDEX_NONE;
    const double AxisEnd = bRecordedTime ? Duration : Demo.GetMobilityDistanceMeters(Track->Frames.Last().TimeSeconds);
    const float Left = X + 10.f;
    const float PlotLeft = Left + 54, PlotRight = Right - 17, PlotTop = DockY + 52, PlotBottom = Bottom - 37;
    Surface(Left, DockY + 40, Right - Left, DockHeight - 49, RFUI::Chrome, 6);
    const auto TimeX = [=](double Time) { return FMath::Lerp(PlotLeft, PlotRight, FMath::Clamp(Time / Duration, 0., 1.)); };
    const auto ValueAt = [this](const FRFMobilityFrame& Sample) -> const TOptional<double>&
    {
        return bMobilitySinr ? Sample.Radio.SinrDb : Sample.PowerDbm;
    };
    double Min = TNumericLimits<double>::Max(), Max = TNumericLimits<double>::Lowest();
    for (const auto& Sample : Track->Frames)
    {
        const auto& Reading = ValueAt(Sample);
        if (!Reading) continue;
        Min = FMath::Min(Min, *Reading);
        Max = FMath::Max(Max, *Reading);
    }
    const bool HasPower = Min <= Max;
    if (!HasPower) { Min = -100.; Max = -50.; }
    const double Step = FMath::Max(5., RFUI::ChartStep(FMath::Max(Max - Min + 4., 20.) / 4.));
    const double Ceiling = FMath::CeilToDouble((Max + 1.) / Step) * Step;
    const double Floor = FMath::FloorToDouble((FMath::Min(Min - 1., Ceiling - 20.)) / Step) * Step;
    const auto PowerY = [=](double Dbm) { return FMath::Lerp(PlotBottom, PlotTop, (Dbm - Floor) / (Ceiling - Floor)); };
    for (int32 Row = 0, Rows = FMath::RoundToInt((Ceiling - Floor) / Step); Row <= Rows; ++Row)
    {
        const double Dbm = Ceiling - Row * Step;
        const float At = PowerY(Dbm);
        TextBox(FString::Printf(TEXT("%.0f"), Dbm), Left + 4, At - 9, 42, 18, .51f, RFUI::Muted, 1, false, GetNumberFont());
        UiLine(PlotLeft, At, PlotRight, At, RFUI::WithOpacity(RFUI::Border, .82f), .85f);
    }
    const FString Unit = bMobilitySinr ? TEXT("dB") : TEXT("dBm");
    TextBox(Unit, Left + 5, PlotBottom + 18, 40, 16, .48f, RFUI::Subtle, 1, false, GetNumberFont());
    for (int32 Tick = 0; Tick <= 6; ++Tick)
    {
        const float At = FMath::Lerp(PlotLeft, PlotRight, Tick / 6.f);
        UiLine(At, PlotBottom, At, PlotBottom + 4, RFUI::Border);
        TextBox(FString::Printf(TEXT("%.1f"), AxisEnd * Tick / 6.), At - 26, PlotBottom + 6, 52, 16,
            .51f, RFUI::Muted, .5f, false, GetNumberFont());
    }
    TextBox(bRecordedTime ? TEXT("仿真时间（s）") : TEXT("累计路程（m）"),
        PlotLeft, PlotBottom + 19, PlotRight - PlotLeft, 16, .52f, RFUI::Muted);
    const double Threshold = Demo.Backend->GetCoverageSettings().ThresholdDbm;
    if (HasPower && bMobilitySinr == Demo.Backend->GetCoverageSettings().bSinr && Threshold > Floor && Threshold < Ceiling)
    {
        const float At = PowerY(Threshold);
        for (float Dash = PlotLeft; Dash < PlotRight; Dash += 10.f)
            UiLine(Dash, At, FMath::Min(Dash + 5.f, PlotRight), At, RFUI::WithOpacity(RFUI::Subtle, .70f), .85f);
        TextBox(FString::Printf(TEXT("参考 %.0f %s"), Threshold, *Unit), PlotRight - 119, At - 20, 113, 16,
            .49f, RFUI::Muted, 1);
    }
    const float CurveStroke = FMath::Max(1.75f, 1.15f / UiScale);
    for (int32 Index = 1; Index < Track->Frames.Num(); ++Index)
    {
        const auto& A = Track->Frames[Index - 1];
        const auto& B = Track->Frames[Index];
        if (ValueAt(A) && ValueAt(B))
            UiLine(TimeX(A.TimeSeconds), PowerY(*ValueAt(A)), TimeX(B.TimeSeconds), PowerY(*ValueAt(B)),
                A.LosStatus == TEXT("NLOS") && B.LosStatus == TEXT("NLOS") ? RFUI::NlosAmber : RFUI::ChartBlue, CurveStroke);
    }
    for (const auto& Sample : Track->Frames)
    {
        if (!ValueAt(Sample)) continue;
        const bool Nlos = Sample.LosStatus == TEXT("NLOS");
        const float At = TimeX(Sample.TimeSeconds), Level = PowerY(*ValueAt(Sample)), R = Nlos ? 3.f : 1.65f;
        Surface(At - R, Level - R, 2 * R, 2 * R, Nlos ? RFUI::NlosAmber : RFUI::ChartBlue, R);
    }
    for (const auto& Change : Track->Handovers)
    {
        if (!Track->Frames.IsValidIndex(Change.FrameIndex)) continue;
        const float At = TimeX(Track->Frames[Change.FrameIndex].TimeSeconds);
        UiLine(At, PlotTop, At, PlotBottom, RFUI::Receiver, 1.1f);
        Surface(At - 3, PlotTop - 3, 6, 6, RFUI::Receiver, 3);
    }
    const float At = TimeX(Frame->TimeSeconds);
    UiLine(At, PlotTop, At, PlotBottom, RFUI::WithOpacity(RFUI::Accent, .60f), 1.1f);
    if (Frame->PowerDbm)
    {
        const float Level = PowerY(*Frame->PowerDbm);
        Surface(At - 5, Level - 5, 10, 10, RFUI::Chrome, 5, RFUI::Accent);
        Surface(At - 2, Level - 2, 4, 4, RFUI::Accent, 2);
    }
    MobilityScrubBounds = FBox2D(FVector2D(PlotLeft, PlotTop), FVector2D(PlotRight, PlotBottom + 7));
    Hit(TEXT("MobilityScrub"), PlotLeft, PlotTop, PlotRight - PlotLeft, PlotBottom - PlotTop + 7, 30);
}
