#include "Game/LCOVisibilityRegionSubsystem.h"
#include "Game/LCOVisibilityRegion.h"
#include "Game/LCOVisibilityKeepBox.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Info.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Save/LCOSaveableActor.h"
#include "NPC/LCONPCBase.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLCOVisibility, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarVisibilityEnable(TEXT("lco.Visibility.Enable"), 1,
		TEXT("Enable visibility regions. 0 restores all components."));
	TAutoConsoleVariable<int32> CVarVisibilityDebug(TEXT("lco.Visibility.Debug"), 0,
		TEXT("Display current, visible and hidden regions and hidden component counts."));
	TAutoConsoleVariable<int32> CVarVisibilityNPC(TEXT("lco.Visibility.NPC"), 1,
		TEXT("Hide NPC rendering in hidden regions. 0 restores NPCs without changing region visibility."));
	const FName NoZoneHideTag(TEXT("LCO_NoZoneHide"));

	bool IsExcludedActor(const AActor* Actor)
	{
		if (!IsValid(Actor) || Actor->IsHidden() || Actor->IsA<AController>() || Actor->IsA<AInfo>()
			|| Actor->IsA<ALevelInstance>() || Actor->IsA<ALCOVisibilityRegion>() || Actor->IsA<ALCOVisibilityKeepBox>()
			|| Actor->Implements<ULCOInteractionReceiver>() || Actor->Implements<ULCOSaveableActor>()
			|| Actor->ActorHasTag(NoZoneHideTag))
		{
			return true;
		}
		// 장비와 ChildActor를 포함해 Pawn에 붙은 액터는 항상 남긴다.
		for (const AActor* Parent = Actor; Parent; Parent = Parent->GetAttachParentActor())
		{
			if (Parent->IsA<APawn>()) return true;
		}
		return false;
	}

	FString RegionNames(const TSet<TWeakObjectPtr<ALCOVisibilityRegion>>& Set)
	{
		TArray<FString> Names;
		for (const TWeakObjectPtr<ALCOVisibilityRegion>& Region : Set)
		{
			if (Region.IsValid()) Names.Add(Region->GetName());
		}
		Names.Sort();
		return Names.IsEmpty() ? TEXT("(none)") : FString::Join(Names, TEXT(", "));
	}
}

bool ULCOVisibilityRegionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->GetNetMode() != NM_DedicatedServer
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void ULCOVisibilityRegionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelChanged);
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &ThisClass::HandleLevelChanged);
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
}

void ULCOVisibilityRegionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RefreshNPCList();
	InWorld.GetTimerManager().SetTimer(NPCListTimer, this, &ThisClass::RefreshNPCList, 2.f, true);
	InWorld.GetTimerManager().SetTimer(NPCVisibilityTimer, this, &ThisClass::UpdateNPCVisibility, 0.25f, true);
}

void ULCOVisibilityRegionSubsystem::Deinitialize()
{
	bShuttingDown = true;
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	RestoreAll();
	ClearNPCTracking();
	if (GEngine) GEngine->RemoveOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()));
	Regions.Empty();
	KeepBoxes.Empty();
	ComponentOwners.Empty();
	CurrentRegions.Empty();
	VisibleRegions.Empty();
	Super::Deinitialize();
}

TStatId ULCOVisibilityRegionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULCOVisibilityRegionSubsystem, STATGROUP_Tickables);
}

void ULCOVisibilityRegionSubsystem::RegisterRegion(ALCOVisibilityRegion* Region)
{
	if (!bShuttingDown && IsValid(Region) && Region->GetWorld() == GetWorld())
	{
		Regions.FindOrAdd(Region);
		InvalidateCollections();
	}
}

void ULCOVisibilityRegionSubsystem::UnregisterRegion(ALCOVisibilityRegion* Region)
{
	if (FLCOVisibilityRegionCache* Cache = Regions.Find(Region)) RestoreRegion(*Cache);
	ReleaseRegionOwnership(Region);
	Regions.Remove(Region);
	CurrentRegions.Remove(Region);
	VisibleRegions.Remove(Region);
	InvalidateCollections();
	if (!bShuttingDown) UpdateNPCVisibility();
}

