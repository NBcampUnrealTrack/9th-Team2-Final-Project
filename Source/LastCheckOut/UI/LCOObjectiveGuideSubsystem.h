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

private:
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

	// 장소 자막 확인은 위젯 전체를 훑으므로 가끔만
	double NextCaptionCheckTime = 0.0;
	bool bCaptionVisible = false;
};
