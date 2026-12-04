#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Core/LCOAchievementTypes.h"
#include "Story/LCOStoryTypes.h"
#include "Notebook/LCONotebookTypes.h"
#include "LCOAchievementSubsystem.generated.h"

class UDataTable;
class ULCOAchievementSaveGame;
class ALCOPlayerCharacter;
class ULCOQuickSlotComponent;
class AController;
class ALCOPuzzleBase;
class ULCORevealDiscoveryComponent;
class ULevel;
struct FActorsInitializedParams;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOAchievementUnlocked, FName, AchievementID);

// 도전과제 달성 판단 · 진행도 저장 (GameInstance 단위)
// - 목록은 DT_Achievements (Row 구조체 FLCOAchievementRow)
// - Unlock: 단발 / AddProgress: 횟수 / AddUnique: 서로 다른 대상 수집 (같은 대상은 한 번만)
// - HandleActorInteracted: 액터 태그(ActorTag) / 클래스(ActorClass)가 맞는 도전과제를 자동 진행 (상호작용, UV 발견)
// - 스토리(막 클리어) / 수첩(단서 · 추리) 신호와, 맵이 열릴 때 퍼즐 · UV 흔적 신호를 자동으로 받음
// - 진행도는 별도 슬롯(LCO_Achievements)에 저장, 새 게임을 시작해도 유지
// - 콘솔: LCO.Ach.List (목록 · 진행도), LCO.Ach.CheckTags (열린 맵의 태그 개수), LCO.Ach.Reset (개발용 초기화)
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOAchievementSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static ULCOAchievementSubsystem* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "LCO|Achievement")
	void Unlock(FName AchievementID);

	UFUNCTION(BlueprintCallable, Category = "LCO|Achievement")
	void AddProgress(FName AchievementID, int32 Amount = 1);

	// Key: 대상 구분 이름 (액터면 MakeActorKey 사용)
	UFUNCTION(BlueprintCallable, Category = "LCO|Achievement")
	void AddUnique(FName AchievementID, FName Key);

	// 이 액터의 태그 / 클래스와 맞는 도전과제를 모두 진행 (Count는 +1, Unique는 액터 키로 수집, Once는 달성)
	UFUNCTION(BlueprintCallable, Category = "LCO|Achievement")
	void HandleActorInteracted(const AActor* Actor);

	UFUNCTION(BlueprintPure, Category = "LCO|Achievement")
	bool IsUnlocked(FName AchievementID) const;

	// 현재 진행 수 (Once는 달성 시 1)
	UFUNCTION(BlueprintPure, Category = "LCO|Achievement")
	int32 GetProgress(FName AchievementID) const;

	// 맵 + 액터 이름 (레벨 인스턴스면 인스턴스 경로 포함). 맵이 달라도 겹치지 않음
	static FName MakeActorKey(const AActor* Actor);

	// 수집형 키: NPC면 NPC ID (맵이 달라도 같은 NPC는 한 명), 그 외는 MakeActorKey
	static FName MakeUniqueKey(const AActor* Actor);

	UPROPERTY(BlueprintAssignable, Category = "LCO|Achievement")
	FOnLCOAchievementUnlocked OnAchievementUnlocked;

	// 콘솔 명령용
	void LogList() const;
	void LogTagsInWorld(UWorld* World) const;
	void ResetAll();

protected:
	UPROPERTY(Config)
	FSoftObjectPath AchievementTablePath;

private:
	UFUNCTION()
	void HandleReportResolved(ELCOStoryFlag PresentedKeyword, ELCOReportResult Result);

	UFUNCTION()
	void HandleChapterAdvanced(FName CompletedChapterID, FName NewChapterID);

	UFUNCTION()
	void HandleNotebookEntryAdded(const FLCONotebookEntry& Entry);

	UFUNCTION()
	void HandlePuzzleSolved(ALCOPuzzleBase* Puzzle);

	UFUNCTION()
	void HandlePuzzleFailed(ALCOPuzzleBase* Puzzle);

	UFUNCTION()
	void HandleRevealDiscovered(ULCORevealDiscoveryComponent* Discovery);

	// 플레이어가 빙의될 때 소모품 · 손전등 신호에 연결 (맵 이동마다 새 플레이어)
	UFUNCTION()
	void HandlePawnControllerChanged(APawn* Pawn, AController* Controller);

	// 소모품 사용 (퀵슬롯 · 인벤토리)
	UFUNCTION()
	void HandleQuickSlotItemUsed(int32 SlotIndex, FName ItemID);

	// 손전등 켜고 끔 → 켜진 동안 시간 누적
	UFUNCTION()
	void HandleFlashlightToggled(bool bIsOn);

	void TickFlashlight();
	void FlushFlashlightTime();
	void UnbindPlayer();

	// 맵이 열리거나 레벨(인스턴스)이 붙을 때 퍼즐 · UV 흔적에 연결
	void HandleWorldActorsInitialized(const FActorsInitializedParams& Params);
	void HandleLevelAdded(ULevel* Level, UWorld* World);
	void BindLevelActors(ULevel* Level);

	static FName GetPuzzleKey(const ALCOPuzzleBase* Puzzle);

	const FLCOAchievementRow* FindRow(FName AchievementID) const;
	void CheckComplete(FName AchievementID, const FLCOAchievementRow& Row, int32 Current);
	void SendToPlatform(FName AchievementID, const FLCOAchievementRow& Row) const;

	void LoadData();
	void MarkDirty();
	void SaveNow();

	UPROPERTY()
	TObjectPtr<UDataTable> AchievementTable;

	UPROPERTY()
	TObjectPtr<ULCOAchievementSaveGame> Data;

	bool bDirty = false;
	FTimerHandle SaveTimer;

	// 이번 실행에서 한 번이라도 실패한 퍼즐 (실패 없이 해결 판정용)
	TSet<FName> FailedPuzzles;

	FDelegateHandle WorldInitHandle;
	FDelegateHandle LevelAddedHandle;

	TWeakObjectPtr<ALCOPlayerCharacter> BoundPlayer;
	TWeakObjectPtr<ULCOQuickSlotComponent> BoundQuickSlot;

	// 손전등이 켜진 채 아직 진행도에 더하지 않은 초
	int32 PendingFlashlightSeconds = 0;
	FTimerHandle FlashlightTimer;
};