void ULCOVisibilityRegionSubsystem::RegisterKeepBox(ALCOVisibilityKeepBox* KeepBox)
{
	if (!bShuttingDown && IsValid(KeepBox) && KeepBox->GetWorld() == GetWorld())
	{
		KeepBoxes.AddUnique(KeepBox);
		InvalidateCollections();
	}
}

void ULCOVisibilityRegionSubsystem::UnregisterKeepBox(ALCOVisibilityKeepBox* KeepBox)
{
	KeepBoxes.Remove(KeepBox);
	InvalidateCollections();
}

void ULCOVisibilityRegionSubsystem::InvalidateCollections()
{
	for (auto& Pair : Regions)
	{
		Pair.Value.bNeedsCollection = true;
		Pair.Value.NextCollectionTime = 0.0;
	}
}

void ULCOVisibilityRegionSubsystem::HandleLevelChanged(ULevel* Level, UWorld* World)
{
	if (World == GetWorld()) InvalidateCollections();
}

void ULCOVisibilityRegionSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (World != GetWorld()) return;
	bShuttingDown = true;
	RestoreAll();
	ClearNPCTracking();
	if (GEngine) GEngine->RemoveOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()));
}

void ULCOVisibilityRegionSubsystem::Tick(float DeltaTime)
{
	if (bShuttingDown || !GetWorld() || !GetWorld()->HasBegunPlay()) return;
	const bool bEnabled = CVarVisibilityEnable.GetValueOnGameThread() != 0;
	if (!bEnabled)
	{
		if (bPreviouslyEnabled)
		{
			RestoreAll();
			CurrentRegions.Reset();
			VisibleRegions.Reset();
			for (const auto& Pair : Regions) VisibleRegions.Add(Pair.Key);
		}
		bPreviouslyEnabled = false;
		UpdateDebugDisplay(false);
		return;
	}
	bPreviouslyEnabled = true;

	for (auto It = Regions.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			RestoreRegion(It.Value());
			ReleaseRegionOwnership(It.Key());
			It.RemoveCurrent();
		}
	}
	KeepBoxes.RemoveAll([](const TWeakObjectPtr<ALCOVisibilityKeepBox>& Box) { return !Box.IsValid(); });

	// 매 프레임 겹침을 다시 확인해 로드, 텔레포트, Pawn 교체 이후에도 현재 위치를 반영한다.
	CurrentRegions.Reset();
	VisibleRegions.Reset();
	const APawn* PlayerPawn = nullptr;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController() && PC->GetPawn())
		{
			PlayerPawn = PC->GetPawn();
			break;
		}
	}
	bool bShowAll = false;
	for (const auto& Pair : Regions)
	{
		ALCOVisibilityRegion* Region = Pair.Key.Get();
		if (!Region) continue;
		if (Region->bAlwaysVisible) VisibleRegions.Add(Region);
		if (!Region->OverlapsPlayer(PlayerPawn)) continue;
		CurrentRegions.Add(Region);
		VisibleRegions.Add(Region);
		bShowAll |= Region->bShowAllWhenInside;
		for (ALCOVisibilityRegion* Neighbor : Region->VisibleNeighbors)
		{
			if (IsValid(Neighbor) && Regions.Contains(Neighbor)) VisibleRegions.Add(Neighbor);
		}
	}
	bShowAll |= CurrentRegions.IsEmpty();
	for (auto& Pair : Regions)
	{
		if (bShowAll) VisibleRegions.Add(Pair.Key);
		ApplyRegionVisibility(Pair.Key.Get(), Pair.Value, VisibleRegions.Contains(Pair.Key));
	}
	if (CVarVisibilityNPC.GetValueOnGameThread() == 0) RestoreAllNPCs();
	UpdateDebugDisplay(true);
}

bool ULCOVisibilityRegionSubsystem::IsInKeepBox(const FVector& Center) const
{
	for (const TWeakObjectPtr<ALCOVisibilityKeepBox>& Box : KeepBoxes)
	{
		if (Box.IsValid() && Box->IsLocationInside(Center)) return true;
	}
	return false;
}

bool ULCOVisibilityRegionSubsystem::ExceedsAnyRegion(const FBoxSphereBounds& Bounds) const
{
	for (const auto& Pair : Regions)
	{
		const ALCOVisibilityRegion* Region = Pair.Key.Get();
		if (Region && Region->IsLocationInside(Bounds.Origin) && !Region->ContainsComponentBounds(Bounds)) return true;
	}
	return false;
}

