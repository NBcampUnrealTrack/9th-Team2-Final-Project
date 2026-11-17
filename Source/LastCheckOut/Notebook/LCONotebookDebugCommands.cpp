// 수첩 회색 처리 / 세이브 확인용 임시 콘솔 명령 (출시 빌드 제외)
// 테스트가 끝나면 이 파일을 통째로 지워도 다른 코드에 영향 없음
//
//   LCO.Flag T02 T11            : 스토리 플래그 획득 (조건 검사 없음, 수첩 자동 기록)
//   LCO.Evidence E10 E05        : DT_NotebookData 행을 수첩에 추가
//   LCO.Chapter Chapter2        : 현재 챕터를 바로 변경 (맵 이동 없음)
//   LCO.DialogueEvent DONE_K07  : 대화 이벤트 발생 (LCODialogueSubsystem::OnDialogueEvent 경유)
//   LCO.Save                    : 저장
//   LCO.Continue                : 세이브 불러오기 (메인 메뉴 이어하기와 같음)

#if !UE_BUILD_SHIPPING

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Save/LCOSaveManager.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"

namespace LCONotebookDebug
{
	// DefaultGame.ini의 StoryNotebookTable과 같은 테이블 (증거 행도 여기 있음)
	const TCHAR* const NotebookTablePath = TEXT("/Game/Data/DT/DT_NotebookData.DT_NotebookData");

	UGameInstance* GetGameInstance(UWorld* World)
	{
		return World ? World->GetGameInstance() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GFlagCommand(
		TEXT("LCO.Flag"), TEXT("LCO.Flag <ID> [ID...] : 스토리 플래그 획득 (예: LCO.Flag T02 T11 K05)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GI = GetGameInstance(World);
			ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
			if (!Story)
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCO.Flag] StorySubsystem 없음 (PIE 실행 중인지 확인)"));
				return;
			}

			const UEnum* FlagEnum = StaticEnum<ELCOStoryFlag>();
			for (const FString& Arg : Args)
			{
				const int64 Value = FlagEnum->GetValueByNameString(Arg);
				if (Value == INDEX_NONE)
				{
					UE_LOG(LogTemp, Warning, TEXT("[LCO.Flag] 모르는 플래그: %s"), *Arg);
					continue;
				}
				const bool bAdded = Story->SetFlag(static_cast<ELCOStoryFlag>(Value));
				UE_LOG(LogTemp, Log, TEXT("[LCO.Flag] %s %s"), *Arg, bAdded ? TEXT("획득") : TEXT("이미 있음"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GEvidenceCommand(
		TEXT("LCO.Evidence"), TEXT("LCO.Evidence <ID> [ID...] : 증거 항목을 수첩에 추가 (예: LCO.Evidence E10)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GI = GetGameInstance(World);
			ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
			UDataTable* Table = LoadObject<UDataTable>(nullptr, NotebookTablePath);
			if (!Notebook || !Table)
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCO.Evidence] NotebookSubsystem 또는 %s 없음"), NotebookTablePath);
				return;
			}

			for (const FString& Arg : Args)
			{
				const bool bAdded = Notebook->AddEntryFromTable(Table, FName(*Arg));
				UE_LOG(LogTemp, Log, TEXT("[LCO.Evidence] %s %s"), *Arg, bAdded ? TEXT("추가") : TEXT("추가 안 됨 (이미 있거나 행 없음)"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GChapterCommand(
		TEXT("LCO.Chapter"), TEXT("LCO.Chapter <ChapterID> : 현재 챕터 변경 (예: LCO.Chapter Chapter2)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GI = GetGameInstance(World);
			ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
			if (!Story || Args.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCO.Chapter] 사용법: LCO.Chapter Chapter2"));
				return;
			}

			Story->StartChapter(FName(*Args[0]));
			UE_LOG(LogTemp, Log, TEXT("[LCO.Chapter] 현재 챕터: %s"), *Story->GetCurrentChapterID().ToString());
		}));

	FAutoConsoleCommandWithWorldAndArgs GDialogueEventCommand(
		TEXT("LCO.DialogueEvent"), TEXT("LCO.DialogueEvent <EventID> : 대화 이벤트 발생 (예: LCO.DialogueEvent DONE_K07)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULocalPlayer* LocalPlayer = World ? World->GetFirstLocalPlayerFromController() : nullptr;
			ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
			if (!Dialogue || Args.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCO.DialogueEvent] DialogueSubsystem 없음 또는 EventID 없음"));
				return;
			}

			// 실제 대화와 같은 경로: OnDialogueEvent → LCONotebookUISubsystem → 수첩 기록
			Dialogue->OnDialogueEvent.Broadcast(TEXT("Debug"), TEXT("Debug"), FName(*Args[0]));
			UE_LOG(LogTemp, Log, TEXT("[LCO.DialogueEvent] %s 발생"), *Args[0]);
		}));

	FAutoConsoleCommandWithWorld GSaveCommand(
		TEXT("LCO.Save"), TEXT("LCO.Save : 현재 진행 상태 저장"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			UGameInstance* GI = GetGameInstance(World);
			ULCOSaveManager* SaveManager = GI ? GI->GetSubsystem<ULCOSaveManager>() : nullptr;
			const bool bStarted = SaveManager && SaveManager->SaveGame();
			UE_LOG(LogTemp, Log, TEXT("[LCO.Save] %s"), bStarted ? TEXT("저장 시작") : TEXT("저장 실패 (이미 저장 중이거나 SaveManager 없음)"));
		}));

	FAutoConsoleCommandWithWorld GContinueCommand(
		TEXT("LCO.Continue"), TEXT("LCO.Continue : 세이브 불러오기 (이어하기)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			UGameInstance* GI = GetGameInstance(World);
			ULCOSaveManager* SaveManager = GI ? GI->GetSubsystem<ULCOSaveManager>() : nullptr;
			const bool bStarted = SaveManager && SaveManager->StartContinue();
			UE_LOG(LogTemp, Log, TEXT("[LCO.Continue] %s"), bStarted ? TEXT("이어하기 시작") : TEXT("실패 (세이브 파일 없음 등)"));
		}));
}

#endif // !UE_BUILD_SHIPPING
