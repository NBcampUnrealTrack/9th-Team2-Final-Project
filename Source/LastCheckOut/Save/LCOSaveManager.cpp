#include "Save/LCOSaveManager.h"
#include "Engine/EngineBaseTypes.h"
#include "UI/LCOLoadingSubsystem.h"
#include "LastCheckOut.h"
#include "Save/LCOSaveGame.h"
#include "Core/LCOGameInstance.h"
#include "Core/LCOPlayerNameSubsystem.h"
#include "Game/LCOGameMode.h"
#include "Player/LCOPlayerCharacter.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Save/LCOWorldStateSubsystem.h"
#include "Puzzle/LCOPuzzleSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "UObject/Package.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Controller.h"

namespace
{
	// 대화 서브시스템은 LocalPlayer 단위라 첫 번째 로컬 플레이어에서 꺼냄
	ULCODialogueSubsystem* GetDialogueSubsystem(const UGameInstance* GameInstance)
	{
		if (!GameInstance)
		{
			return nullptr;
		}

		const ULocalPlayer* LocalPlayer = GameInstance->GetFirstGamePlayer();
		return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	}

	// 이정표 서브시스템도 LocalPlayer 단위
	ULCOObjectiveGuideSubsystem* GetObjectiveGuideSubsystem(const UGameInstance* GameInstance)
	{
		if (!GameInstance)
		{
			return nullptr;
		}

		const ULocalPlayer* LocalPlayer = GameInstance->GetFirstGamePlayer();
		return LocalPlayer ? LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	}
}

void ULCOSaveManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] Initialize (HasSaveFile = %s)"),
		HasSaveFile() ? TEXT("true") : TEXT("false"));
}

FString ULCOSaveManager::GetSlotName(int32 Slot)
{
	return Slot == AutoSlot ? TEXT("LCO_AutoSave") : FString::Printf(TEXT("LCO_Save_%d"), Slot);
}

FString ULCOSaveManager::GetReadableSlotName(int32 Slot)
{
	const FString Name = GetSlotName(Slot);
	// If slot 8 was used manually before this update, keep it readable until the first autosave.
	if (Slot == AutoSlot && !UGameplayStatics::DoesSaveGameExist(Name, SaveUserIndex)) return TEXT("LCO_Save_7");
	return Name;
}

bool ULCOSaveManager::SlotExists(int32 Slot) const
{
	return Slot >= 0 && Slot <= AutoSlot && UGameplayStatics::DoesSaveGameExist(GetReadableSlotName(Slot), SaveUserIndex);
}

bool ULCOSaveManager::DeleteSaveSlot(int32 Slot)
{
	if (bIsSaving || !SlotExists(Slot)) return false;
	TArray<FString> Files = { GetSlotName(Slot) };
	if (Slot == AutoSlot) Files.Add(TEXT("LCO_Save_7"));
	bool bAllDeleted = true;
	for (const FString& File : Files)
	{
		if (!UGameplayStatics::DoesSaveGameExist(File, SaveUserIndex)) continue;
		const ULCOSaveGame* Save = Cast<ULCOSaveGame>(UGameplayStatics::LoadGameFromSlot(File, SaveUserIndex));
		const FString Snapshot = Save ? Save->PhotoSnapshot : FString();
		if (!UGameplayStatics::DeleteGameInSlot(File, SaveUserIndex))
		{
			bAllDeleted = false;
			continue;
		}
		ReleaseUnusedPhotoSnapshot(Snapshot);
		if (ULCOPhotoSubsystem* Photos = GetGameInstance()->GetSubsystem<ULCOPhotoSubsystem>()) Photos->RemoveSlotPhotos(File);
		if (LoadedSlotName == File)
		{
			LoadedSlotName.Reset();
			LoadedSaveGame = nullptr;
			bHasPendingPlayerTransform = false;
		}
	}
	SavedDialogueLines.Reset();
	return bAllDeleted;
}

const TSet<FString>& ULCOSaveManager::GetSavedDialogueLines() const
{
	if (!SavedDialogueLines.IsSet())
	{
		TSet<FString>& Lines = SavedDialogueLines.Emplace();
		for (int32 Slot = 0; Slot <= AutoSlot; ++Slot)
		{
			if (const ULCOSaveGame* Save = ReadSlot(Slot))
			{
				for (const FString& Line : Save->ReadDialogueLines)
				{
					if (!Line.IsEmpty()) Lines.Add(Line);
				}
			}
		}
	}
	return SavedDialogueLines.GetValue();
}

