#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "LCOPowerOutageEvent.generated.h"

class ALCOFieldItem;
class ALCOOpenableBase;
class ALCOPuzzleBase;
class UMaterialInterface;
class UMeshComponent;
class UBillboardComponent;

// 정전 중 형광등 메시의 원래 머티리얼 (복구할 때 되돌림)
USTRUCT()
struct FLCOOutageLampMaterials
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> Mesh;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;
};

// 아이템을 주웠을 때 띄울 대사 (DialogueID 파일의 노드)
USTRUCT(BlueprintType)
struct FLCOOutagePickupDialogue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage")
	TObjectPtr<ALCOFieldItem> Item;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage")
	FName StartNode;
};

// 정전 이벤트 (맵에 하나 배치)
// 1) TriggerItem(손전등 등)을 주우면 LightsToTurnOff가 FlickerCount번 깜빡이다 꺼짐 (LampMeshes는 LampOffMaterial로)
// 2) 꺼지는 순간: SwapHideActors 숨김 / SwapShowActors 표시, OutageLockedDoors 닫고 잠금, OutageOnlyActors 표시, 정전 대사
//    - bLockDoorsOnPickup이면 문은 아이템을 줍는 순간 닫고 잠금, bCloseDoorsSilently면 애니메이션 · 소리 없이 닫힌 상태로 맞춤
// 3) PowerPuzzle(배전반)이 해결되면 조명 · 형광등 복구, 잠갔던 문 잠금 해제, OutageOnlyActors 숨김 (교체한 액터는 그대로)
// - SwapShowActors / OutageOnlyActors는 시작할 때 자동으로 숨김 (충돌 포함)
// - 원래 잠겨 있던 문은 잠그지도 풀지도 않음
// - 정전 전 / 정전 중 / 복구 후 상태를 맵 이동 / 세이브 시 유지
// - 조명 Mobility는 Movable 또는 Stationary (Static 조명은 꺼지지 않음)
// - PickupDialogues: 퓨즈 등 아이템을 주우면 대사 (DialogueID 파일의 StartNode)
UCLASS()
class LASTCHECKOUT_API ALCOPowerOutageEvent : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOPowerOutageEvent();

	// 아이템 없이 직접 정전 시작 (BP / 다른 연출에서 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|PowerOutage")
	void StartOutage();

	UFUNCTION(BlueprintPure, Category = "LCO|PowerOutage")
	bool IsPowerOut() const { return Phase == EPhase::Flickering || Phase == EPhase::Dark; }

	bool HasOutageStarted() const { return Phase != EPhase::Idle; }
	bool IsPowerRestored() const { return Phase == EPhase::Restored; }
	FSimpleMulticastDelegate OnOutageStateChanged;

	// ILCOSaveableActor: bIsEnabled = 아직 정전 전, bIsOpen = 전기 복구됨, Items = 이 이벤트가 잠근 문 번호
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// BP 연출 이벤트 (사운드 등)

	// 깜빡일 때마다. bLightsOn = 다시 켜졌는지
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|PowerOutage")
	void OnLightFlicker(bool bLightsOn, int32 FlickerIndex);

	// 완전히 정전된 순간
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|PowerOutage")
	void OnPowerOut();

	// 전기가 복구된 순간
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|PowerOutage")
	void OnPowerRestored();

	// 이 아이템을 주우면 정전 시작
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage")
	TObjectPtr<ALCOFieldItem> TriggerItem;

	// 꺼질 조명 액터
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Light")
	TArray<TObjectPtr<AActor>> LightsToTurnOff;

	// 꺼지기 전 깜빡이는 횟수 (0 = 바로 꺼짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Light", meta = (ClampMin = "0"))
	int32 FlickerCount = 5;

	// 깜빡임 간격 최소 / 최대 (이 사이에서 랜덤)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Light", meta = (ClampMin = "0.01", Units = "s"))
	float FlickerIntervalMin = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Light", meta = (ClampMin = "0.01", Units = "s"))
	float FlickerIntervalMax = 0.2f;

	// 전기가 복구될 때 켜지기 전 깜빡이는 횟수 (0 = 바로 켜짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Light", meta = (ClampMin = "0"))
	int32 RestoreFlickerCount = 3;

	// 정전 중 머티리얼을 바꿀 형광등 메시 액터
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Light")
	TArray<TObjectPtr<AActor>> LampMeshes;

	// 꺼진 형광등 머티리얼 (비우면 바꾸지 않음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Light")
	TObjectPtr<UMaterialInterface> LampOffMaterial;

	// 정전되면 사라질 액터 (퓨즈가 다 꽂힌 가짜 배전반 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Swap")
	TArray<TObjectPtr<AActor>> SwapHideActors;

	// 정전되면 나타날 액터 (진짜 퍼즐 배전반 등). 복구 후에도 남음
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Swap")
	TArray<TObjectPtr<AActor>> SwapShowActors;

	// 정전 중에만 보일 액터 (엘리베이터 버튼 / 출구 문 InspectSpot 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Swap")
	TArray<TObjectPtr<AActor>> OutageOnlyActors;

	// 정전 중 멈출 기계 (세탁기 AmbientSound 등). 완전히 꺼질 때 소리를 끄고, 복구되면 다시 켬 (자동 재생 소리만)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Swap")
	TArray<TObjectPtr<AActor>> OutageStoppedActors;

	// 정전 중 잠글 문 (열려 있으면 닫고 잠금). 복구되면 잠금 해제
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Door")
	TArray<TObjectPtr<ALCOOpenableBase>> OutageLockedDoors;

	// 켜면 깜빡임을 기다리지 않고 TriggerItem을 줍는 순간 문을 닫고 잠금
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Door")
	bool bLockDoorsOnPickup = false;

	// 켜면 닫히는 애니메이션 · 소리 없이 바로 닫힌 상태로 맞춤 (세이브 불러오기와 같은 방식)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Door")
	bool bCloseDoorsSilently = false;

	// 해결되면 전기 복구 (배전반 퍼즐)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage")
	TObjectPtr<ALCOPuzzleBase> PowerPuzzle;

	// 정전 직후 대사 (DialogueFlow_<ID>.csv). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue")
	FName DialogueID = TEXT("Basement");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue")
	FName DialogueStartNode = TEXT("OUTAGE_POWER_OUT_01");

	// 아이템을 주웠을 때 대사 (퓨즈 등). 대사 파일은 DialogueID
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue")
	TArray<FLCOOutagePickupDialogue> PickupDialogues;

	// 정전 후 대사까지 대기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue", meta = (ClampMin = "0.0", Units = "s"))
	float DialogueDelay = 0.8f;

	// 전기 복구 직후 대사 노드 (DialogueID 파일). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue")
	FName RestoredDialogueStartNode = TEXT("OUTAGE_RESTORED_01");

	// 복구 후 대사까지 대기 (불이 켜지는 걸 먼저 보게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PowerOutage|Dialogue", meta = (ClampMin = "0.0", Units = "s"))
	float RestoredDialogueDelay = 1.f;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> EditorIcon;
