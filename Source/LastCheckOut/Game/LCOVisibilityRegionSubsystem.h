#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "LCOVisibilityRegionSubsystem.generated.h"

class ALCOVisibilityRegion;
class ALCOVisibilityKeepBox;
class USceneComponent;
class ULevel;
class ALCONPCBase;
class UPrimitiveComponent;

struct FLCOVisibilityNPCCache
{
	TSet<TWeakObjectPtr<UPrimitiveComponent>> HiddenComponents;
	bool bHidden = false;
};

struct FLCOVisibilityRegionCache
{
	TArray<TWeakObjectPtr<USceneComponent>> Components;
	TSet<TWeakObjectPtr<USceneComponent>> HiddenComponents;
	bool bHidden = false;
	bool bNeedsCollection = true;
	double NextCollectionTime = 0.0;
};

// 레벨을 언로드하지 않고 장식 컴포넌트의 렌더링 가시성만 전환한다.
UCLASS()
class LASTCHECKOUT_API ULCOVisibilityRegionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void RegisterRegion(ALCOVisibilityRegion* Region);
	void UnregisterRegion(ALCOVisibilityRegion* Region);
	void RegisterKeepBox(ALCOVisibilityKeepBox* KeepBox);
	void UnregisterKeepBox(ALCOVisibilityKeepBox* KeepBox);

private:
	void InvalidateCollections();
	void HandleLevelChanged(ULevel* Level, UWorld* World);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void CollectTargets(ALCOVisibilityRegion* Region, FLCOVisibilityRegionCache& Cache);
	void ApplyRegionVisibility(ALCOVisibilityRegion* Region, FLCOVisibilityRegionCache& Cache, bool bVisible);
	void RestoreRegion(FLCOVisibilityRegionCache& Cache);
	void RestoreAll();
	void RefreshNPCList();
	void UpdateNPCVisibility();
	bool ShouldHideNPC(const ALCONPCBase* NPC) const;
	void HideNPC(ALCONPCBase* NPC, FLCOVisibilityNPCCache& Cache);
	void RestoreNPC(FLCOVisibilityNPCCache& Cache);
	void RestoreAllNPCs();
	void ClearNPCTracking();

	UFUNCTION()
	void HandleNPCEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UFUNCTION()
	void HandleNPCConversationStarted(AActor* Partner);
	void ReleaseRegionOwnership(const TWeakObjectPtr<ALCOVisibilityRegion>& Region);
	bool IsInKeepBox(const FVector& Center) const;
	bool ExceedsAnyRegion(const FBoxSphereBounds& Bounds) const;
	void UpdateDebugDisplay(bool bEnabled) const;

	TMap<TWeakObjectPtr<ALCOVisibilityRegion>, FLCOVisibilityRegionCache> Regions;
	TArray<TWeakObjectPtr<ALCOVisibilityKeepBox>> KeepBoxes;
	TMap<TWeakObjectPtr<USceneComponent>, TWeakObjectPtr<ALCOVisibilityRegion>> ComponentOwners;
	TSet<TWeakObjectPtr<ALCOVisibilityRegion>> CurrentRegions;
	TSet<TWeakObjectPtr<ALCOVisibilityRegion>> VisibleRegions;
	TMap<TWeakObjectPtr<ALCONPCBase>, FLCOVisibilityNPCCache> NPCs;
	FTimerHandle NPCListTimer;
	FTimerHandle NPCVisibilityTimer;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;
	FDelegateHandle WorldCleanupHandle;
	bool bShuttingDown = false;
	bool bPreviouslyEnabled = true;
};