bool ULCOSaveManager::HasSavedDialogueLine(const FString& Line) const
{
	return GetSavedDialogueLines().Contains(Line);
}

ULCOSaveGame* ULCOSaveManager::ReadSlot(int32 Slot) const
{
	if (!SlotExists(Slot)) return nullptr;
	ULCOSaveGame* Save = Cast<ULCOSaveGame>(UGameplayStatics::LoadGameFromSlot(GetReadableSlotName(Slot), SaveUserIndex));
	return Save && !Save->MapName.IsEmpty() ? Save : nullptr;
}

bool ULCOSaveManager::GetSlotSummary(int32 Slot, FName& Chapter, FDateTime& SavedTime) const
{
	const ULCOSaveGame* Save = ReadSlot(Slot);
	if (!Save) return false;
	Chapter = Save->ChapterID;
	SavedTime = Save->SavedTime;
	return true;
}

int32 ULCOSaveManager::FindLatestSlot() const
{
	int32 LatestSlot = INDEX_NONE;
	FDateTime LatestTime;
	for (int32 Slot = 0; Slot <= AutoSlot; ++Slot)
	{
		FName Chapter;
		FDateTime SavedTime;
		if (GetSlotSummary(Slot, Chapter, SavedTime) && (LatestSlot == INDEX_NONE || SavedTime > LatestTime))
		{
			LatestTime = SavedTime;
			LatestSlot = Slot;
		}
	}
	return LatestSlot;
}

bool ULCOSaveManager::HasSaveFile() const
{
	for (int32 Slot = 0; Slot <= AutoSlot; ++Slot)
	{
		if (SlotExists(Slot)) return true;
	}
	return false;
}

void ULCOSaveManager::ReleaseUnusedPhotoSnapshot(const FString& Snapshot) const
{
	FGuid ID;
	if (!Snapshot.StartsWith(TEXT("Snapshot_")) || !FGuid::ParseExact(Snapshot.Mid(9), EGuidFormats::Digits, ID)) return;
	for (int32 Slot = 0; Slot <= AutoSlot; ++Slot)
	{
		const ULCOSaveGame* Save = ReadSlot(Slot);
		if (Save && Save->PhotoSnapshot == Snapshot) return;
	}
	if (ULCOPhotoSubsystem* Photos = GetGameInstance()->GetSubsystem<ULCOPhotoSubsystem>())
	{
		Photos->RemoveSlotPhotos(Snapshot);
	}
}

// 저장
bool ULCOSaveManager::SaveGame()
{
	for (int32 Slot = 0; Slot < ManualSlotCount; ++Slot)
	{
		if (!SlotExists(Slot)) return SaveGameToSlot(Slot);
	}
	return false;
}

bool ULCOSaveManager::SaveGameToSlot(int32 Slot, FName StateFlagOnSuccess)
{
	return Slot >= 0 && Slot < ManualSlotCount && WriteSlot(Slot, StateFlagOnSuccess);
}

void ULCOSaveManager::RequestDeductionAutosave()
{
	if (bIsSaving)
	{
		DeductionAutosaveWorld = GetGameInstance()->GetWorld();
		return;
	}
	if (!WriteSlot(AutoSlot)) UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] Deduction autosave could not start"));
}

bool ULCOSaveManager::SaveCheckpoint()
{
	UWorld* World = GetGameInstance()->GetWorld();
	ULCOSaveGame* SaveData = World ? CaptureSlotSaveData() : nullptr;
	if (!SaveData)
	{
		return false;
	}

	// Capture at the threshold even when a previous disk write has not finished.
	DeductionAutosaveWorld.Reset();
	if (bIsSaving)
	{
		if (QueuedCheckpoint)
		{
			ReleaseUnusedPhotoSnapshot(QueuedCheckpoint->PhotoSnapshot);
		}
		QueuedCheckpoint = SaveData;
		CheckpointWorld = World;
	}
	else
	{
		StartSlotWrite(AutoSlot, SaveData);
	}
	return true;
}