void ULCOVisibilityRegionSubsystem::CollectTargets(ALCOVisibilityRegion* Region, FLCOVisibilityRegionCache& Cache)
{
	const double StartTime = FPlatformTime::Seconds();
	int32 AutoExcluded = 0;
	int32 KeepBoxExcluded = 0;
	for (auto It = ComponentOwners.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !It.Value().IsValid()) It.RemoveCurrent();
	}

	// KeepBox나 Region이 늦게 로드되면 기존 캐시에도 예외를 다시 적용한다.
	for (int32 Index = Cache.Components.Num() - 1; Index >= 0; --Index)
	{
		USceneComponent* Component = Cache.Components[Index].Get();
		const bool bKeep = Component && !IsExcludedActor(Component->GetOwner())
			&& Region->IsLocationInside(Component->Bounds.Origin)
			&& !IsInKeepBox(Component->Bounds.Origin) && !ExceedsAnyRegion(Component->Bounds);
		if (!bKeep)
		{
			if (Cache.HiddenComponents.Remove(Cache.Components[Index]) > 0 && Component)
			{
				Component->SetVisibility(true, false);
			}
			ComponentOwners.Remove(Cache.Components[Index]);
			Cache.Components.RemoveAtSwap(Index);
		}
	}

	// GetLevels는 스트리밍된 LevelInstance 하위 레벨도 포함한다.
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		if (!IsValid(Level)) continue;
		for (AActor* Actor : Level->Actors)
		{
			if (IsExcludedActor(Actor)) continue;
			TInlineComponentArray<USceneComponent*> Components(Actor);
			for (USceneComponent* Component : Components)
			{
				if (!IsValid(Component) || !Component->IsRegistered()
					|| (!Component->IsA<UPrimitiveComponent>() && !Component->IsA<ULightComponent>())
					|| Component->bHiddenInGame || !Component->IsVisible()
					|| !Region->IsLocationInside(Component->Bounds.Origin)) continue;
				if (IsInKeepBox(Component->Bounds.Origin))
				{
					++KeepBoxExcluded;
					continue;
				}
				if (ExceedsAnyRegion(Component->Bounds))
				{
					++AutoExcluded;
					continue;
				}
				if (ComponentOwners.Contains(Component)) continue;
				ComponentOwners.Add(Component, Region);
				Cache.Components.Add(Component);
			}
		}
	}
	Cache.bNeedsCollection = false;
	Cache.NextCollectionTime = FPlatformTime::Seconds() + 0.5;
	UE_LOG(LogLCOVisibility, Log, TEXT("[LCOVisibility] %s: cached=%d, auto-excluded=%d, KeepBox-excluded=%d, %.3f ms"),
		*Region->GetName(), Cache.Components.Num(), AutoExcluded, KeepBoxExcluded, (FPlatformTime::Seconds() - StartTime) * 1000.0);
}

void ULCOVisibilityRegionSubsystem::ApplyRegionVisibility(ALCOVisibilityRegion* Region, FLCOVisibilityRegionCache& Cache, bool bVisible)
{
	if (!Region) return;
	if (bVisible)
	{
		if (Cache.bHidden) RestoreRegion(Cache);
		return;
	}
	bool bCollected = false;
	if ((Cache.bNeedsCollection || Cache.Components.IsEmpty()) && FPlatformTime::Seconds() >= Cache.NextCollectionTime)
	{
		CollectTargets(Region, Cache);
		bCollected = true;
	}
	if (!Cache.bHidden || bCollected)
	{
		for (const TWeakObjectPtr<USceneComponent>& WeakComponent : Cache.Components)
		{
			USceneComponent* Component = WeakComponent.Get();
			if (Component && !Cache.HiddenComponents.Contains(WeakComponent) && !Component->bHiddenInGame
				&& Component->IsVisible() && !IsExcludedActor(Component->GetOwner()))
			{
				Component->SetVisibility(false, false);
				Cache.HiddenComponents.Add(WeakComponent);
			}
		}
		Cache.bHidden = true;
	}
}

