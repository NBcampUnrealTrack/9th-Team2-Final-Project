#include "Core/LCOAchievementSubsystem.h"
#include "LastCheckOut.h"
#include "Core/LCOAchievementSaveGame.h"
#include "Story/LCOStorySubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "Interaction/Reveal/LCORevealDiscoveryComponent.h"
#include "NPC/LCONPCBase.h"
#include "Player/LCOPlayerCharacter.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "GameFramework/Controller.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"
#include "TimerManager.h"

namespace LCOAchievementPrivate
{
	const FString SlotName = TEXT("LCO_Achievements");
	constexpr int32 UserIndex = 0;
	constexpr float SaveDelay = 2.f;
	const FString TagPrefix = TEXT("Ach.");

	// 코드에서 직접 달성시키는 도전과제 ID
	const FName ActClear[] = { TEXT("ACH_ACT1_CLEAR"), TEXT("ACH_ACT2_CLEAR"), TEXT("ACH_ACT3_CLEAR"), TEXT("ACH_ACT4_CLEAR") };
	const FName NotebookAll(TEXT("ACH_NOTEBOOK_ALL"));
	const FName DeductionFirst(TEXT("ACH_DEDUCTION_FIRST"));
	const FName DeductionAll(TEXT("ACH_DEDUCTION_ALL"));
	const FName PuzzleFirst(TEXT("ACH_PUZZLE_FIRST"));
	const FName PuzzleAll(TEXT("ACH_PUZZLE_ALL"));
	const FName PuzzleNoFail(TEXT("ACH_PUZZLE_NOFAIL"));
	const FName Consume(TEXT("ACH_CONSUME_10"));
	const FName FlashlightTime(TEXT("ACH_FLASHLIGHT_10MIN"));

	// 손전등 시간은 이 초만큼 모일 때마다 진행도에 더함 (매초 저장 방지)
	constexpr int32 FlashlightProgressStep = 10;

	ULCOAchievementSubsystem* GetFromWorld(UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<ULCOAchievementSubsystem>() : nullptr;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLCOAchListCommand(
	TEXT("LCO.Ach.List"),
	TEXT("도전과제 목록과 진행도 출력"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const ULCOAchievementSubsystem* Achievements = LCOAchievementPrivate::GetFromWorld(World))
		{
			Achievements->LogList();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GLCOAchCheckTagsCommand(
	TEXT("LCO.Ach.CheckTags"),
	TEXT("열린 맵에 배치된 Ach. 태그 액터 개수 출력"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const ULCOAchievementSubsystem* Achievements = LCOAchievementPrivate::GetFromWorld(World))
		{
			Achievements->LogTagsInWorld(World);
		}
	}));

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs GLCOAchResetCommand(
	TEXT("LCO.Ach.Reset"),
	TEXT("도전과제 진행도 초기화 (개발용, 스팀 기록은 그대로)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULCOAchievementSubsystem* Achievements = LCOAchievementPrivate::GetFromWorld(World))
		{
			Achievements->ResetAll();
		}
	}));
#endif

void ULCOAchievementSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (AchievementTablePath.IsNull())
	{
		AchievementTablePath = FSoftObjectPath(TEXT("/Game/Data/DT/DT_Achievements.DT_Achievements"));
	}
	AchievementTable = Cast<UDataTable>(AchievementTablePath.TryLoad());

	LoadData();

	if (ULCOStorySubsystem* Story = Collection.InitializeDependency<ULCOStorySubsystem>())
	{
		Story->OnReportResolved.AddUniqueDynamic(this, &ThisClass::HandleReportResolved);
		Story->OnChapterAdvanced.AddUniqueDynamic(this, &ThisClass::HandleChapterAdvanced);
	}
	if (ULCONotebookSubsystem* Notebook = Collection.InitializeDependency<ULCONotebookSubsystem>())
	{
		Notebook->OnNotebookEntryAdded.AddUniqueDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetOnPawnControllerChanged().AddUniqueDynamic(this, &ThisClass::HandlePawnControllerChanged);
	}

	WorldInitHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &ThisClass::HandleWorldActorsInitialized);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Initialize (Table = %s, Rows = %d, Unlocked = %d)"),
		*GetNameSafe(AchievementTable), AchievementTable ? AchievementTable->GetRowMap().Num() : 0, Data ? Data->UnlockedIDs.Num() : 0);

	if (!AchievementTable)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] DataTable not found: %s"), *AchievementTablePath.ToString());
	}
}

void ULCOAchievementSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitHandle);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);

	FlushFlashlightTime();
	UnbindPlayer();
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetOnPawnControllerChanged().RemoveDynamic(this, &ThisClass::HandlePawnControllerChanged);
	}

	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(SaveTimer);
	}
	if (bDirty)
	{
		SaveNow();
	}

	Super::Deinitialize();
}

ULCOAchievementSubsystem* ULCOAchievementSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<ULCOAchievementSubsystem>() : nullptr;
}

const FLCOAchievementRow* ULCOAchievementSubsystem::FindRow(FName AchievementID) const
{
	return AchievementTable ? AchievementTable->FindRow<FLCOAchievementRow>(AchievementID, TEXT("LCOAchievement"), false) : nullptr;
}

void ULCOAchievementSubsystem::Unlock(FName AchievementID)
{
	if (!Data || AchievementID.IsNone() || IsUnlocked(AchievementID))
	{
		return;
	}

	const FLCOAchievementRow* Row = FindRow(AchievementID);
	if (!Row)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] Unknown ID: %s"), *AchievementID.ToString());
		return;
	}

	Data->UnlockedIDs.Add(AchievementID);
	SaveNow();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Unlocked: %s"), *AchievementID.ToString());

	SendToPlatform(AchievementID, *Row);
	OnAchievementUnlocked.Broadcast(AchievementID);
}

void ULCOAchievementSubsystem::AddProgress(FName AchievementID, int32 Amount)
{
	if (!Data || Amount <= 0 || IsUnlocked(AchievementID))
	{
		return;
	}

	const FLCOAchievementRow* Row = FindRow(AchievementID);
	if (!Row || Row->Type != ELCOAchievementType::Count)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] AddProgress: %s is not a Count achievement"), *AchievementID.ToString());
		return;
	}

	int32& Current = Data->Progress.FindOrAdd(AchievementID);
	Current += Amount;
	MarkDirty();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] %s: %d / %d"), *AchievementID.ToString(), Current, Row->TargetCount);

	CheckComplete(AchievementID, *Row, Current);
}

void ULCOAchievementSubsystem::AddUnique(FName AchievementID, FName Key)
{
	if (!Data || Key.IsNone() || IsUnlocked(AchievementID))
	{
		return;
	}

	const FLCOAchievementRow* Row = FindRow(AchievementID);
	if (!Row || Row->Type != ELCOAchievementType::Unique)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] AddUnique: %s is not a Unique achievement"), *AchievementID.ToString());
		return;
	}

	FLCOAchievementKeys& Entry = Data->UniqueKeys.FindOrAdd(AchievementID);
	if (Entry.Keys.Contains(Key))
	{
		return;
	}
	Entry.Keys.Add(Key);
	MarkDirty();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] %s: %d / %d (%s)"), *AchievementID.ToString(), Entry.Keys.Num(), Row->TargetCount, *Key.ToString());

	CheckComplete(AchievementID, *Row, Entry.Keys.Num());
}

void ULCOAchievementSubsystem::HandleActorInteracted(const AActor* Actor)
{
	if (!IsValid(Actor) || !AchievementTable)
	{
		return;
	}

	for (const TPair<FName, uint8*>& Pair : AchievementTable->GetRowMap())
	{
		const FLCOAchievementRow* Row = reinterpret_cast<const FLCOAchievementRow*>(Pair.Value);
		if (!Row)
		{
			continue;
		}

		const bool bTagMatch = !Row->ActorTag.IsNone() && Actor->ActorHasTag(Row->ActorTag);
		const bool bClassMatch = Row->ActorClass && Actor->IsA(Row->ActorClass);
		if (!bTagMatch && !bClassMatch)
		{
			continue;
		}

		switch (Row->Type)
		{
		case ELCOAchievementType::Once:
			Unlock(Pair.Key);
			break;
		case ELCOAchievementType::Count:
			AddProgress(Pair.Key, 1);
			break;
		case ELCOAchievementType::Unique:
			AddUnique(Pair.Key, MakeUniqueKey(Actor));
			break;
		}
	}
}

void ULCOAchievementSubsystem::CheckComplete(FName AchievementID, const FLCOAchievementRow& Row, int32 Current)
{
	if (Row.TargetCount <= 0)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] %s: TargetCount is 0 (not set yet)"), *AchievementID.ToString());
		return;
	}

	if (Current >= Row.TargetCount)
	{
		Unlock(AchievementID);
	}
}