bool ULCOSaveManager::WriteSlot(int32 Slot, FName StateFlagOnSuccess)
{
	if (Slot < 0 || Slot > AutoSlot || !GetGameInstance()->GetWorld()) return false;
	// 저장 중에 또 저장 요청이 오면 무시 (전화기 연타 등)
	if (bIsSaving)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] SaveGame ignored: already saving"));
		return false;
	}

	ULCOSaveGame* SaveData = CaptureSlotSaveData();
	if (!SaveData)
	{
		return false;
	}
	// Include the milestone in the slot, but leave live progression pending until the write succeeds.
	if (!StateFlagOnSuccess.IsNone())
	{
		SaveData->StateFlags.AddUnique(StateFlagOnSuccess);
		PendingSavedStateFlag = StateFlagOnSuccess;
		PendingStateFlagWorld = GetGameInstance()->GetWorld();
	}
	StartSlotWrite(Slot, SaveData);
	return true;
}

ULCOSaveGame* ULCOSaveManager::CaptureSaveData(bool bRefillSenseCharges)
{
	ULCOSaveGame* SaveData = Cast<ULCOSaveGame>(UGameplayStatics::CreateSaveGameObject(ULCOSaveGame::StaticClass()));
	if (!SaveData)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] SaveGame failed: CreateSaveGameObject"));
		return nullptr;
	}

	SaveData->SaveVersion = CurrentSaveVersion;
	SaveData->SavedTime = FDateTime::Now();
	if (const ULCOPlayerNameSubsystem* Names = GetGameInstance()->GetSubsystem<ULCOPlayerNameSubsystem>())
	{
		SaveData->CustomPlayerName = Names->GetCustomName();
		SaveData->bNameDecided = Names->IsNameDecided();
	}

	UWorld* World = GetGameInstance()->GetWorld();

	// 현재 맵 경로 (에디터 Play 시 붙는 UEDPIE_0_ 접두어 제거)
	if (World)
	{
		SaveData->MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	}

	// [스토리] 챕터 / 목표 / 완료 목표
	if (const ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		SaveData->ChapterID = StorySubsystem->GetCurrentChapterID();
		SaveData->ObjectiveID = StorySubsystem->GetCurrentObjectiveID();
		SaveData->CompletedObjectives = StorySubsystem->GetCompletedObjectives();
		SaveData->StoryFlags = StorySubsystem->GetStoryFlagNames();
		SaveData->StateFlags = StorySubsystem->GetStateFlagNames();
	}

	// [수첩] 분류별로 전부 모으기 (수첩에 전체 조회 함수가 없어 분류 4개를 순서대로 조회)
	if (const ULCONotebookSubsystem* NotebookSubsystem = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
	{
		const ELCONotebookCategory Categories[] =
		{
			ELCONotebookCategory::Objective,
			ELCONotebookCategory::Clue,
			ELCONotebookCategory::Testimony,
			ELCONotebookCategory::Photo,
			ELCONotebookCategory::Deduction
		};

		for (const ELCONotebookCategory Category : Categories)
		{
			SaveData->NotebookEntries.Append(NotebookSubsystem->GetEntriesByCategory(Category));
		}

		// 받은 대화 이벤트 (수첩 회색 처리용)
		SaveData->ReceivedDialogueEvents = NotebookSubsystem->GetReceivedDialogueEvents();
	}

	// [Player] 세이브하면 직감 사용 횟수 전체 회복 (직접 저장 / 자동 저장 공통, 상태 저장 전에 처리)
	if (ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
	{
		if (bRefillSenseCharges)
		{
			Player->RestoreSenseCharges(Player->GetMaxSenseCharges());
		}

		// [Player] 위치 / 바라보는 방향 (전화기 저장이면 전화기 앞)
		SaveData->bHasPlayerTransform = true;
		SaveData->PlayerLocation = Player->GetActorLocation();
		SaveData->PlayerRotation = Player->GetController() ? Player->GetController()->GetControlRotation() : Player->GetActorRotation();
	}

	// [Player] 인벤토리 / 퀵슬롯 / 시점 (GameMode의 맵 이동 보관과 같은 함수 사용)
	if (World)
	{
		if (const ALCOGameMode* LCOGameMode = World->GetAuthGameMode<ALCOGameMode>())
		{
			SaveData->bHasPlayerData = LCOGameMode->CapturePlayerCarryData(SaveData->PlayerData);
		}
	}

	// [맵 상태] 현재 맵 상태를 먼저 기록한 뒤, 모든 맵 기록을 저장
	if (ULCOWorldStateSubsystem* WorldState = GetGameInstance()->GetSubsystem<ULCOWorldStateSubsystem>())
	{
		WorldState->CaptureWorldState(World);
		SaveData->MapStates = WorldState->GetAllMapStates();
	}

	// [퍼즐] 해결한 퍼즐 ID
	if (const ULCOPuzzleSubsystem* PuzzleSubsystem = GetGameInstance()->GetSubsystem<ULCOPuzzleSubsystem>())
	{
		SaveData->SolvedPuzzleIDs = PuzzleSubsystem->GetSolvedPuzzleIDs();
	}

	// [대화] 첫 대화 완료 NPC ID
	if (const ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(GetGameInstance()))
	{
		SaveData->CompletedFirstConversations = DialogueSubsystem->GetCompletedFirstConversations();
		SaveData->CompletedActOneRepeatConversations = DialogueSubsystem->GetCompletedActOneRepeatConversations();
	}

	// Preserve skip history even when overwriting the only slot containing a previously read line.
	TSet<FString> ReadLines = GetSavedDialogueLines();
	if (const ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(GetGameInstance()))
	{
		ReadLines.Append(DialogueSubsystem->GetReadDialogueLines());
	}
	SaveData->ReadDialogueLines = ReadLines.Array();
	SaveData->ReadDialogueLines.Sort();

	// [이정표] 달성한 이정표 목표 문구 키
	if (const ULCOObjectiveGuideSubsystem* GuideSubsystem = GetObjectiveGuideSubsystem(GetGameInstance()))
	{
		SaveData->CompletedGuideObjectives = GuideSubsystem->GetCompletedGuideObjectives();
		SaveData->TrackedObjectiveTrack = GuideSubsystem->GetTrackedTrack();
		SaveData->CurrentObjectiveKeys = GuideSubsystem->GetCurrentObjectiveKeys();
	}

	// [시간대] 지금까지 진행된 시간대
	if (const ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance()))
	{
		SaveData->TimeOfDay = LCOGameInstance->GetCurrentTimeOfDay();
	}

	return SaveData;
}

