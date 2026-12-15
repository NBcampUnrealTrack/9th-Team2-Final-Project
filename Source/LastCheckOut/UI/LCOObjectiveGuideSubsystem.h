#pragma once

#include "CoreMinimal.h"
#include "Tickable.h"
#include "Game/LCOWaypointMarker.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCOObjectiveGuideSubsystem.generated.h"

class ALCOWaypointMarker;
class APawn;
class APlayerController;
class UInventoryComponent;
class ULCOObjectiveGuideWidget;
class UWorld;

USTRUCT(BlueprintType)
struct FLCOActiveObjective
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ELCOObjectiveTrack Track = ELCOObjectiveTrack::Main;
	UPROPERTY(BlueprintReadOnly) FName ObjectiveKey;
};

USTRUCT(BlueprintType)
struct FLCOObjectiveDefinition
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) ELCOObjectiveTrack Track = ELCOObjectiveTrack::Photo;
	UPROPERTY(EditAnywhere) FName ObjectiveKey;
	UPROPERTY(EditAnywhere) FName RequiredStateFlag;
	UPROPERTY(EditAnywhere) FName RequiredCompletedObjective;
	UPROPERTY(EditAnywhere) FName CompleteStateFlag;
};

// Runtime-only rows; order in the CSV is preserved within each tier.
struct FLCOObjectiveTierRow
{
	ELCOObjectiveTrack Track = ELCOObjectiveTrack::Main;
	int32 Tier = 0;
	FName ObjectiveKey;
	FName Target;
	FString Requires;
	FString SkipIf;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOTrackedTrackChanged, ELCOObjectiveTrack, Track);

