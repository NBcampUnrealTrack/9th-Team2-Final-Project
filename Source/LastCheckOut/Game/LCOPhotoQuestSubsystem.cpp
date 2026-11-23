#include "Game/LCOPhotoQuestSubsystem.h"
#include "LastCheckOut.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Story/LCOStorySubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"

namespace
{
	const FName ProgressOutdoorKey = TEXT("PHOTO_PROGRESS_OUTDOOR");
	const FName ProgressMainKey = TEXT("PHOTO_PROGRESS_MAIN");
	const FName OutdoorDoneKey = TEXT("PHOTO_OUTDOOR_DONE");
	const FName AllDoneKey = TEXT("PHOTO_ALL_DONE");

	ULCOPhotoQuestSubsystem* GetFromWorld(UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<ULCOPhotoQuestSubsystem>() : nullptr;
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
}

ULCOPhotoQuestSubsystem* ULCOPhotoQuestSubsystem::Get(const UObject* WorldContextObject)
{
	const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	return GameInstance ? GameInstance->GetSubsystem<ULCOPhotoQuestSubsystem>() : nullptr;
}

void ULCOPhotoQuestSubsystem::AcceptQuest()
{
	ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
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
	ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	if (!Story || IsReported())
	{
		return;
	}

	Story->SetStateFlag(StateFlag_Reported);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoQuest] Reported (YouthPhoto = %s)"), HasYouthPhoto() ? TEXT("true") : TEXT("false"));
}

bool ULCOPhotoQuestSubsystem::IsAccepted() const
{
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(StateFlag_Accepted);
}

bool ULCOPhotoQuestSubsystem::IsReported() const
{
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(StateFlag_Reported);
}

bool ULCOPhotoQuestSubsystem::IsQuestSpot(FName SpotID) const
{
	return !SpotID.IsNone() && (OutdoorSpotIDs.Contains(SpotID) || MainSpotIDs.Contains(SpotID));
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
	return IsInProgress() && IsOutdoorComplete() && IsMainComplete() && (YouthPhotoID.IsNone() || HasYouthPhoto());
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
			ShowMonologueKey(OutdoorDoneKey);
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
				OnReadyToReport.Broadcast();
			}
		}
	}
}

void ULCOPhotoQuestSubsystem::ResetForTest()
{
	if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		Story->ClearStateFlag(StateFlag_Accepted);
		Story->ClearStateFlag(StateFlag_Reported);
	}

	if (ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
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
		if (HasNotebookEntry(SpotID))
		{
			++Count;
		}
	}
	return Count;
}

bool ULCOPhotoQuestSubsystem::HasNotebookEntry(FName EntryID) const
{
	const ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>();
	return Notebook && !EntryID.IsNone() && Notebook->HasEntry(EntryID);
}

void ULCOPhotoQuestSubsystem::ShowProgress(FName FormatKey, int32 Count, int32 Total) const
{
	FText Format = FText::FromName(FormatKey);
	if (const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Format = Localization->GetUIText(FormatKey);
	}

	ULCOMonologueSubsystem::ShowMonologue(GetGameInstance()->GetWorld(), FText::Format(Format, FText::AsNumber(Count), FText::AsNumber(Total)));
}

void ULCOPhotoQuestSubsystem::ShowMonologueKey(FName Key) const
{
	ULCOMonologueSubsystem::ShowMonologueByKey(GetGameInstance()->GetWorld(), Key);
}
