#include "RFPreviewScene.h"
#include "RFPx4Bridge.h"
#include "RFMobileRover.h"
#include "RFBackendClientComponent.h"
#include "TimerManager.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    const FName MobilityProxyTag(TEXT("RFMobilityCollisionProxy"));

    TSharedPtr<FJsonObject> LoadMobilityCollisionMap(const FRFPreviewSceneProfile& Profile)
    {
        if (!Profile.Reconstructed) return nullptr;
        FString Text, Key, Revision;
        TSharedPtr<FJsonObject> Root;
        const TSharedPtr<FJsonObject>* Map = nullptr;
        if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectConfigDir() / TEXT("RFMobilityCollision.json")))
            || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root
            || !Root->TryGetStringField(TEXT("scene_key"), Key) || Key != Profile.Key
            || !Root->TryGetStringField(TEXT("package_revision"), Revision) || Revision != Profile.PackageRevision
            || !Root->TryGetObjectField(TEXT("meshes"), Map)) return nullptr;
        return *Map;
    }

    FVector ProfileVector(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, const FVector& Fallback)
    {
        const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
        if (!Object->TryGetArrayField(Key, Array) || Array->Num() != 3) return Fallback;
        return FVector((*Array)[0]->AsNumber(), (*Array)[1]->AsNumber(), (*Array)[2]->AsNumber());
    }
}

void ARFPreviewScene::LoadSceneCatalog()
{
    SceneProfiles.Reset();
    FRFPreviewSceneProfile Office;
    Office.Key = TEXT("office"); Office.Label = TEXT("办公室 / 实验室"); Office.BackendSceneId = Backend->SceneId;
    if (bMobilityValidationTerrain)
    {
        Office.Key = TEXT("mobility_validation");
        Office.Label = TEXT("载具运动验收");
        Office.DefaultTx = FVector(120, 110, 165);
        Office.DefaultRx = FVector(250, 470, 140);
        Office.CameraFocus = FVector(950, 500, 80);
        Office.CameraDistance = 2900.f;
        Office.CameraMaximum = 6500.f;
        Office.CameraElevation = 58.f;
        SceneProfiles.Add(Office);
        return;
    }
    FString Text;
    TSharedPtr<FJsonObject> Root;
    const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
    if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectConfigDir() / SceneCatalogFile))
        && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)
        && Root && Root->TryGetArrayField(TEXT("scenes"), Entries))
    {
        for (const auto& Entry : *Entries)
        {
            auto Data = Entry->AsObject();
            FRFPreviewSceneProfile Profile;
            if (!Data || !Data->TryGetStringField(TEXT("key"), Profile.Key)
                || !Data->TryGetStringField(TEXT("label"), Profile.Label)
                || !Data->TryGetStringField(TEXT("backend_scene_id"), Profile.BackendSceneId)) continue;
            if (Profile.Key == TEXT("office") && Profile.Label == TEXT("Office / Lab")) Profile.Label = TEXT("办公室 / 实验室");
            if (Profile.Key == TEXT("reconstructed") && (Profile.Label == TEXT("Reconstructed Scene") || Profile.Label == TEXT("Reconstructed Outdoor") || Profile.Label == TEXT("Reconstructed / Outdoor")))
                Profile.Label = TEXT("室外重建场景");
            Data->TryGetBoolField(TEXT("reconstructed"), Profile.Reconstructed);
            Data->TryGetBoolField(TEXT("show_coverage_on_reset"), Profile.ShowCoverageOnReset);
            Data->TryGetStringField(TEXT("backend_package"), Profile.BackendPackage);
            Data->TryGetStringField(TEXT("backend_entrypoint"), Profile.BackendEntrypoint);
            Data->TryGetStringField(TEXT("package_revision"), Profile.PackageRevision);
            Data->TryGetStringField(TEXT("antenna_layout_key"), Profile.AntennaLayoutKey);
            if (!Profile.BackendPackage.IsEmpty() && FPaths::IsRelative(Profile.BackendPackage))
                Profile.BackendPackage = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Profile.BackendPackage);
            Profile.BoundsMin = ProfileVector(Data, TEXT("bounds_min_ue_cm"), Profile.BoundsMin);
            Profile.BoundsMax = ProfileVector(Data, TEXT("bounds_max_ue_cm"), Profile.BoundsMax);
            Profile.DefaultTx = ProfileVector(Data, TEXT("default_tx_ue_cm"), Profile.DefaultTx);
            Profile.DefaultRx = ProfileVector(Data, TEXT("default_rx_ue_cm"), Profile.DefaultRx);
            Profile.CameraFocus = ProfileVector(Data, TEXT("camera_focus_ue_cm"), Profile.CameraFocus);
            Profile.CoverageCenter = ProfileVector(Data, TEXT("coverage_center_backend_m"), Profile.CoverageCenter);
            double Value = 0;
            if (Data->TryGetNumberField(TEXT("camera_yaw_degrees"), Value)) Profile.CameraYaw = Value;
            if (Data->TryGetNumberField(TEXT("camera_elevation_degrees"), Value)) Profile.CameraElevation = Value;
            if (Data->TryGetNumberField(TEXT("camera_distance_cm"), Value)) Profile.CameraDistance = Value;
            if (Data->TryGetNumberField(TEXT("camera_minimum_cm"), Value)) Profile.CameraMinimum = Value;
            if (Data->TryGetNumberField(TEXT("camera_maximum_cm"), Value)) Profile.CameraMaximum = Value;
            if (Data->TryGetNumberField(TEXT("camera_zoom_step_cm"), Value)) Profile.ZoomStep = Value;
            if (Data->TryGetNumberField(TEXT("coverage_cell_m"), Value)) Profile.CellSize = Value;
            if (Data->TryGetNumberField(TEXT("visual_line_scale"), Value)) Profile.VisualScale = Value;
            const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
            if (Data->TryGetArrayField(TEXT("coverage_size_m"), Size) && Size->Num() == 2)
                Profile.CoverageSize = FVector2D((*Size)[0]->AsNumber(), (*Size)[1]->AsNumber());
            const TArray<TSharedPtr<FJsonValue>>* Meshes = nullptr;
            if (Data->TryGetArrayField(TEXT("mesh_assets"), Meshes))
                for (const auto& Mesh : *Meshes) Profile.MeshAssets.Add(FSoftObjectPath(Mesh->AsString()));
            if (Profile.Reconstructed && Profile.MeshAssets.IsEmpty()) continue;
            SceneProfiles.Add(MoveTemp(Profile));
        }
    }
    if (SceneProfiles.IsEmpty()) SceneProfiles.Add(Office);
}

