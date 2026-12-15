#include "Game/LCOPhotoQuestSubsystem.h"
#include "LastCheckOut.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Story/LCOStorySubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Player/LCOPlayerCharacter.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "Game/LCOPhotoQuestSettings.h"
#include "Core/LCOAchievementSubsystem.h"

namespace
{
	const FName ProgressOutdoorKey = TEXT("PHOTO_PROGRESS_OUTDOOR");
	const FName ProgressMainKey = TEXT("PHOTO_PROGRESS_MAIN");
	const FName AllDoneKey = TEXT("PHOTO_ALL_DONE");

	const FName RewardBlockReason = TEXT("PhotoQuestReward");

	ULCOPhotoQuestSubsystem* GetFromWorld(UWorld* World)
	{
		return ULCOPhotoQuestSubsystem::Get(World);
	}

	FAutoConsoleCommandWithWorld GPhotoQuestAcceptCommand(
		TEXT("LCO.PhotoQuest.Accept"), TEXT("서브퀘스트 '보고서용 현장 사진' 수락 (테스트용)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ULCOPhotoQuestSubsystem* PhotoQuest = GetFromWorld(World))
			{
				PhotoQuest->AcceptQuest();
			}
		}));

	FAutoConsoleCommandWithWorld GPhotoQuestStatusCommand(
		TEXT("LCO.PhotoQuest.Status"), TEXT("서브퀘스트 '보고서용 현장 사진' 진행 상태 로그"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (const ULCOPhotoQuestSubsystem* PhotoQuest = GetFromWorld(World))
			{
				PhotoQuest->LogStatus();
			}
		}));

	FAutoConsoleCommandWithWorld GPhotoQuestResetCommand(
		TEXT("LCO.PhotoQuest.Reset"), TEXT("서브퀘스트 '보고서용 현장 사진' 초기화 (수락 / 보고 플래그, 퀘스트 사진 삭제)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ULCOPhotoQuestSubsystem* PhotoQuest = GetFromWorld(World))
			{
				PhotoQuest->ResetForTest();
			}
		}));
}

ULCOPhotoQuestSubsystem::ULCOPhotoQuestSubsystem()
{
	// DefaultGame.ini에 설정이 없을 때 기본값
	OutdoorSpotIDs = { TEXT("PHOTO_OUT_ANNEX"), TEXT("PHOTO_OUT_TRAIL") };
	MainSpotIDs = {
		TEXT("PHOTO_MAIN_LOBBY"), TEXT("PHOTO_MAIN_HALL"), TEXT("PHOTO_MAIN_GARDEN"),
		TEXT("PHOTO_MAIN_RESTAURANT"), TEXT("PHOTO_MAIN_BAR"), TEXT("PHOTO_MAIN_BANQUET")
	};
	YouthPhotoID = TEXT("PHOTO_YOUTH");
	StateFlag_Accepted = TEXT("PhotoQuest_Accepted");
	StateFlag_Reported = TEXT("PhotoQuest_Reported");
	StateFlag_ReadyToReport = TEXT("PhotoQuest_ReadyToReport");
	SeniorDialogueID = TEXT("WorkSenior");
	AcceptNodeID = TEXT("PHOTO_REQ_005");
	ReportNodeID = TEXT("PHOTO_REPORT_005");
	RewardDialogueID = TEXT("PhotoQuest_Reward");
	RewardDialogueNode = TEXT("FIRST_01");
}

void ULCOPhotoQuestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULCONotebookSubsystem* Notebook = GetGameInstanceSafe()->GetSubsystem<ULCONotebookSubsystem>())
	{
		Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::RefreshProgressFromNotebook);
	}

	// 선배 통화 대사 노드 감지
	if (ULCODialogueSubsystem* Dialogue = Collection.InitializeDependency<ULCODialogueSubsystem>())
	{
		Dialogue->OnDialogueNodeEntered.AddUniqueDynamic(this, &ThisClass::HandleDialogueNodeEntered);
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	}
}

void ULCOPhotoQuestSubsystem::Deinitialize()
{
	if (UWorld* World = GetLocalPlayer()->GetWorld()) World->GetTimerManager().ClearTimer(OutdoorDoneDialogueTimer);
	if (ULCONotebookSubsystem* Notebook = GetGameInstanceSafe()->GetSubsystem<ULCONotebookSubsystem>())
	{
		Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::RefreshProgressFromNotebook);
	}
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			Dialogue->OnDialogueNodeEntered.RemoveDynamic(this, &ThisClass::HandleDialogueNodeEntered);
			Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		}
	}

	Super::Deinitialize();
}