bool ULCOAchievementSubsystem::IsUnlocked(FName AchievementID) const
{
	return Data && Data->UnlockedIDs.Contains(AchievementID);
}

int32 ULCOAchievementSubsystem::GetProgress(FName AchievementID) const
{
	if (!Data)
	{
		return 0;
	}
	if (const int32* Count = Data->Progress.Find(AchievementID))
	{
		return *Count;
	}
	if (const FLCOAchievementKeys* Entry = Data->UniqueKeys.Find(AchievementID))
	{
		return Entry->Keys.Num();
	}
	return IsUnlocked(AchievementID) ? 1 : 0;
}

FName ULCOAchievementSubsystem::MakeActorKey(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return NAME_None;
	}

	const ULevel* Level = Actor->GetLevel();
	const UWorld* World = Actor->GetWorld();
	if (const ULevelInstanceSubsystem* LevelInstances = World ? World->GetSubsystem<ULevelInstanceSubsystem>() : nullptr)
	{
		if (const AActor* Owner = Cast<AActor>(LevelInstances->GetOwningLevelInstance(Level)))
		{
			return FName(*(MakeActorKey(Owner).ToString() + TEXT(".") + Actor->GetFName().ToString()));
		}
	}

	const FString LevelPackageName = Level ? UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()) : FString();
	return FName(*(LevelPackageName + TEXT(".") + Actor->GetFName().ToString()));
}

FName ULCOAchievementSubsystem::MakeUniqueKey(const AActor* Actor)
{
	if (const ALCONPCBase* NPC = Cast<ALCONPCBase>(Actor))
	{
		if (!NPC->GetNPCId().IsNone())
		{
			return NPC->GetNPCId();
		}
	}
	return MakeActorKey(Actor);
}

void ULCOAchievementSubsystem::HandleReportResolved(ELCOStoryFlag PresentedKeyword, ELCOReportResult Result)
{
	if (Result == ELCOReportResult::Chapter1Clear)
	{
		Unlock(LCOAchievementPrivate::ActClear[0]);
	}
}

void ULCOAchievementSubsystem::HandleChapterAdvanced(FName CompletedChapterID, FName NewChapterID)
{
	// Chapter2 → ACT2, Chapter3 → ACT3, Chapter4 → ACT4
	for (int32 Index = 1; Index < UE_ARRAY_COUNT(LCOAchievementPrivate::ActClear); ++Index)
	{
		if (CompletedChapterID == FName(*FString::Printf(TEXT("Chapter%d"), Index + 1)))
		{
			Unlock(LCOAchievementPrivate::ActClear[Index]);
			return;
		}
	}
}

void ULCOAchievementSubsystem::HandleNotebookEntryAdded(const FLCONotebookEntry& Entry)
{
	using namespace LCOAchievementPrivate;

	if (Entry.Category == ELCONotebookCategory::Clue)
	{
		AddUnique(NotebookAll, Entry.EntryID);
	}
	else if (Entry.Category == ELCONotebookCategory::Deduction)
	{
		Unlock(DeductionFirst);
		AddUnique(DeductionAll, Entry.EntryID);
	}
}

FName ULCOAchievementSubsystem::GetPuzzleKey(const ALCOPuzzleBase* Puzzle)
{
	if (!IsValid(Puzzle))
	{
		return NAME_None;
	}
	return Puzzle->GetPuzzleID().IsNone() ? MakeActorKey(Puzzle) : Puzzle->GetPuzzleID();
}

void ULCOAchievementSubsystem::HandlePuzzleSolved(ALCOPuzzleBase* Puzzle)
{
	using namespace LCOAchievementPrivate;

	const FName Key = GetPuzzleKey(Puzzle);
	if (Key.IsNone())
	{
		return;
	}

	Unlock(PuzzleFirst);
	AddUnique(PuzzleAll, Key);
	if (!FailedPuzzles.Contains(Key))
	{
		Unlock(PuzzleNoFail);
	}
}

void ULCOAchievementSubsystem::HandlePuzzleFailed(ALCOPuzzleBase* Puzzle)
{
	const FName Key = GetPuzzleKey(Puzzle);
	if (!Key.IsNone())
	{
		FailedPuzzles.Add(Key);
	}
}

void ULCOAchievementSubsystem::HandleRevealDiscovered(ULCORevealDiscoveryComponent* Discovery)
{
	if (Discovery)
	{
		HandleActorInteracted(Discovery->GetOwner());
	}
}