ULCOSaveGame* ULCOSaveManager::CaptureSlotSaveData()
{
	ULCOSaveGame* SaveData = CaptureSaveData(true);
	if (!SaveData)
	{
		return nullptr;
	}

	if (ULCOPhotoSubsystem* Photos = GetGameInstance()->GetSubsystem<ULCOPhotoSubsystem>())
	{
		SaveData->PhotoSnapshot = TEXT("Snapshot_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		if (!Photos->CommitSessionToSlot(SaveData->PhotoSnapshot))
		{
			Photos->RemoveSlotPhotos(SaveData->PhotoSnapshot);
			return nullptr;
		}
	}
	return SaveData;
}

void ULCOSaveManager::StartSlotWrite(int32 Slot, ULCOSaveGame* SaveData)
{
	const ULCOSaveGame* Previous = GetReadableSlotName(Slot) == GetSlotName(Slot) ? ReadSlot(Slot) : nullptr;
	PreviousPhotoSnapshot = Previous ? Previous->PhotoSnapshot : FString();
	PendingSavedDialogueLines = SaveData->ReadDialogueLines;
	PendingPhotoSnapshot = SaveData->PhotoSnapshot;
	bIsSaving = true;
	OnSaveStarted.Broadcast();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] SaveGame start: Map = %s, Chapter = %s, Objective = %s, Completed = %d, Notebook = %d, PlayerData = %s, Items = %d, FirstConversations = %d, SenseCharges = %d, TimeOfDay = %s, PlayerLocation = %s"),
		*SaveData->MapName, *SaveData->ChapterID.ToString(), *SaveData->ObjectiveID.ToString(),
		SaveData->CompletedObjectives.Num(), SaveData->NotebookEntries.Num(),
		SaveData->bHasPlayerData ? TEXT("true") : TEXT("false"), SaveData->PlayerData.InventorySlots.Num(),
		SaveData->CompletedFirstConversations.Num(), SaveData->PlayerData.SenseCharges,
		*UEnum::GetValueAsString(SaveData->TimeOfDay),
		SaveData->bHasPlayerTransform ? *SaveData->PlayerLocation.ToString() : TEXT("None"));

	// 비동기 저장 (게임이 멈추지 않음). 완료되면 HandleAsyncSaveFinished 호출
	FAsyncSaveGameToSlotDelegate SavedDelegate;
	SavedDelegate.BindUObject(this, &ULCOSaveManager::HandleAsyncSaveFinished);
	UGameplayStatics::AsyncSaveGameToSlot(SaveData, GetSlotName(Slot), SaveUserIndex, SavedDelegate);
}