TArray<FString> ARFPreviewScene::GetSceneKeys() const
{
    TArray<FString> Keys;
    for (const auto& Profile : SceneProfiles) Keys.Add(Profile.Key);
    return Keys;
}

FString ARFPreviewScene::GetSceneLabel(const FString& Key) const
{
    for (const auto& Profile : SceneProfiles) if (Profile.Key == Key) return Profile.Label;
    return Key;
}

bool ARFPreviewScene::SelectScene(const FString& Key)
{
    const int32 Index = SceneProfiles.IndexOfByPredicate([&Key](const auto& Profile) { return Profile.Key == Key; });
    if (Index == INDEX_NONE) return false;
    if (ActiveProfileIndex == Index && !bSceneSwitchPending)
    {
        if (!Backend->IsConnected || !Backend->LastError.IsEmpty()) Backend->Connect();
        return true;
    }
    FinishMobilityDriving();
    if (ActiveProfileIndex!=INDEX_NONE) SaveAntennaLayout();
    ResetSceneCarriers();
    const int32 Generation = ++SceneLoadGeneration;
    if (SceneLoadHandle) SceneLoadHandle->CancelHandle();
    SceneLoadHandle.Reset();
    Backend->Disconnect();
    ClearPathDisplay();
    Paths.Reset();
    CoverageValues.Reset();
    CoveragePlane->SetVisibility(false);
    bHasReceivedPower = false;
    ActiveProfileIndex = Index;
    const auto& Profile = SceneProfiles[Index];
    ActiveSceneKey = Profile.Key; ActiveSceneLabel = Profile.Label;
    bIsReconstructedScene = Profile.Reconstructed;
    bSceneSwitchPending = true;
    BackendNotice = TEXT("正在加载场景…");
    SetOfficeVisible(false);
    for (const auto& Mesh : ReconstructedMeshes) Mesh->SetVisibility(false);
    AntennaBodies->SetVisibility(false); AntennaStands->SetVisibility(false);
    if (Profile.MeshAssets.IsEmpty()) FinishSceneSelection(Index, Generation);
    else
    {
        TWeakObjectPtr<ARFPreviewScene> WeakThis(this);
        SceneLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Profile.MeshAssets,
            FStreamableDelegate::CreateLambda([WeakThis, Index, Generation]()
            {
                if (WeakThis.IsValid()) WeakThis->FinishSceneSelection(Index, Generation);
            }));
        if (!SceneLoadHandle)
        {
            bSceneSwitchPending = false;
            BackendNotice = TEXT("无法加载场景资源");
            return false;
        }
    }
    return true;
}