UGameInstance* ULCOPhotoQuestSubsystem::GetGameInstanceSafe() const
{
	return GetLocalPlayer()->GetGameInstance();
}

void ULCOPhotoQuestSubsystem::HandleDialogueNodeEntered(FName DialogueID, FName NodeID)
{
	if (DialogueID != SeniorDialogueID)
	{
		return;
	}

	if (NodeID == AcceptNodeID)
	{
		AcceptQuest();
	}
	else if (NodeID == ReportNodeID && IsReadyToReport())
	{
		MarkReported();
	}
}

void ULCOPhotoQuestSubsystem::HandleDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	if (DialogueID == SeniorDialogueID) ScheduleRewardPresentation();
}

void ULCOPhotoQuestSubsystem::SetReportRewardDeferred(bool bDeferred)
{
	bReportRewardDeferred = bDeferred;
	if (!bDeferred) ScheduleRewardPresentation();
}

void ULCOPhotoQuestSubsystem::ScheduleRewardPresentation()
{
	if (!bRewardPending || bReportRewardDeferred) return;
	const ULCODialogueSubsystem* Dialogue = GetLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>();
	if (Dialogue && Dialogue->IsDialogueActive()) return;
	bRewardPending = false;

	// Show the reward dialogue after the call and save feedback.
	SetPlayerInteractionBlocked(true);

	const float RewardDelay = ULCOPhotoQuestSettings::Get()->RewardDelay;
	UWorld* World = GetLocalPlayer()->GetWorld();
	if (World && RewardDelay > 0.f)
	{
		World->GetTimerManager().SetTimer(RewardTimer, this, &ThisClass::GiveReward, RewardDelay, false);
	}
	else
	{
		GiveReward();
	}
}

ULCOPhotoQuestSubsystem* ULCOPhotoQuestSubsystem::Get(const UObject* WorldContextObject)
{
	const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCOPhotoQuestSubsystem>() : nullptr;
}

void ULCOPhotoQuestSubsystem::AcceptQuest()
{
	ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	if (!Story || IsAccepted())
	{
		return;
	}

	Story->SetStateFlag(StateFlag_Accepted);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Accepted (Outdoor = %d, Main = %d)"), OutdoorSpotIDs.Num(), MainSpotIDs.Num());
}

void ULCOPhotoQuestSubsystem::MarkReported()
{
	ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	if (!Story || IsReported())
	{
		return;
	}

	Story->SetStateFlag(StateFlag_Reported);
	Story->ClearStateFlag(StateFlag_ReadyToReport);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Reported (YouthPhoto = %s)"), HasYouthPhoto() ? TEXT("true") : TEXT("false"));

	// Apply persistent rewards before the phone takes its save snapshot.
	ApplyReportReward();
	// Present the reward once the report and its save feedback have closed.
	const ULCODialogueSubsystem* Dialogue = GetLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>();
	if (Dialogue && Dialogue->IsDialogueActive())
	{
		bRewardPending = true;
	}
	else
	{
		GiveReward();
	}
}

void ULCOPhotoQuestSubsystem::ApplyReportReward()
{
	if (ULCOAchievementSubsystem* Achievements = GetGameInstanceSafe()->GetSubsystem<ULCOAchievementSubsystem>())
	{
		Achievements->Unlock(TEXT("ACH_PHOTO_QUEST"));
	}

	// 영구 이동속도 배율은 플레이어가 저장 / 복원하므로 보고하는 순간 한 번만 적용
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(UGameplayStatics::GetPlayerPawn(GetLocalPlayer()->GetWorld(), 0));
	if (Player)
	{
		const float SpeedBonus = ULCOPhotoQuestSettings::Get()->SpeedBonus;
		const float NewMultiplier = Player->GetPermanentMoveSpeedMultiplier() * (1.f + SpeedBonus);
		Player->SetPermanentMoveSpeedMultiplier(NewMultiplier);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Reward: move speed x%.3f (Bonus = %.2f)"), NewMultiplier, SpeedBonus);
	}
}