/**
 * 이정표 UI 생성 / 표시 시점 관리 (LCOSenseUISubsystem처럼 DefaultGame.ini에 지정한 위젯을 뷰포트에 띄움)
 *
 * - Main / Photo / Bartender를 독립 진행하고 추적 중인 줄기 하나만 HUD에 표시
 * - 마커 기반 줄기는 표시 조건을 만족하는 미달성 마커 중 Order 최소를 선택
 * - Tracks with ObjectiveDefinitions use state flags for progression; their markers only supply locations.
 * - 표시하려는 순간 이미 달성 조건을 만족하면 연출 없이 달성 기록만 남기고 다음 마커로 넘어감
 * - 표시 중에 달성 조건을 만족하면 취소선 → 페이드 아웃 연출 후, 같은 맵의 다음 마커로 이어짐
 * - 달성 조건 변화 감지: 인벤토리 변경 / 수첩 변경 / 대화 종료 / 스토리 상태 플래그 변경
 * - 달성한 목표는 문구 키로 기록(세이브 포함)하고, 기록에 있는 목표는 다시 표시하지 않음 (조작키 안내 포함)
 *   달성 조건이 없는(None) 목표는 맵 이동 트리거로 맵을 떠날 때 달성으로 기록 (메인 메뉴 복귀 등 다른 맵 변경은 기록 안 함)
 * - 이어하기로 맵에 들어오면 로딩 화면이 사라진 뒤 판정 / 표시
 * - 맵이 바뀌면 위젯 제거
 * - 상호작용 문구와 같은 기준(대화 / 인벤토리 / 일시정지 / 마우스 커서 표시 등) + 로딩 화면 + 장소 자막 + 카메라 모드면 숨김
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
	ULCOObjectiveGuideSubsystem();
	UFUNCTION(BlueprintCallable, Category = "LCO|ObjectiveGuide")
	void SetTrackedTrack(ELCOObjectiveTrack Track);
	void SetTutorialObjective(FName ObjectiveKey, ALCOWaypointMarker* Marker = nullptr);
	bool IsObjectiveTrackingLocked() const;
	UFUNCTION(BlueprintPure, Category = "LCO|ObjectiveGuide")
	ELCOObjectiveTrack GetTrackedTrack() const { return TrackedTrack; }
	UFUNCTION(BlueprintPure, Category = "LCO|ObjectiveGuide")
	TArray<FLCOActiveObjective> GetActiveObjectives() const;
	UPROPERTY(BlueprintAssignable, Category = "LCO|ObjectiveGuide")
	FOnLCOTrackedTrackChanged OnTrackedTrackChanged;
	const TMap<ELCOObjectiveTrack, FName>& GetCurrentObjectiveKeys() const { return CurrentObjectiveKeys; }
	void RestoreObjectiveTracks(ELCOObjectiveTrack Track, const TMap<ELCOObjectiveTrack, FName>& Keys);

	bool IsTrackStarted(ELCOObjectiveTrack Track) const;
	bool IsTrackComplete(ELCOObjectiveTrack Track) const;
	TArray<FName> GetCompletedObjectivesForTrack(ELCOObjectiveTrack Track) const;
	void DumpObjectives() const;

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
	// 표시 중인 목표가 달성 조건 없는(None) 목표이고 마커의 bCompleteOnLeaveMap이 켜져 있으면 달성으로 기록
	void NotifyLeavingMapByTransition();

private:
	void LoadObjectiveTiers();
	bool EvaluateTierCondition(const FString& Expression) const;
	bool IsTierRowComplete(const FLCOObjectiveTierRow& Row) const;
	bool ReconcileTierObjectives();
	TArray<FLCOObjectiveTierRow> ObjectiveTiers;
	bool bPastTrackStarted = false;

	// 목표 문구 키를 달성 기록에 추가 (중복 무시)
	void RecordGuideObjectiveCompleted(const ALCOWaypointMarker* Marker);

	// 달성 기록이 교체 / 초기화된 뒤 이 맵을 처음부터 다시 판정 (표시 중인 목표도 다시 고름)
	void RestartCurrentWorld();

	// 수첩 목표 탭에 이정표 목표 항목 추가 (ID = 목표 문구 키, 이미 있으면 무시)
	// 달성 기록과 모든 줄기의 현재 목표를 넣음 (이어하기 / 이전 세이브 보충)
	// 완료 표시는 NotebookTags.csv의 DoneWhen "GUIDE:<키>"로 수첩이 판정
	void SyncNotebookObjectives(const ALCOWaypointMarker* ShownMarker = nullptr);
	void AddNotebookObjective(FName ObjectiveKey, bool bIsNew);

	// 마커의 목표 문구 키 (비어 있으면 None → 달성 기록 / 확인 안 함)
	static FName GetMarkerObjectiveKey(const ALCOWaypointMarker* Marker);

	// 표시 조건 (RequiredStateFlag + RequiredCompletedObjective)
	bool IsShowConditionMet(const ALCOWaypointMarker* Marker) const;

	// 달성 조건 (조건 없음이면 false). 아이템 조건인데 캐릭터가 없으면 bOutNeedsPawn = true
	bool IsCompleteConditionMet(const ALCOWaypointMarker* Marker, bool& bOutNeedsPawn) const;

	// 상태가 바뀔 때마다 호출: 표시 중이면 달성 확인, 아니면 다음에 표시할 마커를 고름
	void RefreshGuide();
	void ShowMarker(ALCOWaypointMarker* Marker, FName ObjectiveKey = NAME_None, bool bSyncNotebook = true);
	void RecordObjectiveKey(FName Key, bool bFromDefinition = false);
	const FLCOObjectiveDefinition* FindObjectiveDefinition(FName Key) const;
	bool HasObjectiveDefinitions(ELCOObjectiveTrack Track) const;
	TArray<ELCOObjectiveTrack> GetObjectiveTracks() const;
	bool IsDefinitionComplete(const FLCOObjectiveDefinition& Definition) const;
	bool IsDefinitionVisible(const FLCOObjectiveDefinition& Definition) const;
	bool ReconcileDefinitionObjectives();
	ELCOObjectiveTrack ResolveObjectiveTrack(FName Key) const;
	UPROPERTY(Config, EditAnywhere, Category = "LCO|ObjectiveGuide")
	TArray<FLCOObjectiveDefinition> ObjectiveDefinitions;
	ELCOObjectiveTrack TrackedTrack = ELCOObjectiveTrack::Main;
	TOptional<ELCOObjectiveTrack> TrackBeforeTrackingLock;
	TMap<ELCOObjectiveTrack, FName> CurrentObjectiveKeys;
	TMap<FName, ELCOObjectiveTrack> KnownObjectiveTracks;
	FName DisplayedObjectiveKey;
	bool bReturnToMainAfterCompletion = false;

	// 지금 표시 중인 위젯 제거 (달성 연출이 끝났거나 맵이 바뀔 때)
	void RemoveGuideWidget();

	UFUNCTION()
	void HandleStateFlagChanged(FName FlagName, bool bIsSet);

	UFUNCTION()
	void HandleLoadingFinished(bool bSuccess);

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UFUNCTION()
	void HandleKeyMappingChanged(FName MappingName, FName SwappedMappingName);
	void RefreshControlHints();

	// 달성 조건 변화 감지
	UFUNCTION()
	void HandleInventoryChanged();

	UFUNCTION()
	void HandleNotebookChanged();

	UFUNCTION()
	void HandleDialogueFinished(FName DialogueID, bool bCompletedNormally);

	void BindInventory(APawn* Pawn);
	void UnbindInventory();

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	// 이 맵의 마커를 모아 판정 시작 (같은 맵이면 다시 판정만)
	void TryStartForWorld(UWorld* World);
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

	// 이 맵의 마커 (Order 순)
	TArray<TWeakObjectPtr<ALCOWaypointMarker>> WorldMarkers;

	// 지금 표시 중인 마커
	TWeakObjectPtr<ALCOWaypointMarker> ActiveMarker;
	TWeakObjectPtr<ALCOWaypointMarker> TutorialMarker;
	FName TutorialObjectiveKey;
	TWeakObjectPtr<UWorld> TutorialObjectiveWorld;

	TWeakObjectPtr<UInventoryComponent> BoundInventory;

	// 로딩 화면이 끝나면 판정
	bool bWaitingForLoading = false;

	// 아이템 조건 확인에 플레이어 캐릭터가 필요한데 아직 없음 (Tick에서 다시 판정)
	bool bWaitingForPawn = false;

	// 표시 중인 목표를 달성해 연출 중 (끝나면 다음 마커)
	bool bActiveCompleted = false;

	// 이 맵에서 목표를 한 번이라도 띄웠는지 (첫 목표는 갱신 소리를 늦춤)
	bool bShownGuideInActiveWorld = false;

	// 판정 중 다시 들어오지 않게 (달성 기록 → 수첩 변경 → 다시 판정)
	bool bRefreshing = false;
	bool bRefreshPending = false;

	// 달성한 이정표 목표 문구 키 (맵을 오가도 유지, 세이브에 저장)
	TArray<FName> CompletedGuideObjectives;

	// 장소 자막 확인은 위젯 전체를 훑으므로 가끔만
	double NextCaptionCheckTime = 0.0;
	bool bCaptionVisible = false;
};