void ULCOAchievementSubsystem::HandlePawnControllerChanged(APawn* Pawn, AController* Controller)
{
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(Pawn);
	if (!Player || !Controller || !Controller->IsLocalPlayerController() || BoundPlayer.Get() == Player)
	{
		return;
	}

	FlushFlashlightTime();
	UnbindPlayer();

	BoundPlayer = Player;
	Player->OnFlashlightToggled.AddUniqueDynamic(this, &ThisClass::HandleFlashlightToggled);

	if (ULCOQuickSlotComponent* QuickSlot = Player->FindComponentByClass<ULCOQuickSlotComponent>())
	{
		QuickSlot->OnQuickSlotItemUsed.AddUniqueDynamic(this, &ThisClass::HandleQuickSlotItemUsed);
		BoundQuickSlot = QuickSlot;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Bound player %s (QuickSlot = %s)"),
		*Player->GetName(), BoundQuickSlot.IsValid() ? TEXT("true") : TEXT("false"));

	// 손전등을 켠 채 맵을 넘어온 경우
	HandleFlashlightToggled(Player->IsFlashlightOn());
}

void ULCOAchievementSubsystem::UnbindPlayer()
{
	if (ALCOPlayerCharacter* Player = BoundPlayer.Get())
	{
		Player->OnFlashlightToggled.RemoveDynamic(this, &ThisClass::HandleFlashlightToggled);
		Player->GetWorldTimerManager().ClearTimer(FlashlightTimer);
	}
	if (ULCOQuickSlotComponent* QuickSlot = BoundQuickSlot.Get())
	{
		QuickSlot->OnQuickSlotItemUsed.RemoveDynamic(this, &ThisClass::HandleQuickSlotItemUsed);
	}

	BoundPlayer.Reset();
	BoundQuickSlot.Reset();
	FlashlightTimer.Invalidate();
}

void ULCOAchievementSubsystem::HandleQuickSlotItemUsed(int32 SlotIndex, FName ItemID)
{
	AddProgress(LCOAchievementPrivate::Consume, 1);
}

void ULCOAchievementSubsystem::HandleFlashlightToggled(bool bIsOn)
{
	ALCOPlayerCharacter* Player = BoundPlayer.Get();
	if (!Player)
	{
		return;
	}

	FTimerManager& TimerManager = Player->GetWorldTimerManager();
	if (bIsOn && !IsUnlocked(LCOAchievementPrivate::FlashlightTime))
	{
		if (!TimerManager.IsTimerActive(FlashlightTimer))
		{
			TimerManager.SetTimer(FlashlightTimer, FTimerDelegate::CreateUObject(this, &ThisClass::TickFlashlight), 1.f, true);
		}
	}
	else
	{
		TimerManager.ClearTimer(FlashlightTimer);
		FlushFlashlightTime();
	}
}

void ULCOAchievementSubsystem::TickFlashlight()
{
	const ALCOPlayerCharacter* Player = BoundPlayer.Get();
	if (!Player || !Player->IsFlashlightOn())
	{
		HandleFlashlightToggled(false);
		return;
	}

	++PendingFlashlightSeconds;
	if (PendingFlashlightSeconds >= LCOAchievementPrivate::FlashlightProgressStep)
	{
		FlushFlashlightTime();
	}
}

void ULCOAchievementSubsystem::FlushFlashlightTime()
{
	if (PendingFlashlightSeconds <= 0)
	{
		return;
	}

	const int32 Seconds = PendingFlashlightSeconds;
	PendingFlashlightSeconds = 0;
	AddProgress(LCOAchievementPrivate::FlashlightTime, Seconds);

	// 달성되면 더 셀 필요 없음
	if (IsUnlocked(LCOAchievementPrivate::FlashlightTime))
	{
		if (ALCOPlayerCharacter* Player = BoundPlayer.Get())
		{
			Player->GetWorldTimerManager().ClearTimer(FlashlightTimer);
		}
	}
}

void ULCOAchievementSubsystem::HandleWorldActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	for (ULevel* Level : World->GetLevels())
	{
		BindLevelActors(Level);
	}
}

void ULCOAchievementSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (World && World->IsGameWorld() && World->GetGameInstance() == GetGameInstance())
	{
		BindLevelActors(Level);
	}
}