void ULCOPhotoQuestSubsystem::GiveReward()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetLocalPlayer()->GetWorld(), 0);
	if (!RewardDialogueID.IsNone())
	{
		ULCODialogueSubsystem* Dialogue = GetLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>();
		if (!Dialogue || !Dialogue->StartDialogue(RewardDialogueID, RewardDialogueNode, Player))
		{
			// Log Test
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoQuest] Reward dialogue failed: %s"), *RewardDialogueID.ToString());
		}
	}

	// 보상 대사가 열린 뒤에 풀기 (대화 중에는 어차피 상호작용 불가)
	SetPlayerInteractionBlocked(false);
}

void ULCOPhotoQuestSubsystem::SetPlayerInteractionBlocked(bool bBlocked) const
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetLocalPlayer()->GetWorld(), 0);
	if (ULCOPlayerInteractionComponent* Interaction = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOPlayerInteractionComponent>() : nullptr)
	{
		Interaction->SetInteractionBlocked(RewardBlockReason, bBlocked);
	}
}

bool ULCOPhotoQuestSubsystem::CaptureYouthPhoto()
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetLocalPlayer()->GetWorld(), 0);
	ULCOCameraCaptureComponent* Camera = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOCameraCaptureComponent>() : nullptr;
	if (!Camera)
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoQuest] CaptureYouthPhoto: player camera component not found"));
		return false;
	}

	const bool bCaptured = Camera->CaptureEntryDirect(YouthPhotoID);
	if (bCaptured)
	{
		if (ULCOAchievementSubsystem* Achievements = GetGameInstanceSafe()->GetSubsystem<ULCOAchievementSubsystem>())
		{
			Achievements->Unlock(TEXT("ACH_YOUTH_PHOTO"));
		}
	}
	return bCaptured;
}

void ULCOPhotoQuestSubsystem::UpdateReadyToReport()
{
	ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	if (Story && IsReadyToReport() && !Story->HasStateFlag(StateFlag_ReadyToReport))
	{
		Story->SetStateFlag(StateFlag_ReadyToReport);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Ready to report"));
	}
}

void ULCOPhotoQuestSubsystem::RefreshProgressFromNotebook()
{
	// Also reconstruct the new flag when loading saves made before it existed.
	if (!IsAccepted()) return;
	ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	if (Story && IsOutdoorComplete() && !Story->HasStateFlag(TEXT("PhotoQuest_OutdoorDone")))
	{
		Story->SetStateFlag(TEXT("PhotoQuest_OutdoorDone"));
	}
	UpdateReadyToReport();
}

bool ULCOPhotoQuestSubsystem::IsAccepted() const
{
	const ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(StateFlag_Accepted);
}

bool ULCOPhotoQuestSubsystem::IsReported() const
{
	const ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(StateFlag_Reported);
}

bool ULCOPhotoQuestSubsystem::IsQuestSpot(FName SpotID) const
{
	return !SpotID.IsNone() && (OutdoorSpotIDs.Contains(SpotID) || MainSpotIDs.Contains(SpotID));
}

bool ULCOPhotoQuestSubsystem::IsCommissionPhoto(FName EntryID) const
{
	return IsQuestSpot(EntryID) || (!EntryID.IsNone() && EntryID == YouthPhotoID);
}

ELCOPhotoSpotState ULCOPhotoQuestSubsystem::GetSpotState(FName SpotID) const
{
	if (!IsQuestSpot(SpotID))
	{
		return ELCOPhotoSpotState::NotQuestSpot;
	}
	if (!IsAccepted())
	{
		return ELCOPhotoSpotState::NotAccepted;
	}
	if (IsReported())
	{
		return ELCOPhotoSpotState::Finished;
	}
	if (MainSpotIDs.Contains(SpotID) && !IsOutdoorComplete())
	{
		return ELCOPhotoSpotState::OutdoorFirst;
	}
	return ELCOPhotoSpotState::Allowed;
}

bool ULCOPhotoQuestSubsystem::IsSpotCaptured(FName SpotID) const
{
	return HasNotebookEntry(SpotID);
}

int32 ULCOPhotoQuestSubsystem::GetOutdoorCount() const
{
	return CountCaptured(OutdoorSpotIDs);
}