void ULCOSaveManager::HandleAsyncSaveFinished(const FString& SlotName, const int32 UserIndex, bool bSuccess)
{
	ReleaseUnusedPhotoSnapshot(bSuccess ? PreviousPhotoSnapshot : PendingPhotoSnapshot);
	PreviousPhotoSnapshot.Reset();
	PendingPhotoSnapshot.Reset();
	bIsSaving = false;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] SaveGame finished: Slot = %s, Success = %s"),
		*SlotName, bSuccess ? TEXT("true") : TEXT("false"));

	if (bSuccess) SavedDialogueLines.GetValue().Append(PendingSavedDialogueLines);
	PendingSavedDialogueLines.Reset();
	const TWeakObjectPtr<UWorld> QueuedWorld = DeductionAutosaveWorld;
	DeductionAutosaveWorld.Reset();
	const FName SavedStateFlag = PendingSavedStateFlag;
	const bool bSameFlagWorld = PendingStateFlagWorld.IsValid() && PendingStateFlagWorld.Get() == GetGameInstance()->GetWorld();
	PendingSavedStateFlag = NAME_None;
	PendingStateFlagWorld.Reset();
	if (bSuccess && bSameFlagWorld && !SavedStateFlag.IsNone())
	{
		if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->SetStateFlag(SavedStateFlag);
		}
	}
	OnSaveFinished.Broadcast(bSuccess);
	if (QueuedCheckpoint && !bIsSaving)
	{
		ULCOSaveGame* Checkpoint = QueuedCheckpoint.Get();
		QueuedCheckpoint = nullptr;
		const bool bSameWorld = CheckpointWorld.IsValid() && CheckpointWorld.Get() == GetGameInstance()->GetWorld();
		CheckpointWorld.Reset();
		if (bSameWorld)
		{
			StartSlotWrite(AutoSlot, Checkpoint);
			return;
		}
		ReleaseUnusedPhotoSnapshot(Checkpoint->PhotoSnapshot);
	}
	if (QueuedWorld.IsValid() && QueuedWorld.Get() == GetGameInstance()->GetWorld()) RequestDeductionAutosave();
}

// 이어하기 / 불러오기
bool ULCOSaveManager::StartContinue()
{
	return StartContinueFromSlot(FindLatestSlot());
}

bool ULCOSaveManager::StartContinueFromSlot(int32 Slot)
{
	if (bIsSaving || !LoadSlot(Slot))
	{
		return false;
	}
	return TravelToLoadedMap();
}

void ULCOSaveManager::CaptureEndingCheckpoint()
{
	DiscardEndingCheckpoint();
	ULCOSaveGame* Snapshot = CaptureSaveData(false);
	if (Snapshot && Snapshot->bHasPlayerTransform && !Snapshot->MapName.IsEmpty())
	{
		if (const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(UGameplayStatics::GetPlayerPawn(GetGameInstance(), 0)))
		{
			const ULCOQuickSlotComponent* QuickSlot = Player->GetQuickSlot();
			Snapshot->PlayerData.EndingCheckpointHeldLight = QuickSlot ? QuickSlot->CaptureHeldLightState()
				: (Player->IsFlashlightOn() ? ELCOHeldLightState::FlashlightOn : ELCOHeldLightState::Off);
		}
		EndingCheckpoint = Snapshot;
	}
}

void ULCOSaveManager::QueueEndingPresentation(FName EndingID)
{
	PendingEndingPresentation = EndingID;
	FName DeathSeenFlag = NAME_None;
	if (EndingID == LCOStoryIDs::OfficeBellboy)
	{
		DeathSeenFlag = LCOStoryIDs::OfficeBellboyDeathSeen;
	}
	else if (EndingID == LCOStoryIDs::BasementGas)
	{
		DeathSeenFlag = LCOStoryIDs::BasementGasDeathSeen;
	}

	if (!DeathSeenFlag.IsNone())
	{
		if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->SetStateFlag(DeathSeenFlag);
		}
		if (EndingCheckpoint)
		{
			// The checkpoint predates the death, but the branch should stay discovered after retrying.
			EndingCheckpoint->StateFlags.AddUnique(DeathSeenFlag);
		}
	}

	if (EndingCheckpoint)
	{
		if (const ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(GetGameInstance()))
		{
			// Keep lines read after selecting the ending choice, before the gameplay world is unloaded.
			for (const FString& Line : Dialogue->GetReadDialogueLines())
			{
				EndingCheckpoint->ReadDialogueLines.AddUnique(Line);
			}
		}
	}
}

