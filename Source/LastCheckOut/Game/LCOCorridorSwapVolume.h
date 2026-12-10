#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "LCOCorridorSwapVolume.generated.h"

class APlayerController;

class UBoxComponent;
class UArrowComponent;

// 복도 기믹: 뒤돌아볼 때마다 복도와 막다른 길이 뒤바뀌는 연출
// 1) 플레이어가 볼륨 안에서 막다른 길(화살표 방향)을 바라봄
// 2) 고개를 돌리는 중 앞·뒤 어느 쪽도 화면에 안 보이는 순간
//    -> 앞의 막다른 벽(ActorsToHide)은 사라지고, 걸어온 복도에 벽(ActorsToShow)이 생김
// 3) 뒤를 보면 걸어온 길이 막혀 있고, 다시 돌아보면 막다른 길이 복도로 열려 있음
// - 맵에 배치 후 화살표(빨간색)가 막다른 길 쪽을 향하게 회전
// - 한 번만 동작하며, 바뀐 상태는 맵 이동 / 세이브 시 유지
// - SwapSeenTarget / SeenDialogueID: 바뀐 뒤 대상(벨보이 등)이 화면에 들어오면 대화창으로 대사 (독백 등). 한 번만
// - 대상을 본 순간부터 대화가 끝날 때까지 이동 / 시점 잠금 + 대상 쪽으로 시점 고정 (살짝 줌인)
// - 바뀐 뒤부터 대사가 끝날 때까지 대상과의 상호작용(F)을 막음 (독백이 씹히지 않게)
UCLASS()
class LASTCHECKOUT_API ALCOCorridorSwapVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOCorridorSwapVolume();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|CorridorSwap")
	bool HasSwapped() const { return bHasSwapped; }

	// ILCOSaveableActor: 바뀌었는지 저장·복원 (bIsEnabled = 아직 안 바뀜)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 바뀌는 순간 호출 (BP에서 사운드 등 연출 추가용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CorridorSwap")
	void OnCorridorSwapped();

	// 바뀐 뒤 SwapSeenTarget(없으면 걸어온 방향)을 본 순간 (BP에서 사운드 등 연출 추가용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CorridorSwap")
	void OnSwapTargetSeen();

	// 바뀔 때 사라질 액터 (앞의 막다른 벽)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	TArray<TObjectPtr<AActor>> ActorsToHide;

	// 바뀔 때 나타날 액터 (걸어온 복도를 막는 벽). 시작할 때 자동으로 숨김
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	TArray<TObjectPtr<AActor>> ActorsToShow;

	// 막다른 길을 "봤다"고 판단하는 각도 (화살표 방향 기준 좌우 몇 도 안쪽을 바라봐야 하는지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (ClampMin = "5.0", ClampMax = "60.0"))
	float DeadEndLookAngle = 30.f;

	// 화면 시야(FOV) 절반에 더하는 여유 각도. 클수록 더 확실히 안 보일 때 바뀜
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float ViewMargin = 15.f;

	// 바뀐 뒤 플레이어가 봐야 하는 대상 (벨보이 등). 비우면 걸어온 방향을 바라볼 때
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	TObjectPtr<AActor> SwapSeenTarget;

	// 대상을 봤을 때 띄울 대화 ID (DialogueFlow_<ID>.csv). 비우면 대화 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	FName SeenDialogueID;

	// 대화 시작 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	FName SeenDialogueStartNode = TEXT("FIRST_01");

	// 대상을 본 뒤 대화창이 뜨기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (ClampMin = "0.0", Units = "s"))
	float SeenDialogueDelay = 0.5f;

	// 대화(SeenDialogueID)가 없을 때 시점 고정을 유지하는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (ClampMin = "0.0", Units = "s"))
	float SeenFocusDuration = 2.f;

	// 대상을 본 순간부터 대화가 끝날 때까지 이동 / 시점 입력 잠금
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	bool bLockPlayerOnSeen = true;

	// 잠긴 동안 시점을 대상 쪽으로 돌리고 살짝 줌인
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (EditCondition = "bLockPlayerOnSeen"))
	bool bTurnToSeenTarget = true;

	// 대상 쪽으로 돌아가는 속도 (작을수록 천천히)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (EditCondition = "bTurnToSeenTarget", ClampMin = "0.1"))
	float SeenTurnSpeed = 4.f;

	// 줄어드는 시야각 (0이면 줌 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (EditCondition = "bTurnToSeenTarget", ClampMin = "0.0"))
	float SeenZoomFOV = 15.f;

	// 줌인 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (EditCondition = "bTurnToSeenTarget", ClampMin = "0.1"))
	float SeenZoomSpeed = 3.f;

	// 바라볼 대상 뼈 (머리). 없으면 대상 중심
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap", meta = (EditCondition = "bTurnToSeenTarget"))
	FName SeenFocusBone = TEXT("head");

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 막다른 길 방향 표시 (에디터 전용)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|CorridorSwap")
	TObjectPtr<UArrowComponent> DeadEndArrow;

private:
	TWeakObjectPtr<APlayerController> LockedPlayerController;
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 카메라 방향과 화살표 방향 사이 각도 (좌우만, 0 = 막다른 길 정면 / 180 = 걸어온 방향)
	bool GetCameraYawAngle(float& OutAngle, float& OutHalfFOV) const;

	// 앞 벽 숨기기 + 뒤 벽 보이기
	void ApplySwappedState();

	static void SetActorsVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible);

	// 바뀐 뒤 대상을 봤는지 확인
	bool IsSwapTargetInView(float CameraAngle, float HalfFOV) const;

	void StartSeenDialogue();

	// 바뀐 뒤 대상을 볼 때까지 대기 중
	bool bWaitingForSeen = false;

	FTimerHandle SeenDialogueTimer;

	// 대상과의 상호작용 막기 / 되돌리기
	void SetSeenTargetInteractionBlocked(bool bBlocked);

	void LockPlayerForSeen();
	void UnlockPlayerForSeen();

	UFUNCTION()
	void HandleSeenDialogueFinished(FName DialogueID, bool bCompletedNormally);

	bool bPlayerLocked = false;

	// 잠긴 동안 시점을 대상 쪽으로 회전 + 줌인 (매 틱)
	void UpdateSeenFocus(float DeltaSeconds);

	// 줌 시작 시 시야각 (여기서 SeenZoomFOV만큼 줄임)
	float SeenBaseFOV = 0.f;

	// 이 볼륨이 정한 현재 시야각 (플레이어 쪽 보간에 끌려가지 않게 따로 보관)
	float SeenCurrentFOV = 0.f;

	// 막기 전에 켜져 있던 상호작용 컴포넌트 (되돌릴 때 이것만 다시 켬)
	UPROPERTY(Transient)
	TArray<TObjectPtr<class ULCOInteractComponent>> BlockedInteractComponents;

	bool bPlayerInside = false;
	bool bHasSeenDeadEnd = false;
	bool bHasSwapped = false;
};
