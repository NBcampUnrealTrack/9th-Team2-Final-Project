#pragma once

#include "CoreMinimal.h"
#include "Tickable.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCOObjectiveGuideSubsystem.generated.h"

class ALCOWaypointMarker;
class APawn;
class APlayerController;
class UInventoryComponent;
class ULCOObjectiveGuideWidget;
class UWorld;

/**
 * 이정표 UI 생성 / 표시 시점 관리 (LCOSenseUISubsystem처럼 DefaultGame.ini에 지정한 위젯을 뷰포트에 띄움)
 *
 * - 맵에 ALCOWaypointMarker가 있을 때만 동작
 * - 마커의 RequiredStateFlag(기본 C1_TaxiArrivalPlayed)가 켜지는 순간 표시 (택시 도착 대화가 끝날 때)
 *   이어하기로 이미 켜진 상태에서 맵에 들어오면 로딩 화면이 사라진 뒤 바로 표시
 * - 마커에 CompleteWhenHasItem이 있으면: 이미 가지고 있으면 표시 안 함, 표시 중에 얻으면 달성 연출 후 제거
 * - 달성한 목표는 문구 키로 기록(세이브 포함)하고, 기록에 있는 목표는 다시 표시하지 않음 (조작키 안내 포함)
 *   CompleteWhenHasItem이 없는 목표는 맵 이동 트리거로 맵을 떠날 때 달성으로 기록 (메인 메뉴 복귀 등 다른 맵 변경은 기록 안 함)
 * - 맵이 바뀌면 위젯 제거
 * - 상호작용 문구와 같은 기준(대화 / 인벤토리 / 일시정지 / 마우스 커서 표시 등) + 로딩 화면 + 장소 자막이 있으면 숨김
 *
 * 설정: Config/DefaultGame.ini
 *   [/Script/LastCheckOut.LCOObjectiveGuideSubsystem]
 *   GuideWidgetClass=/Game/UI/HUD/WBP_ObjectiveGuide.WBP_ObjectiveGuide_C
 */
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOObjectiveGuideSubsystem : public ULocalPlayerSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	// FTickableGameObject (수첩처럼 게임을 일시정지하는 UI가 열려도 숨김 처리를 해야 하므로 일시정지 중에도 Tick)
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	UFUNCTION(BlueprintPure, Category = "LCO|ObjectiveGuide")
	ULCOObjectiveGuideWidget* GetGuideWidget() const { return GuideWidget; }

	// ---------- 달성한 이정표 목표 (목표 문구 키 기준, 세이브에 저장) ----------

	// 이 목표 문구 키를 이미 달성했는지 (달성한 목표는 다시 표시하지 않음)
	UFUNCTION(BlueprintPure, Category = "LCO|ObjectiveGuide")
	bool IsGuideObjectiveCompleted(FName ObjectiveTextKey) const { return CompletedGuideObjectives.Contains(ObjectiveTextKey); }

	// 세이브용 (LCOSaveManager 수집부)
	const TArray<FName>& GetCompletedGuideObjectives() const { return CompletedGuideObjectives; }

	// 이어하기 복원 (LCOSaveManager 복원부). 기존 기록을 교체
	void RestoreCompletedGuideObjectives(const TArray<FName>& InCompleted);

	// 새 게임 시작 시 초기화 (LCOGameMode::StartNewGameProgress)
	void ResetCompletedGuideObjectives();

	// 플레이어가 맵 이동 트리거로 이 맵을 떠날 때 (LCOLevelTransitionTrigger가 이동 직전에 호출)
	// 표시 중인 목표가 달성 조건 아이템이 없는 목표(예: 호텔로 들어가자)면 달성으로 기록
	void NotifyLeavingMapByTransition();

private:
	// 목표 문구 키를 달성 기록에 추가 (중복 무시)
	void RecordGuideObjectiveCompleted(const ALCOWaypointMarker* Marker);

	// 달성 기록이 교체 / 초기화된 뒤, 이전 기록 때문에 건너뛴 이 맵의 목표를 다시 판정
	void ReevaluateSkippedGuide();

	// 수첩 목표 탭에 이정표 목표 항목 추가 (ID = 목표 문구 키, 이미 있으면 무시)
	// 달성 기록에 있는 목표를 모두 넣고(이어하기 / 이전 세이브 보충), ShownMarker가 있으면 지금 표시하는 목표도 넣음
	// 완료 표시는 NotebookTags.csv의 DoneWhen "GUIDE:<키>"로 수첩이 판정
	void SyncNotebookObjectives(const ALCOWaypointMarker* ShownMarker = nullptr);
	void AddNotebookObjective(FName ObjectiveKey, bool bIsNew);

	// 마커의 목표 문구 키 (비어 있으면 None → 달성 기록 / 확인 안 함)
	static FName GetMarkerObjectiveKey(const ALCOWaypointMarker* Marker);

	UFUNCTION()
	void HandleStateFlagChanged(FName FlagName, bool bIsSet);

	UFUNCTION()
	void HandleLoadingFinished(bool bSuccess);

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UFUNCTION()
	void HandleKeyMappingChanged(FName MappingName, FName SwappedMappingName);

	// 마커의 CompleteWhenHasItem을 얻었는지 확인 (인벤토리 OnInventoryChanged)
	UFUNCTION()
	void HandleInventoryChanged();

	void BindInventory(APawn* Pawn);
	void UnbindInventory();
	bool HasCompleteItem(const APawn* Pawn) const;

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	// 이 맵에 마커가 있으면 표시 조건 확인 (바로 표시 / 로딩 대기 / 플래그 대기)
	void TryStartForWorld(UWorld* World);
	void ShowGuide();
	void CleanupGuide();

	bool IsGuideSuppressed();
	bool IsLoadingScreenActive() const;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|ObjectiveGuide")
	TSoftClassPtr<ULCOObjectiveGuideWidget> GuideWidgetClass;

	// 직감 HUD(4)보다 아래, 상호작용 HUD보다 위
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|ObjectiveGuide")
	int32 ViewportZOrder = 3;

	UPROPERTY(Transient)
	TObjectPtr<ULCOObjectiveGuideWidget> GuideWidget;

	TWeakObjectPtr<UWorld> ActiveWorld;
	TWeakObjectPtr<ALCOWaypointMarker> ActiveMarker;

	TWeakObjectPtr<UInventoryComponent> BoundInventory;

	bool bWaitingForFlag = false;
	bool bWaitingForLoading = false;

	// 표시할 차례인데 아직 플레이어 캐릭터가 없음 (아이템 보유 여부를 확인한 뒤 표시해야 해서 대기)
	bool bWaitingForPawn = false;

	// 이 맵의 목표를 이미 달성함 (다시 표시하지 않음)
	bool bCompletedForWorld = false;

	// 달성한 이정표 목표 문구 키 (맵을 오가도 유지, 세이브에 저장)
	TArray<FName> CompletedGuideObjectives;

	// 장소 자막 확인은 위젯 전체를 훑으므로 가끔만
	double NextCaptionCheckTime = 0.0;
	bool bCaptionVisible = false;
};