FName ULCOSaveManager::TakeEndingPresentation()
{
	const FName EndingID = PendingEndingPresentation;
	PendingEndingPresentation = NAME_None;
	bPresentingEnding = !EndingID.IsNone();
	return EndingID;
}

void ULCOSaveManager::CancelEndingPresentationTravel()
{
	PendingEndingPresentation = NAME_None;
}

bool ULCOSaveManager::HasEndingCheckpoint() const
{
	return bPresentingEnding && EndingCheckpoint != nullptr;
}

bool ULCOSaveManager::RestoreEndingCheckpoint()
{
	ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>();
	if (!HasEndingCheckpoint() || !Loading || Loading->IsLoading())
	{
		return false;
	}

	LoadedSaveGame = EndingCheckpoint;
	LoadedSlotName.Reset();
	bRestoringEndingCheckpoint = true;
	Loading->OnLoadingFinished.AddUniqueDynamic(this, &ThisClass::HandleEndingRetryTravelFinished);
	if (!TravelToLoadedMap())
	{
		HandleEndingRetryTravelFinished(false);
		return false;
	}
	return true;
}

void ULCOSaveManager::HandleEndingRetryTravelFinished(bool bSuccess)
{
	if (ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>())
	{
		Loading->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleEndingRetryTravelFinished);
	}
	if (!bSuccess && bRestoringEndingCheckpoint)
	{
		LoadedSaveGame = nullptr;
		bRestoringEndingCheckpoint = false;
		if (ULCOGameInstance* Instance = Cast<ULCOGameInstance>(GetGameInstance()))
		{
			Instance->ResetStartMode();
		}
	}
}

void ULCOSaveManager::DiscardEndingCheckpoint()
{
	EndingCheckpoint = nullptr;
	PendingEndingPresentation = NAME_None;
	bPresentingEnding = false;
}

void ULCOSaveManager::CaptureEndingCheckpointAt(const FVector& Location, const FRotator& Rotation)
{
	DiscardEndingCheckpoint();
	ULCOSaveGame* Snapshot = CaptureSaveData(false);
	if (Snapshot && !Snapshot->MapName.IsEmpty())
	{
		Snapshot->bHasPlayerTransform = true;
		Snapshot->PlayerLocation = Location;
		Snapshot->PlayerRotation = Rotation;
		if (const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(UGameplayStatics::GetPlayerPawn(GetGameInstance(), 0)))
		{
			const ULCOQuickSlotComponent* QuickSlot = Player->GetQuickSlot();
			Snapshot->PlayerData.EndingCheckpointHeldLight = QuickSlot ? QuickSlot->CaptureHeldLightState()
				: (Player->IsFlashlightOn() ? ELCOHeldLightState::FlashlightOn : ELCOHeldLightState::Off);
		}
		EndingCheckpoint = Snapshot;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] CaptureEndingCheckpointAt: %s (%s)"),
		*Location.ToString(), EndingCheckpoint ? TEXT("captured") : TEXT("failed"));
}

bool ULCOSaveManager::TravelToLoadedMap()
{
	ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>();
	if (!Loading || Loading->IsLoading())
	{
		return false;
	}
	if (LoadedSaveGame->MapName.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] StartContinue failed: saved map is empty"));
		return false;
	}

	ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance());
	if (!LCOGameInstance)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] StartContinue failed: LCOGameInstance not found"));
		return false;
	}

	// 이동한 맵의 GameMode가 이어하기로 처리하도록 표시
	LCOGameInstance->SetStartMode(ELCOGameStartMode::Continue);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] StartContinue: Open %s"), *LoadedSaveGame->MapName);

	// 저장한 맵으로 이동 → 새 맵의 LCOGameMode::StartGame()에서 ApplyLoadedData 호출
	Loading->RequestLevelTravel(FName(*LoadedSaveGame->MapName));
	return true;
}

bool ULCOSaveManager::LoadSaveFile()
{
	return LoadSlot(FindLatestSlot());
}