void ULCOAchievementSubsystem::BindLevelActors(ULevel* Level)
{
	if (!Level)
	{
		return;
	}

	int32 Puzzles = 0;
	int32 Reveals = 0;
	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		if (ALCOPuzzleBase* Puzzle = Cast<ALCOPuzzleBase>(Actor))
		{
			Puzzle->OnSolved.AddUniqueDynamic(this, &ThisClass::HandlePuzzleSolved);
			Puzzle->OnFailed.AddUniqueDynamic(this, &ThisClass::HandlePuzzleFailed);
			++Puzzles;
		}

		TArray<ULCORevealDiscoveryComponent*> Discoveries;
		Actor->GetComponents<ULCORevealDiscoveryComponent>(Discoveries);
		for (ULCORevealDiscoveryComponent* Discovery : Discoveries)
		{
			Discovery->OnDiscovered.AddUniqueDynamic(this, &ThisClass::HandleRevealDiscovered);
			++Reveals;
		}
	}

	if (Puzzles > 0 || Reveals > 0)
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Bound %s (Puzzles = %d, Reveals = %d)"),
			*UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()), Puzzles, Reveals);
	}
}

void ULCOAchievementSubsystem::SendToPlatform(FName AchievementID, const FLCOAchievementRow& Row) const
{
	const FName APIName = Row.SteamAPIName.IsNone() ? AchievementID : Row.SteamAPIName;

	// 스팀 연결은 Online Subsystem Steam 설정 후 추가 (지금은 로그만)
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] SendToPlatform: %s"), *APIName.ToString());
}

void ULCOAchievementSubsystem::LoadData()
{
	using namespace LCOAchievementPrivate;

	if (UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
	{
		Data = Cast<ULCOAchievementSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
	}
	if (!Data)
	{
		Data = Cast<ULCOAchievementSaveGame>(UGameplayStatics::CreateSaveGameObject(ULCOAchievementSaveGame::StaticClass()));
	}
}

void ULCOAchievementSubsystem::MarkDirty()
{
	bDirty = true;

	// 연속 진행(피아노 연타 등) 때 매번 쓰지 않고 잠시 뒤 한 번 저장
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		FTimerManager& TimerManager = GameInstance->GetTimerManager();
		if (!TimerManager.IsTimerActive(SaveTimer))
		{
			TimerManager.SetTimer(SaveTimer, FTimerDelegate::CreateUObject(this, &ThisClass::SaveNow), LCOAchievementPrivate::SaveDelay, false);
		}
	}
}

void ULCOAchievementSubsystem::SaveNow()
{
	if (!Data)
	{
		return;
	}

	bDirty = false;
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(SaveTimer);
	}

	if (!UGameplayStatics::SaveGameToSlot(Data, LCOAchievementPrivate::SlotName, LCOAchievementPrivate::UserIndex))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] Save failed"));
	}
}

void ULCOAchievementSubsystem::LogList() const
{
	if (!AchievementTable)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOAchievement] No DataTable"));
		return;
	}

	for (const TPair<FName, uint8*>& Pair : AchievementTable->GetRowMap())
	{
		const FLCOAchievementRow* Row = reinterpret_cast<const FLCOAchievementRow*>(Pair.Value);
		const int32 Target = Row && Row->Type != ELCOAchievementType::Once ? Row->TargetCount : 1;
		UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] %s%s  %d / %d  %s"),
			IsUnlocked(Pair.Key) ? TEXT("[O] ") : TEXT("[ ] "), *Pair.Key.ToString(), GetProgress(Pair.Key), Target,
			Row && !Row->ActorTag.IsNone() ? *Row->ActorTag.ToString() : TEXT(""));
	}
}

void ULCOAchievementSubsystem::LogTagsInWorld(UWorld* World) const
{
	if (!World)
	{
		return;
	}

	TMap<FName, int32> Counts;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		for (const FName& Tag : It->Tags)
		{
			if (Tag.ToString().StartsWith(LCOAchievementPrivate::TagPrefix))
			{
				++Counts.FindOrAdd(Tag);
			}
		}
	}

	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Tags in %s"), *UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
	for (const TPair<FName, int32>& Pair : Counts)
	{
		UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement]   %s: %d"), *Pair.Key.ToString(), Pair.Value);
	}
	if (Counts.IsEmpty())
	{
		UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement]   (none)"));
	}
}

void ULCOAchievementSubsystem::ResetAll()
{
	Data = Cast<ULCOAchievementSaveGame>(UGameplayStatics::CreateSaveGameObject(ULCOAchievementSaveGame::StaticClass()));
	SaveNow();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOAchievement] Reset all progress (local only)"));
}
