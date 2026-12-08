#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Notebook/LCONotebookTypes.h"
#include "Core/LCOGameInstance.h"
#include "Save/LCOWorldStateTypes.h"
#include "LCOSaveGame.generated.h"

// 세이브 파일에 들어가는 데이터 (UPROPERTY로 선언한 변수만 파일에 저장됨)
// 저장·불러오기 → LCOSaveManager 담당
UCLASS()
class LASTCHECKOUT_API ULCOSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	// 세이브 파일 형식 버전 (저장 항목이 바뀌면 올림)
	UPROPERTY()
	int32 SaveVersion = 1;

	// 저장한 시각
	UPROPERTY()
	FDateTime SavedTime;

	// 저장한 맵 경로, 이어하기 시 이 맵으로 이동
	// (예시: /Game/Maps/TestMap).
	UPROPERTY()
	FString MapName;

	// Independent photo snapshot. Empty for saves written before slot support.
	UPROPERTY()
	FString PhotoSnapshot;

	// Missing in older saves: an empty value selects the localized default name.
	UPROPERTY()
	FString CustomPlayerName;

	// Absent in older saves: keep the already established default name.
	UPROPERTY()
	bool bNameDecided = true;

	// [Story]
	UPROPERTY()
	FName ChapterID = NAME_None;

	UPROPERTY()
	FName ObjectiveID = NAME_None;

	UPROPERTY()
	TArray<FName> CompletedObjectives;

	// 획득한 증언 / 키워드 플래그 이름 (예: "T02", "K01")
	UPROPERTY()
	TArray<FName> StoryFlags;

	// 켜져 있는 상태 플래그 이름 (예: "C2_NotebookConfiscated")
	UPROPERTY()
	TArray<FName> StateFlags;
	
	// [수첩] (목표 / 단서 / 증언 / 사진)
	UPROPERTY()
	TArray<FLCONotebookEntry> NotebookEntries;

	// [수첩] 받은 대화 EventID 목록 (회색 처리 EVENT: 조건, LCONotebookSubsystem). 이전 세이브에는 없음 → 빈 목록
	UPROPERTY()
	TArray<FName> ReceivedDialogueEvents;
	
	// [Player] 인벤토리 / 퀵슬롯 / 시점 (맵 이동용 보관 구조체 재사용)
	UPROPERTY()
	FLCOPlayerCarryData PlayerData;

	// [Player] 저장 당시 위치 / 바라보는 방향 (이어하기 시 이 자리에서 시작, 세이브 버전 2부터)
	UPROPERTY()
	bool bHasPlayerTransform = false;

	UPROPERTY()
	FVector PlayerLocation = FVector::ZeroVector;

	// 컨트롤러 회전 (카메라가 보던 방향)
	UPROPERTY()
	FRotator PlayerRotation = FRotator::ZeroRotator;

	// 저장 당시 플레이어가 있었는지 (메뉴 등 플레이어 없는 곳에서 저장하면 false)
	UPROPERTY()
	bool bHasPlayerData = false;

	// [맵 상태] 맵별 문 / 서랍장 / 트리거 상태 (맵 경로 → 액터별 상태)
	UPROPERTY()
	TMap<FName, FLCOMapSaveState> MapStates;

	// [퍼즐] 해결한 퍼즐 ID 목록 (LCOPuzzleSubsystem)
	UPROPERTY()
	TArray<FName> SolvedPuzzleIDs;

	// [대화] 첫 대화를 끝까지 본 NPC ID 목록 (LCODialogueSubsystem)
	UPROPERTY()
	TArray<FName> CompletedFirstConversations;

	// Act 1 NPCs whose first repeat conversation was completed in this slot.
	UPROPERTY()
	TArray<FName> CompletedActOneRepeatConversations;

	// Per-line replay skip history. Older saves start with an empty history.
	UPROPERTY()
	TArray<FString> ReadDialogueLines;

	// [이정표] 달성한 이정표 목표 문구 키 목록 (LCOObjectiveGuideSubsystem). 달성한 목표는 다시 표시하지 않음
	// 이전 세이브에는 없으므로 빈 배열로 읽힘 (세이브 버전 변경 없음)
	UPROPERTY()
	TArray<FName> CompletedGuideObjectives;

	UPROPERTY()
	ELCOObjectiveTrack TrackedObjectiveTrack = ELCOObjectiveTrack::Main;
	UPROPERTY()
	TMap<ELCOObjectiveTrack, FName> CurrentObjectiveKeys;

	// [시간대] 지금까지 진행된 시간대 (LCOGameInstance)
	UPROPERTY()
	ELCOTimeOfDay TimeOfDay = ELCOTimeOfDay::Noon;
};