bool ULCOSaveManager::LoadSlot(int32 Slot)
{
	LoadedSlotName.Reset();
	LoadedSaveGame = ReadSlot(Slot);
	if (!LoadedSaveGame)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] LoadSaveFile failed: invalid save data"));
		return false;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] LoadSaveFile: Version = %d, Map = %s, Chapter = %s, Objective = %s, SavedTime = %s"),
		LoadedSaveGame->SaveVersion, *LoadedSaveGame->MapName, *LoadedSaveGame->ChapterID.ToString(),
		*LoadedSaveGame->ObjectiveID.ToString(), *LoadedSaveGame->SavedTime.ToString());

	LoadedSlotName = GetReadableSlotName(Slot);
	UpgradeSaveData(LoadedSaveGame);

	return true;
}

bool ULCOSaveManager::ApplyLoadedData()
{
	if (!LoadedSaveGame)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] ApplyLoadedData failed: call LoadSaveFile first"));
		return false;
	}

	if (ULCOPlayerNameSubsystem* Names = GetGameInstance()->GetSubsystem<ULCOPlayerNameSubsystem>())
	{
		Names->SetCustomName(LoadedSaveGame->CustomPlayerName);
		Names->SetNameDecided(LoadedSaveGame->bNameDecided);
	}

	// [스토리] 진행 상태 복원
	if (ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		StorySubsystem->RestoreStoryState(LoadedSaveGame->ChapterID, LoadedSaveGame->ObjectiveID, LoadedSaveGame->CompletedObjectives);
		StorySubsystem->RestoreStoryFlags(LoadedSaveGame->StoryFlags);
		StorySubsystem->RestoreStateFlags(LoadedSaveGame->StateFlags);
	}

	// [사진] 슬롯 폴더 사진을 다시 로드 (수첩 복원 전에 해야 수첩 UI가 처음부터 실사진을 씀)
	// 파일 이름이 CaptureID = 수첩 EntryID라 세이브에 따로 저장한 항목 없이 수첩 항목 ID로 찾음
	// Ending retries reload the same map and keep the live session's photographs.
	if (ULCOPhotoSubsystem* PhotoSubsystem = GetGameInstance()->GetSubsystem<ULCOPhotoSubsystem>();
		PhotoSubsystem && !bRestoringEndingCheckpoint)
	{
		TArray<FName> EntryIDs;
		EntryIDs.Reserve(LoadedSaveGame->NotebookEntries.Num());
		for (const FLCONotebookEntry& Entry : LoadedSaveGame->NotebookEntries)
		{
			EntryIDs.Add(Entry.EntryID);
		}
		PhotoSubsystem->RestoreFromSlot(LoadedSaveGame->PhotoSnapshot.IsEmpty() ? LoadedSlotName : LoadedSaveGame->PhotoSnapshot, EntryIDs);
	}

	// [수첩] 기존 기록을 비우고 저장된 기록으로 다시 채움
	if (ULCONotebookSubsystem* NotebookSubsystem = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
	{
		NotebookSubsystem->ClearAll();

		// 항목마다 AddEntry를 부르면 "새 기록" 이벤트가 항목 수만큼 나가므로 한 번에 복원
		NotebookSubsystem->RestoreEntries(LoadedSaveGame->NotebookEntries);

		// 받은 대화 이벤트 (ClearAll에서 비워졌으므로 여기서 복원)
		NotebookSubsystem->RestoreReceivedDialogueEvents(LoadedSaveGame->ReceivedDialogueEvents);
	}

	// Validate objective records after restoring story flags and notebook entries.
	if (ULCOObjectiveGuideSubsystem* GuideSubsystem = GetObjectiveGuideSubsystem(GetGameInstance()))
	{
		GuideSubsystem->RestoreCompletedGuideObjectives(LoadedSaveGame->CompletedGuideObjectives);
		GuideSubsystem->RestoreObjectiveTracks(LoadedSaveGame->TrackedObjectiveTrack, LoadedSaveGame->CurrentObjectiveKeys);
	}

	// [맵 상태] 저장된 맵별 기록으로 교체 → 맵 시작 후 LCOGameMode가 액터에 적용
	if (ULCOWorldStateSubsystem* WorldState = GetGameInstance()->GetSubsystem<ULCOWorldStateSubsystem>())
	{
		WorldState->RestoreAllMapStates(LoadedSaveGame->MapStates);
	}

	// [퍼즐] 해결 기록 복원 → 퍼즐이 BeginPlay에서 확인해 해결 상태로 복원 (LCOPuzzleBase)
	if (ULCOPuzzleSubsystem* PuzzleSubsystem = GetGameInstance()->GetSubsystem<ULCOPuzzleSubsystem>())
	{
		PuzzleSubsystem->RestoreSolvedPuzzles(LoadedSaveGame->SolvedPuzzleIDs);
	}

	// [대화] 첫 대화 완료 기록 복원 (이미 본 NPC는 첫 대화를 다시 재생하지 않음)
	if (ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(GetGameInstance()))
	{
		DialogueSubsystem->RestoreCompletedFirstConversations(LoadedSaveGame->CompletedFirstConversations);
		DialogueSubsystem->RestoreCompletedActOneRepeatConversations(LoadedSaveGame->CompletedActOneRepeatConversations);
		DialogueSubsystem->RestoreReadDialogueLines(LoadedSaveGame->ReadDialogueLines);
	}
	else
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] ApplyLoadedData: LCODialogueSubsystem not found -> first conversations not restored"));
	}

	// [시간대] 저장된 시간대 복원 → 맵 시작 후 LCOGameMode가 조명에 적용
	if (ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance()))
	{
		LCOGameInstance->SetCurrentTimeOfDay(LoadedSaveGame->TimeOfDay);
	}

	// [Player] 맵 이동용 보관함에 넣어 둠 → 캐릭터 생성 후 LCOGameMode가 복원
	if (LoadedSaveGame->bHasPlayerData)
	{
		if (ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance()))
		{
			LCOGameInstance->StoreCarryData(LoadedSaveGame->PlayerData);
		}
	}

	// [Player] 저장한 위치 → 캐릭터 생성 후 LCOGameMode가 이동 (위치 정보가 없는 세이브는 PlayerStart 그대로)
	bHasPendingPlayerTransform = LoadedSaveGame->bHasPlayerTransform;
	PendingPlayerLocation = LoadedSaveGame->PlayerLocation;
	PendingPlayerRotation = LoadedSaveGame->PlayerRotation;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] ApplyLoadedData done: Notebook = %d, PlayerData = %s, FirstConversations = %d, TimeOfDay = %s"),
		LoadedSaveGame->NotebookEntries.Num(), LoadedSaveGame->bHasPlayerData ? TEXT("true") : TEXT("false"),
		LoadedSaveGame->CompletedFirstConversations.Num(), *UEnum::GetValueAsString(LoadedSaveGame->TimeOfDay));
	if (bRestoringEndingCheckpoint)
	{
		LoadedSaveGame = nullptr;
		bRestoringEndingCheckpoint = false;
		DiscardEndingCheckpoint();
	}
	return true;
}

