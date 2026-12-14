#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Notebook/LCONotebookTypes.h"
#include "LCOTutorialSubsystem.generated.h"

class APlayerController;
class APawn;
class ALCOFieldItem;
class ALCOPhone;
class ALCOWaypointMarker;
class ULCOSenseComponent;
class ULCOPhoneOverlayWidget;
class UInventoryComponent;

/**
 * 통화 밖에서 뜨는 튜토리얼 카드 (게임 전체에서 종류마다 한 번만)
 * - Camera  : 촬영 지점(LCOCameraCapturePointComponent) 근처에 처음 들어갔을 때
 * - Notebook: after acquiring NotebookTutorialTriggerEntry (default E01).
 * - Flashlight / UVLight: on acquiring each light.
 * - Sense: after the first call with the senior colleague, followed by a pickup exercise.
 *
 * 본 튜토리얼은 Story 상태 플래그 "TUT_SHOWN_<Id>"로 기록 → 세이브에 저장, 새 게임 시 초기화
 * 대화 중·일시정지 중·UI가 열려 있으면 닫힐 때까지 기다렸다가 띄움
 * 카드가 떠 있는 동안 게임 일시정지, F 길게 눌러 닫기
 */
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOTutorialSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static const FName CameraTutorialId;
	static const FName NotebookTutorialId;
	static const FName FlashlightTutorialId;
	static const FName UVLightTutorialId;
	static const FName PhoneSaveTutorialId;
	static const FName CombineTutorialId;
	static const FName MoveTutorialId;
	static const FName CrouchTutorialId;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// 튜토리얼 표시 요청 (이미 봤으면 무시, 지금 못 띄우면 대기열에 넣었다가 가능할 때 표시)
	UFUNCTION(BlueprintCallable, Category = "LCO|Tutorial")
	void RequestTutorial(FName TutorialId);
	void StartSensePractice(ALCOPhone* Phone, APawn* Pawn);
	bool IsSensePracticeActive(const UWorld* World) const;
	FName GetSensePracticeBlockerLine(const UWorld* World) const;

	// ---------- 단서 조합 연습 (산책로 사진 E02 뒤) ----------
	// Center 둘레 Radius 밖으로 못 나감. 수첩을 열면 조합 튜토 카드, EntryA / EntryB가 맥동
	// ResultEntry(추리)를 만든 뒤 플레이어가 수첩을 닫으면 끝나고 OnFinished 호출
	void StartCombinePractice(APawn* Pawn, const FVector& Center, float Radius, FName EntryA, FName EntryB, FName ResultEntry, FSimpleDelegate OnFinished);
	bool IsCombinePracticeActive() const { return bCombinePracticeActive; }
	// 맥동시킬 항목인지 (결과 추리를 만들면 false)
	bool IsCombinePracticeEntry(FName EntryID) const;
	// 연습 중이고 아직 조합 전이면 수첩 닫기를 막고 안내 독백 (true = 막음)
	bool BlockNotebookCloseWithHint(const UObject* WorldContextObject);
	void NotifyNotebookOpened(APlayerController* PC);
	void NotifyNotebookClosed();

	UFUNCTION(BlueprintPure, Category = "LCO|Tutorial")
	bool HasShownTutorial(FName TutorialId) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Tutorial")
	bool IsTutorialOpen() const { return ActiveCard != nullptr; }

	// F를 이 시간만큼 누르고 있으면 닫힘 (통화 카드와 같은 값)
	UPROPERTY(EditAnywhere, Category = "LCO|Tutorial", meta = (ClampMin = "0.05"))
	float HoldToCloseSeconds = 0.7f;

	UPROPERTY(Config, EditAnywhere, Category = "LCO|Tutorial")
	FName NotebookTutorialTriggerEntry = TEXT("E01");