#endif

private:
	enum class EPhase : uint8 { Idle, Flickering, Dark, Restored };

	UFUNCTION()
	void HandleItemPickedUp(ALCOFieldItem* FieldItem, AActor* Interactor, FName ItemID, int32 Quantity);

	UFUNCTION()
	void HandlePuzzleSolved(ALCOPuzzleBase* Puzzle);

	UFUNCTION()
	void HandlePickupDialogueItem(ALCOFieldItem* FieldItem, AActor* Interactor, FName ItemID, int32 Quantity);

	void FlickerStep();
	void EnterDark();
	// bAnimate: 깜빡임 + 대사 (불러오기 등으로 맞출 때는 false)
	void RestorePower(bool bAnimate);
	void SyncBasementObjective();
	void RestoreFlickerStep();
	void StartRestoredDialogue();
	void StartOutageDialogue();

	// 대사 순서대로 재생 (다른 대화 중이면 끝날 때까지 기다림)
	void QueueDialogue(FName StartNode);
	void ProcessDialogueQueue();
	void CheckPuzzleAlreadySolved();

	// 현재 단계에 맞춰 모습만 맞춤 (시작 / 불러오기)
	void ApplyPhaseVisuals();

	void LockDoors();
	void UnlockDoors();

	void SetLightsEnabled(bool bEnabled);
	void SetStoppedActorsRunning(bool bRunning);
	void SetLampsOff(bool bOff);
	void CacheLampMaterials();

	bool IsPuzzleSolved() const;

	EPhase Phase = EPhase::Idle;
	int32 FlickerStepIndex = 0;
	int32 RestoreFlickerIndex = 0;

	// 이 이벤트가 잠근 문 (OutageLockedDoors 번호)
	TArray<int32> LockedDoorIndices;

	UPROPERTY(Transient)
	TArray<FLCOOutageLampMaterials> LampMaterials;

	bool bLampsCached = false;
	bool bLampsOff = false;

	FTimerHandle FlickerTimer;
	FTimerHandle DialogueTimer;
	FTimerHandle QueueTimer;
	FTimerHandle RestoredDialogueTimer;

	TArray<FName> PendingDialogueNodes;
};
