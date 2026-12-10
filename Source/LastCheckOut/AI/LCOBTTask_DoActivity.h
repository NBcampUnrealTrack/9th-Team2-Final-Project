#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Navigation/PathFollowingComponent.h"
#include "AI/Activity/LCOActivitySpot.h"
#include "LCOBTTask_DoActivity.generated.h"

class AAIController;
class ALCOActivitySpot;
class ALCONPCBase;

// NPC의 루틴 목록에서 다음 활동 지점을 골라 찾아가고, 지점의 동작 목록을 위에서부터 한 줄씩 실행한다.
// 끝나면 지점 예약을 풀고 성공을 반환한다. 대화 중에는 대화가 끝날 때까지 다음 동작으로 넘어가지 않는다.
// BT에서는 이 태스크 하나를 Sequence/Root 아래에 두면 루틴이 반복된다.
UCLASS()
class LASTCHECKOUT_API ULCOBTTask_DoActivity : public UBTTaskNode
{
	GENERATED_BODY()

#pragma region 태스크 진입과 종료
public:
	ULCOBTTask_DoActivity();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual FString GetStaticDescription() const override;

protected:
	// 루틴이 비었거나 지점이 사용 중이거나 이동에 실패했을 때, 이 시간(초) 뒤에 다음 시도를 한다.
	UPROPERTY(EditAnywhere, Category = "Activity")
	float RetryDelay = 2.f;

private:
	// 태스크를 Delay초 뒤에 성공으로 끝낸다. (바로 끝내면 BT가 매 프레임 반복하는 것을 막는다)
	void FinishAfter(float Delay);
	void FinishActivity();
	void Cleanup();

	// 경유 지점(동작이 MoveToSlot뿐인 지점)에 도착했을 때, 태스크를 끝내지 않고 같은 태스크 안에서 다음 지점으로 이어 걷는다.
	// 태스크가 끝났다 다시 시작하는 몇 프레임 동안 NPC가 감속하며 멈칫하는 것을 막는다.
	void ContinueToNextSpot();

	TWeakObjectPtr<UBehaviorTreeComponent> CachedOwnerComp;
	TWeakObjectPtr<AAIController> CachedAI;
	TWeakObjectPtr<ALCONPCBase> CachedNPC;
	TWeakObjectPtr<ALCOActivitySpot> CachedSpot;
#pragma endregion

#pragma region 동작 실행
private:
	UFUNCTION()
	void OnMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	// 다음 동작을 Delay초 뒤에 실행한다. 대화 중이면 끝날 때까지 미룬다.
	void ScheduleNextStep(float Delay);
	void RunNextStep();

	int32 StepIndex = -1;
	FTimerHandle StepTimer;

	// 같은 동작을 다시 확인하는 중이면 true (대기 동작의 반복 확인에서 따라 보기 타이머를 끊지 않기 위함)
	bool bRepeatingStep = false;

	// PlayMontage(반복)로 재생 중인 몽타주. 활동이 끝나거나 걸어가기 시작할 때 멈춘다.
	TWeakObjectPtr<UAnimMontage> LoopingMontage;

	// 반복 재생 중인 몽타주를 멈춘다.
	void StopLoopingMontage();
#pragma endregion

#pragma region 플레이어 바라보기와 회전
protected:
	// FacePlayer 동작에서 플레이어 쪽으로 몸을 돌리는 속도
	UPROPERTY(EditAnywhere, Category = "Activity")
	float FacePlayerInterpSpeed = 8.f;

	// Mixed 방식에서 플레이어가 몸 정면에서 이 각도(도) 안에 있으면 머리만 돌리고, 넘으면 넘은 만큼 몸이 따라 돈다.
	// 머리가 돌아갈 수 있는 최대 각도(NPC의 MaxHeadYaw, 기본 90)보다 작게 둔다.
	UPROPERTY(EditAnywhere, Category = "Activity", meta = (ClampMin = "0.0", ClampMax = "90.0", EditCondition = "bMixedTurnsBody"))
	float MixedBodyTurnAngle = 45.f;

	// 끄면 Mixed도 몸은 돌리지 않고 머리만 돌린다. (머리 한계를 넘어가면 머리가 정면으로 돌아온다)
	// 켜면 MixedBodyTurnAngle을 넘었을 때 몸이 따라 돈다.
	UPROPERTY(EditAnywhere, Category = "Activity")
	bool bMixedTurnsBody = false;

	// Mixed 방식에서 각도를 넘었을 때 재생할 제자리 90도 회전 몽타주. 루트 모션으로 몸이 돌고, 비워 두면 예전처럼 몸을 부드럽게 돌린다.
	UPROPERTY(EditAnywhere, Category = "Activity|Turn")
	TObjectPtr<UAnimMontage> TurnLeftMontage;

	UPROPERTY(EditAnywhere, Category = "Activity|Turn")
	TObjectPtr<UAnimMontage> TurnRightMontage;

	// 회전 몽타주 재생 속도
	UPROPERTY(EditAnywhere, Category = "Activity|Turn", meta = (ClampMin = "0.1"))
	float TurnMontagePlayRate = 1.f;

private:
	// 실제로 쓸 바라보기 방식. 앉아 있으면 머리만, Mixed인데 몸 회전을 꺼 두었으면 머리만.
	ELCOFacePlayerMode ResolveFaceMode(const ALCONPCBase* NPC, ELCOFacePlayerMode Mode) const;

	// 플레이어 따라 보기를 시작한다. 방식에 따라 머리 시선을 켜고, 몸을 돌려야 하면 타이머를 켠다.
	// 앉아 있는 NPC는 방식과 상관없이 머리만 돌린다.
	void StartFollowingPlayer(ALCONPCBase* NPC, const APawn* PlayerPawn, ELCOFacePlayerMode Mode);

	// FacePlayer 동작 중 0.03초마다 플레이어 쪽으로 몸을 돌린다. (Mixed는 많이 돌아가야 할 때만)
	void UpdateFacePlayer();

	ELCOFacePlayerMode ActiveFaceMode = ELCOFacePlayerMode::Body;

	// Mixed에서 회전 몽타주로 몸이 돌고 있는 중이면 true
	bool bMixedBodyTurning = false;

	// 재생 중인 회전 몽타주 (끝났는지 확인용)
	TWeakObjectPtr<UAnimMontage> ActiveTurnMontage;

	// FaceSlotDirection 동작 중 0.03초마다 슬롯 방향으로 부드럽게 돌고, 맞춰지면 다음 동작으로 넘어간다.
	void UpdateFaceSlot();

	FTimerHandle FaceTimer;
#pragma endregion
};
