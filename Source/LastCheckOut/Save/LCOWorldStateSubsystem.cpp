#include "Save/LCOWorldStateSubsystem.h"
#include "LastCheckOut.h"
#include "Save/LCOSaveableActor.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"

static FName GetActorSaveKey(const AActor* Actor)
{
	const ULevel* Level = Actor->GetLevel();
	const UWorld* World = Actor->GetWorld();
	const ULevelInstanceSubsystem* LevelInstances = World ? World->GetSubsystem<ULevelInstanceSubsystem>() : nullptr;
	if (LevelInstances)
	{
		if (const AActor* Owner = Cast<AActor>(LevelInstances->GetOwningLevelInstance(Level)))
		{
			// Runtime LevelInstance packages contain generated suffixes; use the stable owner chain, including nested instances.
			return FName(*(GetActorSaveKey(Owner).ToString() + TEXT(".") + Actor->GetFName().ToString()));
		}
	}

	// Qualify actor names by their level so identically named actors do not share saved state.
	const FString LevelPackageName = UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName());
	return FName(*(LevelPackageName + TEXT(".") + Actor->GetFName().ToString()));
}

void ULCOWorldStateSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAddedToWorld);
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &ThisClass::HandleLevelRemovedFromWorld);
}

void ULCOWorldStateSubsystem::Deinitialize()
{
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);

	Super::Deinitialize();
}

bool ULCOWorldStateSubsystem::IsPlayingGameWorld(const UWorld* World)
{
	// 맵 시작 전에 로드되는 레벨은 HandleMatchHasStarted의 ApplyWorldState가 처리
	// (BeginPlay 전에 적용하면 액터 BeginPlay의 초기 상태에 덮어써짐)
	// 맵 정리 중에는 기록하지 않음 (맵 이동 Capture는 TravelToLevel에서 이미 함)
	return World && World->IsGameWorld() && World->HasBegunPlay() && !World->bIsTearingDown;
}

void ULCOWorldStateSubsystem::HandleLevelAddedToWorld(ULevel* Level, UWorld* World)
{
	if (!Level || !IsPlayingGameWorld(World) || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	const FName MapKey = GetMapKey(World);
	const FLCOMapSaveState* MapState = MapStates.Find(MapKey);
	if (!MapState)
	{
		return;
	}

	// 레벨이 월드에 추가될 때는 이 레벨 액터의 BeginPlay가 끝난 뒤라 초기 상태에 덮어써지지 않음
	const int32 AppliedCount = ApplyLevelState(Level, *MapState);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] Apply (level added): %s / %s (Applied = %d)"),
		*MapKey.ToString(), *UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()), AppliedCount);
}

void ULCOWorldStateSubsystem::HandleLevelRemovedFromWorld(ULevel* Level, UWorld* World)
{
	// Level == nullptr: 맵 전체 정리 (맵 이동 Capture는 TravelToLevel에서 이미 함)
	if (!Level || !IsPlayingGameWorld(World) || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	const FName MapKey = GetMapKey(World);
	const int32 CapturedCount = CaptureLevelState(Level, MapStates.FindOrAdd(MapKey));

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] Capture (level removed): %s / %s (Actors = %d)"),
		*MapKey.ToString(), *UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()), CapturedCount);
}

int32 ULCOWorldStateSubsystem::CaptureLevelState(ULevel* Level, FLCOMapSaveState& MapState) const
{
	int32 CapturedCount = 0;
	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor) || !Actor->Implements<ULCOSaveableActor>())
		{
			continue;
		}

		MapState.Actors.Add(GetActorSaveKey(Actor), ILCOSaveableActor::Execute_SaveActorState(Actor));
		++CapturedCount;
	}
	return CapturedCount;
}

int32 ULCOWorldStateSubsystem::ApplyLevelState(ULevel* Level, const FLCOMapSaveState& MapState) const
{
	int32 AppliedCount = 0;
	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor) || !Actor->Implements<ULCOSaveableActor>())
		{
			continue;
		}

		// 기록이 없는 액터는 에디터에 배치한 상태 그대로
		if (const FLCOActorSaveState* State = MapState.Actors.Find(GetActorSaveKey(Actor)))
		{
			ILCOSaveableActor::Execute_LoadActorState(Actor, *State);
			++AppliedCount;
		}
	}
	return AppliedCount;
}

void ULCOWorldStateSubsystem::CaptureWorldState(UWorld* World)
{
	if (!World)
	{
		return;
	}

	// 이 맵의 기록 (없으면 새로 만듦)
	const FName MapKey = GetMapKey(World);
	FLCOMapSaveState& MapState = MapStates.FindOrAdd(MapKey);

	int32 CapturedCount = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || !Actor->Implements<ULCOSaveableActor>())
		{
			continue;
		}

		MapState.Actors.Add(GetActorSaveKey(Actor), ILCOSaveableActor::Execute_SaveActorState(Actor));
		++CapturedCount;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] Capture: %s (Actors = %d)"), *MapKey.ToString(), CapturedCount);
}

void ULCOWorldStateSubsystem::ApplyWorldState(UWorld* World)
{
	if (!World)
	{
		return;
	}

	const FName MapKey = GetMapKey(World);
	const FLCOMapSaveState* MapState = MapStates.Find(MapKey);
	if (!MapState)
	{
		// 처음 들어온 맵: 에디터에 배치한 상태 그대로
		UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] Apply: %s (no record)"), *MapKey.ToString());
		return;
	}

	int32 AppliedCount = 0;
	TSet<FName> SeenActorNames;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || !Actor->Implements<ULCOSaveableActor>())
		{
			continue;
		}

		// 기록이 없는 액터는 에디터에 배치한 상태 그대로
		const FName LegacyKey = Actor->GetFName();
		const bool bFirstActorWithName = !SeenActorNames.Contains(LegacyKey);
		SeenActorNames.Add(LegacyKey);
		const FLCOActorSaveState* State = MapState->Actors.Find(GetActorSaveKey(Actor));
		// Legacy saves lack level identity; only the first actor with this name may use that entry.
		if (!State && bFirstActorWithName)
		{
			State = MapState->Actors.Find(LegacyKey);
		}
		if (State)
		{
			ILCOSaveableActor::Execute_LoadActorState(Actor, *State);
			++AppliedCount;
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] Apply: %s (Applied = %d)"), *MapKey.ToString(), AppliedCount);
}

void ULCOWorldStateSubsystem::ClearAll()
{
	MapStates.Empty();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] ClearAll"));
}

void ULCOWorldStateSubsystem::RestoreAllMapStates(const TMap<FName, FLCOMapSaveState>& InMapStates)
{
	MapStates = InMapStates;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOWorldState] RestoreAllMapStates: Maps = %d"), MapStates.Num());
}

FName ULCOWorldStateSubsystem::GetMapKey(const UWorld* World)
{
	return World ? FName(*UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())) : NAME_None;
}