int32 ULCOPhotoQuestSubsystem::GetMainCount() const
{
	return CountCaptured(MainSpotIDs);
}

bool ULCOPhotoQuestSubsystem::HasYouthPhoto() const
{
	return HasNotebookEntry(YouthPhotoID);
}

bool ULCOPhotoQuestSubsystem::IsReadyToReport() const
{
	// 청년 연출이 없으면(받는 쪽 없음) 청년 사진 없이도 보고 가능
	const bool bNeedYouth = !YouthPhotoID.IsNone() && OnMainSpotsCompleted.IsBound();
	return IsInProgress() && IsOutdoorComplete() && IsMainComplete() && (!bNeedYouth || HasYouthPhoto());
}

void ULCOPhotoQuestSubsystem::HandleSpotCaptured(FName SpotID)
{
	if (!IsInProgress())
	{
		return;
	}

	// 청년 사진 (본관 7/6)
	if (SpotID == YouthPhotoID)
	{
		ShowProgress(ProgressMainKey, GetMainCount() + 1, MainSpotIDs.Num());
		ShowMonologueKey(AllDoneKey);
		UpdateReadyToReport();
		OnReadyToReport.Broadcast();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Youth photo captured -> ready to report"));
		return;
	}

	if (OutdoorSpotIDs.Contains(SpotID))
	{
		const int32 Count = GetOutdoorCount();
		ShowProgress(ProgressOutdoorKey, Count, OutdoorSpotIDs.Num());

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Outdoor %s (%d/%d)"), *SpotID.ToString(), Count, OutdoorSpotIDs.Num());

		if (IsOutdoorComplete())
		{
			if (ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>()) Story->SetStateFlag(TEXT("PhotoQuest_OutdoorDone"));
			if (UWorld* World = GetLocalPlayer()->GetWorld())
			{
				World->GetTimerManager().SetTimer(OutdoorDoneDialogueTimer,
					FTimerDelegate::CreateUObject(this, &ThisClass::TryPlayOutdoorDoneDialogue, SpotID), 0.1f, true);
			}
		}
		return;
	}

	if (MainSpotIDs.Contains(SpotID))
	{
		const int32 Count = GetMainCount();
		ShowProgress(ProgressMainKey, Count, MainSpotIDs.Num());

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Main %s (%d/%d)"), *SpotID.ToString(), Count, MainSpotIDs.Num());

		if (Count == 1)
		{
			OnFirstMainSpotCaptured.Broadcast();
		}

		if (IsMainComplete())
		{
			// 청년 연출이 받으면 청년 사진 뒤에 완료 자막, 아무도 안 받으면 바로 완료
			if (OnMainSpotsCompleted.IsBound())
			{
				OnMainSpotsCompleted.Broadcast();
			}
			else
			{
				ShowMonologueKey(AllDoneKey);
				UpdateReadyToReport();
				OnReadyToReport.Broadcast();
			}
		}
	}
}

void ULCOPhotoQuestSubsystem::TryPlayOutdoorDoneDialogue(FName SpotID)
{
	UWorld* World = GetLocalPlayer()->GetWorld();
	if (!World) return;

	if (!IsInProgress() || !IsOutdoorComplete())
	{
		World->GetTimerManager().ClearTimer(OutdoorDoneDialogueTimer);
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PC = LocalPlayer->GetPlayerController(World);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>();
	if (!Pawn || !Dialogue || PC->bShowMouseCursor || UGameplayStatics::IsGamePaused(World) || Dialogue->IsDialogueActive()) return;

	const ULCOPhotoSubsystem* Photos = ULCOPhotoSubsystem::Get(World);
	const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>();
	const ULCOCameraUIWidget* CameraWidget = CameraUI ? CameraUI->GetCameraUIWidget() : nullptr;
	if ((Photos && Photos->IsPhotoPending(SpotID)) || (CameraWidget && CameraWidget->IsCaptureFlashPlaying())) return;

	World->GetTimerManager().ClearTimer(OutdoorDoneDialogueTimer);
	if (ULCOQuickSlotComponent* QuickSlot = Pawn->FindComponentByClass<ULCOQuickSlotComponent>())
	{
		QuickSlot->SetCameraEquipped(false);
	}
	if (!Dialogue->StartDialogue(TEXT("Outdoor"), TEXT("OUTDOOR_PHOTO_DONE_01"), Pawn))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoQuest] Could not start the outdoor photo completion dialogue"));
	}
}