private:
	UFUNCTION()
	void HandleNotebookEntryAdded(const FLCONotebookEntry& Entry);

	UFUNCTION()
	void HandleInventoryItemAdded(FName ItemID, int32 Quantity);

	UFUNCTION()
	void HandleLoadingFinished(bool bSuccess);

	UFUNCTION()
	void HandlePracticeSenseUsed(bool bSuccess);
	UFUNCTION()
	void HandlePracticeItemPickedUp(ALCOFieldItem* Item, AActor* Interactor, FName ItemID, int32 Quantity);
	void SpawnSensePracticeItem(APlayerController* PC);
	void UpdateSensePracticeObjective(FName ObjectiveKey, ALCOWaypointMarker* Marker = nullptr);
	void ResumeSensePractice();
	void CleanupSensePractice(bool bDestroyItem, bool bClearObjective = true);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandleWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaTime);
	void BindInventory(UWorld* World);
	// 직감 연습 중에는 전화기 둘레(직감 최대 범위 - 1m) 밖으로 못 나가게 막음
	void ConfinePracticePawn(UWorld* World);
	// Center 둘레 Radius(수평) 밖이면 가장자리로 되돌림 (true = 되돌림)
	static bool ConfineToCircle(APawn* Pawn, const FVector& Center, double Radius);
	// 막는 독백 (3초에 한 번, 대사 CSV 우선 → UI.csv)
	void ShowPracticeLine(APawn* Pawn, FName LineKey, bool bThrottle);
	bool HasCombinePracticeResult() const;
	void EndCombinePractice(bool bNotify);

	// Existing-save fallback after loading, independent of deduction availability.
	void CheckNotebookTutorial();
	void CheckLightTutorials();
	bool IsNearReportPhone(APlayerController* PC) const;

	bool Tick(float DeltaTime);
	void EnsureTicker();
	APlayerController* GetReadyPlayerController() const;
	void ShowCard(APlayerController* PC, FName TutorialId);
	void HandleCardHoldComplete();
	void CloseCard(bool bImmediate = false);

	static FName MakeShownFlag(FName TutorialId);

	TArray<FName> PendingTutorials;

	UPROPERTY(Transient)
	TObjectPtr<ULCOPhoneOverlayWidget> ActiveCard;

	TWeakObjectPtr<APlayerController> ActivePlayerController;
	TWeakObjectPtr<UInventoryComponent> BoundInventory;
	TWeakObjectPtr<ALCOPhone> PracticePhone;
	TWeakObjectPtr<UWorld> PracticeWorld;
	TWeakObjectPtr<APawn> PracticePawn;
	TWeakObjectPtr<ULCOSenseComponent> PracticeSense;
	TWeakObjectPtr<ALCOFieldItem> PracticeItem;
	TWeakObjectPtr<ALCOWaypointMarker> PracticeMarker;
	bool bPracticeSenseUsed = false;
	// 직감 연습: 능력을 쓴 뒤 아이템을 줍기 전에 태그 "TutorialCrouch" 볼륨에 들어가면 앉기 카드
	void CheckCrouchTutorialVolume(UWorld* World, APawn* Pawn);
	TArray<TWeakObjectPtr<AActor>> CrouchVolumes;
	TWeakObjectPtr<UWorld> CrouchVolumesWorld;
	double LastConfineLineTime = -1000.0;

	// 단서 조합 연습
	bool bCombinePracticeActive = false;
	bool bCombineCardShown = false;
	// 수첩이 열리는 연출·첫 포커스가 끝난 뒤 카드를 띄움
	bool bCombineCardPending = false;
	double CombineCardShowTime = 0.0;
	TWeakObjectPtr<APlayerController> CombineCardPC;
	TWeakObjectPtr<APawn> CombinePawn;
	TWeakObjectPtr<UWorld> CombineWorld;
	FVector CombineCenter = FVector::ZeroVector;
	double CombineRadius = 1200.0;
	FName CombineEntryA;
	FName CombineEntryB;
	FName CombineResult;
	FSimpleDelegate OnCombinePracticeFinished;
	FName ActiveTutorialId;
	bool bPausedByCard = false;
	bool bCloseRequested = false;

	FTSTicker::FDelegateHandle TickerHandle;
};