void ULCOVisibilityRegionSubsystem::RestoreRegion(FLCOVisibilityRegionCache& Cache)
{
	for (const TWeakObjectPtr<USceneComponent>& Component : Cache.HiddenComponents)
	{
		if (Component.IsValid()) Component->SetVisibility(true, false);
	}
	Cache.HiddenComponents.Empty();
	Cache.bHidden = false;
}

void ULCOVisibilityRegionSubsystem::RestoreAll()
{
	for (auto& Pair : Regions) RestoreRegion(Pair.Value);
	RestoreAllNPCs();
}

void ULCOVisibilityRegionSubsystem::RefreshNPCList()
{
	if (bShuttingDown || !GetWorld()) return;
	TSet<TWeakObjectPtr<ALCONPCBase>> Found;
	for (TActorIterator<ALCONPCBase> It(GetWorld()); It; ++It)
	{
		ALCONPCBase* NPC = *It;
		if (!IsValid(NPC) || NPC->IsPlayerControlled()) continue;
		Found.Add(NPC);
		NPCs.FindOrAdd(NPC);
		NPC->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleNPCEndPlay);
		NPC->OnConversationStarted.AddUniqueDynamic(this, &ThisClass::HandleNPCConversationStarted);
	}
	for (auto It = NPCs.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !Found.Contains(It.Key()))
		{
			RestoreNPC(It.Value());
			if (ALCONPCBase* NPC = It.Key().Get())
			{
				NPC->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleNPCEndPlay);
				NPC->OnConversationStarted.RemoveDynamic(this, &ThisClass::HandleNPCConversationStarted);
			}
			It.RemoveCurrent();
		}
	}
}

bool ULCOVisibilityRegionSubsystem::ShouldHideNPC(const ALCONPCBase* NPC) const
{
	if (!IsValid(NPC) || NPC->IsPlayerControlled() || NPC->IsInConversation() || NPC->ActorHasTag(NoZoneHideTag)) return false;
	bool bInsideHiddenRegion = false;
	for (const auto& Pair : Regions)
	{
		const ALCOVisibilityRegion* Region = Pair.Key.Get();
		if (!Region || !Region->IsLocationInside(NPC->GetActorLocation())) continue;
		// 경계에서 하나라도 표시 중인 구역에 속하면 NPC도 표시한다.
		if (!Pair.Value.bHidden) return false;
		bInsideHiddenRegion = true;
	}
	return bInsideHiddenRegion;
}

void ULCOVisibilityRegionSubsystem::UpdateNPCVisibility()
{
	if (bShuttingDown) return;
	if (CVarVisibilityEnable.GetValueOnGameThread() == 0 || CVarVisibilityNPC.GetValueOnGameThread() == 0)
	{
		RestoreAllNPCs();
		return;
	}
	for (auto It = NPCs.CreateIterator(); It; ++It)
	{
		ALCONPCBase* NPC = It.Key().Get();
		if (!NPC)
		{
			RestoreNPC(It.Value());
			It.RemoveCurrent();
			continue;
		}
		const bool bShouldHide = ShouldHideNPC(NPC);
		if (bShouldHide == It.Value().bHidden) continue;
		if (bShouldHide) HideNPC(NPC, It.Value());
		else RestoreNPC(It.Value());
	}
}

void ULCOVisibilityRegionSubsystem::HideNPC(ALCONPCBase* NPC, FLCOVisibilityNPCCache& Cache)
{
	TArray<AActor*> Actors;
	NPC->GetAttachedActors(Actors, true, true);
	Actors.Add(NPC);
	for (AActor* Actor : Actors)
	{
		if (!IsValid(Actor)) continue;
		// 다른 Pawn과 그 부착물, 특히 플레이어 쪽 컴포넌트는 절대 숨기지 않는다.
		bool bAttachedToOtherPawn = false;
		for (const AActor* Parent = Actor; Parent && Parent != NPC; Parent = Parent->GetAttachParentActor())
		{
			if (Parent->IsA<APawn>())
			{
				bAttachedToOtherPawn = true;
				break;
			}
		}
		if (bAttachedToOtherPawn) continue;
		TInlineComponentArray<UPrimitiveComponent*> Components(Actor);
		for (UPrimitiveComponent* Component : Components)
		{
			if (!IsValid(Component) || Component->bHiddenInGame || !Component->IsVisible()) continue;
			Component->SetVisibility(false, false);
			Cache.HiddenComponents.Add(Component);
		}
	}
	Cache.bHidden = true;
}