void ARFPreviewScene::SetOfficeVisible(bool Visible)
{
    const auto SetOfficeComponent = [Visible](UStaticMeshComponent& Component)
    {
        Component.SetVisibility(Visible);
        Component.SetCollisionResponseToAllChannels(ECR_Ignore);
        Component.SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        Component.SetCollisionResponseToChannel(RFCarrierCollisionChannel, ECR_Block);
        Component.SetCollisionEnabled(Visible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    };
    for (auto* Component : { Walls.Get(), Floor.Get(), Furniture.Get(), Worktops.Get(), Glass.Get() })
        SetOfficeComponent(*Component);
    SetOfficeComponent(*Door);
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        bool Background = It->ActorHasTag(TEXT("RFOfficeBackground"));
#if WITH_EDITOR
        Background |= It->GetActorLabel() == TEXT("RF Demo Ground");
#endif
        if (Background)
        {
            It->SetActorHiddenInGame(!Visible);
            It->SetActorEnableCollision(Visible);
        }
    }
}

void ARFPreviewScene::FinishSceneSelection(int32 Index, int32 Generation)
{
    if (Generation != SceneLoadGeneration || !SceneProfiles.IsValidIndex(Index)) return;
    const auto& Profile = SceneProfiles[Index];
    TInlineComponentArray<UStaticMeshComponent*> OldComponents(this);
    for (auto* Component : OldComponents)
        if (Component->ComponentHasTag(MobilityProxyTag)) Component->DestroyComponent();
    for (const auto& Mesh : ReconstructedMeshes) Mesh->DestroyComponent();
    ReconstructedMeshes.Reset();
    const auto CollisionMap = LoadMobilityCollisionMap(Profile);
    int32 ProxyCount = 0;
    for (const auto& Asset : Profile.MeshAssets)
    {
        auto* StaticMesh = Cast<UStaticMesh>(Asset.ResolveObject());
        if (!StaticMesh)
        {
            bSceneSwitchPending = false;
            BackendNotice = TEXT("A reconstructed mesh is missing; scene not connected");
            return;
        }
        auto* Component = NewObject<UStaticMeshComponent>(this);
        Component->SetupAttachment(RootComponent);
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetStaticMesh(StaticMesh);
        Component->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Component->SetCollisionResponseToAllChannels(ECR_Block);
        AddInstanceComponent(Component);
        Component->RegisterComponent();
        ReconstructedMeshes.Add(Component);
        FString ProxyPath;
        if (CollisionMap && CollisionMap->TryGetStringField(Asset.ToString(), ProxyPath)
            && ProxyPath.StartsWith(TEXT("/Game/RFDemo/MobilityTerrain/")))
        {
            if (auto* ProxyMesh = Cast<UStaticMesh>(FSoftObjectPath(ProxyPath).TryLoad()))
            {
                auto* Proxy = NewObject<UStaticMeshComponent>(this);
                Proxy->SetupAttachment(RootComponent);
                Proxy->SetMobility(EComponentMobility::Movable);
                Proxy->SetStaticMesh(ProxyMesh);
                Proxy->SetVisibility(false);
                Proxy->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Proxy->SetCollisionResponseToAllChannels(ECR_Ignore);
                Proxy->SetCollisionResponseToChannel(RFCarrierCollisionChannel, ECR_Block);
                Proxy->ComponentTags.Add(MobilityProxyTag);
                AddInstanceComponent(Proxy);
                Proxy->RegisterComponent();
                Component->SetCollisionResponseToChannel(RFCarrierCollisionChannel, ECR_Ignore);
                ++ProxyCount;
            }
        }
    }
    SetOfficeVisible(!Profile.Reconstructed && !bMobilityValidationTerrain);
    if (bMobilityValidationTerrain) BuildMobilityValidationTerrain();
    if (Profile.Reconstructed) bUseBackend = !FParse::Param(FCommandLine::Get(), TEXT("RFDemoOffline"));
    Backend->SceneId = Profile.BackendSceneId;
    Backend->SetSceneMap(Profile.BackendPackage, Profile.PackageRevision, Profile.BackendEntrypoint);
    Backend->CoverageCenterMeters = Profile.CoverageCenter;
    Backend->CoverageSizeMeters = Profile.CoverageSize;
    Backend->RequestTimeoutSeconds = Profile.Reconstructed ? 180.f : 60.f;
    bSceneSwitchPending = false;
    ResetDemo();
    AntennaBodies->SetVisibility(true); AntennaStands->SetVisibility(true);
    if (bUseBackend) Backend->Connect();
    UE_LOG(LogTemp, Display, TEXT("RF_SCENE_SELECTED key=%s scene_id=%s meshes=%d"),
        *ActiveSceneKey, *Backend->SceneId, ReconstructedMeshes.Num());
    if (ProxyCount > 0) UE_LOG(LogTemp, Display, TEXT("RF_MOBILITY_PROXIES scene=%s count=%d"), *ActiveSceneKey, ProxyCount);
    if (Profile.Key == TEXT("reconstructed") && FParse::Param(FCommandLine::Get(), TEXT("RFCarrierOutdoorVerify")))
    {
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, ProxyCount]()
        {
            bool bPassed = ProxyCount > 0;
            SetMobilityViewActive(true);
            for (const auto Kind : {ERFCarrierKind::Rover, ERFCarrierKind::Robot})
            {
                const FVector Local = Kind == ERFCarrierKind::Rover ? FVector(4435, 3265, -920) : FVector(4215, 2930, -930);
                const FVector Start = GetActorTransform().TransformPosition(Local);
                FVector Origin;
                const bool bFloor = FindObjectPlacement(Start, -FVector::UpVector, Kind, 0., 0., Origin);
                const FString Id = bFloor ? PlaceSceneObject(Kind, false, Origin, 0., FString()) : FString();
                const bool bStarted = !Id.IsEmpty() && SelectMobilityCarrier(Id)
                    && SetMobilityCameraView(ERFMobilityCameraView::Overview, true) && BeginMobilityDriving();
                bool bTravel = false;
                double Travel = 0.;
                if (bStarted)
                {
                    const double Target = Kind == ERFCarrierKind::Rover ? 160. : 95.;
                    for (int32 I = 0; I < 180 && MobilityRover->GetActorLocation().X < Origin.X + Target; ++I)
                        DriveMobilityCarrier(.6f, 0.f, 0.f, 1.f / 60.f);
                    Travel = MobilityRover->GetActorLocation().X - Origin.X;
                    bTravel = Travel >= Target - 1.;
                    FinishMobilityDriving();
                }
                bPassed &= bTravel;
                UE_LOG(LogTemp, Display, TEXT("RF_CARRIER_OUTDOOR kind=%d %s travel_cm=%.2f ground=%d proxies=%d"),
                    static_cast<int32>(Kind), bTravel ? TEXT("PASS") : TEXT("FAIL"), Travel, bFloor, ProxyCount);
            }
            FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
        }));
    }
}