void ULCOSaveManager::UpgradeSaveData(ULCOSaveGame* SaveData) const
{
	if (!SaveData || SaveData->SaveVersion == CurrentSaveVersion)
	{
		return;
	}

	// 게임보다 새 버전의 세이브 (다운그레이드 등): 읽을 수 있는 값만 사용
	if (SaveData->SaveVersion > CurrentSaveVersion)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOSaveManager] UpgradeSaveData: save version %d is newer than game (%d)"),
			SaveData->SaveVersion, CurrentSaveVersion);
		return;
	}

	// 버전별 보정은 여기에 순서대로 추가
	// 2: 플레이어 위치가 없음 → PlayerStart에서 시작
	if (SaveData->SaveVersion < 2)
	{
		SaveData->bHasPlayerTransform = false;
	}
	if (SaveData->SaveVersion < 3)
	{
		SaveData->TrackedObjectiveTrack = ELCOObjectiveTrack::Main;
		SaveData->CurrentObjectiveKeys.Reset();
		// Old scalar buff fields remain available to GameMode's legacy restore path.
		SaveData->PlayerData.MoveSpeedBuffs.Reset();
		SaveData->PlayerData.StaminaRegenBuffs.Reset();
	}

	if (SaveData->SaveVersion < 5)
	{
		SaveData->PlayerData.SenseRechargeTimeRemaining = -1.f;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOSaveManager] UpgradeSaveData: %d -> %d"), SaveData->SaveVersion, CurrentSaveVersion);
	SaveData->SaveVersion = CurrentSaveVersion;
}

bool ULCOSaveManager::ConsumePendingPlayerTransform(FVector& OutLocation, FRotator& OutRotation)
{
	if (!bHasPendingPlayerTransform)
	{
		return false;
	}

	bHasPendingPlayerTransform = false;
	OutLocation = PendingPlayerLocation;
	OutRotation = PendingPlayerRotation;
	return true;
}

FString ULCOSaveManager::GetLoadedMapName() const
{
	return LoadedSaveGame ? LoadedSaveGame->MapName : FString();
}