void ULCOVisibilityRegionSubsystem::RestoreNPC(FLCOVisibilityNPCCache& Cache)
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Component : Cache.HiddenComponents)
	{
		if (Component.IsValid()) Component->SetVisibility(true, false);
	}
	Cache.HiddenComponents.Empty();
	Cache.bHidden = false;
}

void ULCOVisibilityRegionSubsystem::RestoreAllNPCs()
{
	for (auto& Pair : NPCs)
	{
		if (Pair.Value.bHidden) RestoreNPC(Pair.Value);
	}
}

void ULCOVisibilityRegionSubsystem::ClearNPCTracking()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(NPCListTimer);
		World->GetTimerManager().ClearTimer(NPCVisibilityTimer);
	}
	RestoreAllNPCs();
	for (const auto& Pair : NPCs)
	{
		if (ALCONPCBase* NPC = Pair.Key.Get())
		{
			NPC->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleNPCEndPlay);
			NPC->OnConversationStarted.RemoveDynamic(this, &ThisClass::HandleNPCConversationStarted);
		}
	}
	NPCs.Empty();
}

void ULCOVisibilityRegionSubsystem::HandleNPCEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	if (ALCONPCBase* NPC = Cast<ALCONPCBase>(Actor))
	{
		if (FLCOVisibilityNPCCache* Cache = NPCs.Find(NPC)) RestoreNPC(*Cache);
		NPCs.Remove(NPC);
		NPC->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleNPCEndPlay);
		NPC->OnConversationStarted.RemoveDynamic(this, &ThisClass::HandleNPCConversationStarted);
	}
}

void ULCOVisibilityRegionSubsystem::HandleNPCConversationStarted(AActor* Partner)
{
	// 대화 시작 알림에서 즉시 복구한다. 비공개 UI 상태에 접근하지 않는다.
	UpdateNPCVisibility();
}

void ULCOVisibilityRegionSubsystem::ReleaseRegionOwnership(const TWeakObjectPtr<ALCOVisibilityRegion>& Region)
{
	for (auto It = ComponentOwners.CreateIterator(); It; ++It)
	{
		if (It.Value() == Region) It.RemoveCurrent();
	}
}

void ULCOVisibilityRegionSubsystem::UpdateDebugDisplay(bool bEnabled) const
{
	if (!GEngine) return;
	const uint64 Key = static_cast<uint64>(GetUniqueID());
	if (CVarVisibilityDebug.GetValueOnGameThread() == 0)
	{
		GEngine->RemoveOnScreenDebugMessage(Key);
		return;
	}
	TSet<TWeakObjectPtr<ALCOVisibilityRegion>> HiddenRegions;
	int32 HiddenCount = 0;
	for (const auto& Pair : Regions)
	{
		if (Pair.Value.bHidden) HiddenRegions.Add(Pair.Key);
		for (const TWeakObjectPtr<USceneComponent>& Component : Pair.Value.HiddenComponents)
		{
			if (Component.IsValid()) ++HiddenCount;
		}
	}
	TArray<FString> HiddenNPCNames;
	for (const auto& Pair : NPCs)
	{
		if (Pair.Key.IsValid() && Pair.Value.bHidden) HiddenNPCNames.Add(Pair.Key->GetName());
	}
	HiddenNPCNames.Sort();
	const FString NPCNames = HiddenNPCNames.IsEmpty() ? TEXT("(none)") : FString::Join(HiddenNPCNames, TEXT(", "));
	const FString Message = FString::Printf(TEXT("LCO Visibility: %s | Hidden components: %d\nCurrent: %s\nVisible: %s\nHidden: %s\nHidden NPCs: %d | %s"),
		bEnabled ? TEXT("ON") : TEXT("OFF (all restored)"), HiddenCount,
		*RegionNames(CurrentRegions), *RegionNames(VisibleRegions), *RegionNames(HiddenRegions), HiddenNPCNames.Num(), *NPCNames);
	GEngine->AddOnScreenDebugMessage(Key, 0.f, FColor::Cyan, Message);
}