float ARFPreviewScene::GetPathVisualScale() const
{
    return SceneProfiles.IsValidIndex(ActiveProfileIndex) ? SceneProfiles[ActiveProfileIndex].VisualScale : 1.f;
}

float ARFPreviewScene::GetCameraZoomStep() const
{
    return SceneProfiles.IsValidIndex(ActiveProfileIndex) ? SceneProfiles[ActiveProfileIndex].ZoomStep : 90.f;
}

bool ARFPreviewScene::FindAntennaPlacement(const FVector& Origin, const FVector& Direction, FVector& LocalPosition) const
{
    if (bSceneSwitchPending) return false;
    if (bIsReconstructedScene)
    {
        FHitResult Hit;
        FCollisionQueryParams Parameters(SCENE_QUERY_STAT(RFAntennaSurface), true);
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 1000000, ECC_Visibility, Parameters)) return false;
        if (!ReconstructedMeshes.Contains(Cast<UStaticMeshComponent>(Hit.Component.Get()))) return false;
        LocalPosition = GetActorTransform().InverseTransformPosition(Hit.ImpactPoint + FVector(0,0,150));
        return IsReceiverAllowed(LocalPosition);
    }
    const double Denominator = FVector::DotProduct(Direction, GetActorUpVector());
    if (FMath::Abs(Denominator) < .0001) return false;
    const FVector Hit = FMath::RayPlaneIntersection(Origin, Direction, FPlane(GetActorLocation(), GetActorUpVector()));
    LocalPosition = GetActorTransform().InverseTransformPosition(Hit);
    return IsReceiverAllowed(LocalPosition);
}

void ARFPreviewScene::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Px4Bridge) Px4Bridge->Stop();
    if (bMobilityDriving) FinishMobilityDriving();
    SaveAntennaLayout();
    ++SceneLoadGeneration;
    if (SceneLoadHandle) SceneLoadHandle->CancelHandle();
    ResetSceneCarriers();
    Super::EndPlay(Reason);
}