void ULCOPhotoQuestSubsystem::ResetForTest()
{
	if (UWorld* World = GetLocalPlayer()->GetWorld()) World->GetTimerManager().ClearTimer(OutdoorDoneDialogueTimer);
	if (ULCOStorySubsystem* Story = GetGameInstanceSafe()->GetSubsystem<ULCOStorySubsystem>())
	{
		Story->ClearStateFlag(StateFlag_Accepted);
		Story->ClearStateFlag(TEXT("PhotoQuest_OutdoorDone"));
		Story->ClearStateFlag(StateFlag_Reported);
		Story->ClearStateFlag(StateFlag_ReadyToReport);
	}

	if (ULCONotebookSubsystem* Notebook = GetGameInstanceSafe()->GetSubsystem<ULCONotebookSubsystem>())
	{
		for (const FName& SpotID : OutdoorSpotIDs)
		{
			Notebook->RemoveEntry(SpotID);
		}
		for (const FName& SpotID : MainSpotIDs)
		{
			Notebook->RemoveEntry(SpotID);
		}
		Notebook->RemoveEntry(YouthPhotoID);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Reset (맵에 놓인 스팟은 맵을 다시 열어야 다시 찍을 수 있음)"));
}

void ULCOPhotoQuestSubsystem::LogStatus() const
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Accepted = %s, Reported = %s, Outdoor = %d/%d, Main = %d/%d, Youth = %s, ReadyToReport = %s"),
		IsAccepted() ? TEXT("true") : TEXT("false"), IsReported() ? TEXT("true") : TEXT("false"),
		GetOutdoorCount(), OutdoorSpotIDs.Num(), GetMainCount(), MainSpotIDs.Num(),
		HasYouthPhoto() ? TEXT("true") : TEXT("false"), IsReadyToReport() ? TEXT("true") : TEXT("false"));
}

int32 ULCOPhotoQuestSubsystem::CountCaptured(const TArray<FName>& SpotIDs) const
{
	int32 Count = 0;
	for (const FName& SpotID : SpotIDs)
	{
		if (IsSpotCaptured(SpotID))
		{
			++Count;
		}
	}
	return Count;
}

bool ULCOPhotoQuestSubsystem::HasNotebookEntry(FName EntryID) const
{
	const ULCONotebookSubsystem* Notebook = GetGameInstanceSafe()->GetSubsystem<ULCONotebookSubsystem>();
	return Notebook && !EntryID.IsNone() && Notebook->HasEntry(EntryID);
}

void ULCOPhotoQuestSubsystem::ShowProgress(FName FormatKey, int32 Count, int32 Total) const
{
	FText Format = FText::FromName(FormatKey);
	if (const ULCOLocalizationSubsystem* Localization = GetGameInstanceSafe()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Format = Localization->GetUIText(FormatKey);
	}

	const float Duration = ULCOPhotoQuestSettings::Get()->ProgressDuration;

	ULCOMonologueSubsystem::ShowMonologue(GetLocalPlayer()->GetWorld(), FText::Format(Format, FText::AsNumber(Count), FText::AsNumber(Total)), Duration);
}

void ULCOPhotoQuestSubsystem::ShowMonologueKey(FName Key) const
{
	ULCOMonologueSubsystem::ShowMonologueByKey(GetLocalPlayer()->GetWorld(), Key);
}

TArray<FLCOPhotoSpotChecklistEntry> ULCOPhotoQuestSubsystem::GetSpotChecklist(FName ObjectiveKey) const
{
	const TArray<FName>* IDs = nullptr;
	if (ObjectiveKey == TEXT("OBJECTIVE_SUB_PHOTO_OUTDOOR")) IDs = &OutdoorSpotIDs;
	else if (ObjectiveKey == TEXT("OBJECTIVE_SUB_PHOTO_MAIN")) IDs = &MainSpotIDs;
	TArray<FLCOPhotoSpotChecklistEntry> Result;
	if (!IDs) return Result;
	for (FName ID : *IDs)
	{
		FLCOPhotoSpotChecklistEntry Entry;
		Entry.SpotID = ID;
		Entry.bCaptured = HasNotebookEntry(ID);
		Result.Add(Entry);
	}
	return Result;
}
