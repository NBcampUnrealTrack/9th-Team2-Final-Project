#pragma once

#include "CoreMinimal.h"
#include "NPC/LCONPCBase.h"
#include "LCOCaretaker.generated.h"

class ATargetPoint;
class ALCOOpenableBase;
class UAnimInstance;
class UAnimSequenceBase;
class USkeletalMeshComponent;

// 관리인 (추격자). AI 로직은 AIController/BehaviorTree에서 담당한다.
UCLASS()
class LASTCHECKOUT_API ALCOCaretaker : public ALCONPCBase
{
	GENERATED_BODY()

public:
	ALCOCaretaker();

	// 다음 순찰 지점의 위치를 OutLocation에 담고 인덱스를 넘긴다. 지점이 없으면 false
	bool GetNextPatrolLocation(FVector& OutLocation);

	// 문 앞에서 멈춰 문을 연다. (문 구간 LCODoorBendZone에 들어갈 때와 자동 문 감지가 호출한다)
	// 잠긴 문은 발로 차서 열고, 잠기지 않은 문은 짧게 멈췄다가 그냥 연다.
	// 이미 열려 있는 문이거나 이미 문을 여는 중이면 무시한다. 차는 모션이 없으면 차지 않고 바로 연다.
	UFUNCTION(BlueprintCallable, Category = "Caretaker|Door")
	void KickOpenDoor(ALCOOpenableBase* Door);

	UFUNCTION(BlueprintPure, Category = "Caretaker|Door")
	bool IsKickingDoor() const { return bKickingDoor; }

	// 문을 차는 모션에서 발이 문에 닿는 순간 애님 노티파이가 호출한다. 문을 연다. (차는 중이 아니면 무시)
	void NotifyKickImpact();

	// (사용 중단) 예전의 허리를 숙이고 문을 지나가던 방식. 문 구간이 더 이상 호출하지 않는다.
	// 블루프린트에서 호출하는 곳이 남아 있을 수 있어 함수는 남겨 둔다.
	UFUNCTION(BlueprintCallable, Category = "Caretaker|Door")
	void EnterDoorBendZone();

	UFUNCTION(BlueprintCallable, Category = "Caretaker|Door")
	void ExitDoorBendZone();

	// 허리를 숙인 정도 0~1. 애님 BP가 읽어서 척추를 숙이는 데 쓴다.
	UPROPERTY(BlueprintReadOnly, Category = "Caretaker|Door")
	float DoorBendAlpha = 0.f;

	// 대화할 때 눈높이를 맞추려고 상체를 숙인 정도 0~1. 문 통과와 자세가 달라서 따로 둔다. 애님 BP가 읽는다.
	UPROPERTY(BlueprintReadOnly, Category = "Caretaker|Conversation")
	float ConversationBendAlpha = 0.f;

	// 추격 디버그 표시를 켜 있는지. 컨트롤러가 읽는다.
	bool IsChaseDebugEnabled() const { return bDrawChaseDebug; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// 시야 범위, 잡기 거리, 추격 대상 선, 상태 글자를 화면에 그린다. (테스트용)
	// 레벨에 놓은 관리인의 Details에서 켜고 끌 수 있다. AI 컨트롤러의 bDrawDebug와 둘 중 하나만 켜져도 그린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Caretaker|Debug")
	bool bDrawChaseDebug = false;

	// 대화할 때 숙이고 펴는 속도(초당 alpha 변화량). 천천히 숙이는 것이 자연스럽다.
	UPROPERTY(EditAnywhere, Category = "Caretaker|Conversation", meta = (ClampMin = "0.1"))
	float ConversationBendBlendSpeed = 1.5f;

	UFUNCTION()
	void HandleConversationStarted(AActor* Partner);

	UFUNCTION()
	void HandleConversationEnded();

	// 허리를 숙이고 펴는 속도(초당 alpha 변화량). 클수록 빨리 숙인다.
	UPROPERTY(EditAnywhere, Category = "Caretaker|Door", meta = (ClampMin = "0.1"))
	float DoorBendBlendSpeed = 3.f;

	// 문을 통과하는 동안 이동 속도 배율. 느려져서 플레이어와 거리가 벌어진다.
	UPROPERTY(EditAnywhere, Category = "Caretaker|Door", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float DoorBendSpeedScale = 0.6f;

	// 순찰 지점 (맵에 배치한 인스턴스에서 TargetPoint를 순서대로 지정)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Patrol")
	TArray<TObjectPtr<ATargetPoint>> PatrolPoints;

	// 문을 찰 때 재생할 모션. 관리인 스켈레톤으로 리타게팅한 것을 지정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick")
	TObjectPtr<UAnimSequenceBase> KickAnim;

	// 모션을 재생할 애님 블루프린트 슬롯 이름
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick")
	FName KickSlotName = TEXT("DefaultSlot");

	// 모션에서 재생을 시작할 시간(초). 앞부분에 준비 동작이 길면 건너뛴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick", meta = (ClampMin = "0.0", Units = "s"))
	float KickStartTime = 0.f;

	// 재생을 시작한 뒤 문이 열릴 때까지의 시간(초). 발이 문에 닿는 순간에 맞춘다.
	// 0보다 작으면(-1) 모션이 끝난 뒤에 연다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick", meta = (ClampMin = "-1.0", Units = "s"))
	float KickImpactDelay = -1.f;

	// 차는 동작을 재생하는 길이(초). 0이면 모션 끝까지 재생한다. 이 시간이 지나야 다시 움직인다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick", meta = (ClampMin = "0.0", Units = "s"))
	float KickDuration = 0.f;

	// 잠긴 문도 차서 연다. (끄면 잠긴 문은 열지 못한다)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caretaker|Door|Kick")
	bool bKickOpensLockedDoor = true;

	// 문 자동 감지와 문의 사용법(NPCUsages)은 ALCONPCBase의 NPC|Door 설정을 쓴다.
	// 관리인은 잠긴 문을 차서 열고(DefaultLockedDoorAction = Kick), 잠기지 않은 문은 공통 로직으로 열며, 연 문은 닫지 않는다(bAutoCloseDoorsBehind를 끈다).
	virtual void OpenLockedDoorByForce(ALCOOpenableBase* Door) override;

private:
	// 문 차는 모션(KickAnim)의 스켈레톤과 맞는 메시 컴포넌트를 찾는다.
	// 관리인은 기본 메시(GetMesh)가 아니라 별도의 Body 컴포넌트가 실제 몸이므로 모든 메시 컴포넌트를 살펴본다.
	USkeletalMeshComponent* FindKickMeshComponent() const;

	// 차는 동안 Body의 루트 모션을 캡슐에 반영한다. (캐릭터 무브먼트는 GetMesh의 루트 모션만 가져가기 때문)
	void ApplyKickRootMotion();

	// 발이 문에 닿는 순간 문을 연다.
	void ApplyKickImpact();

	// 차는 동작을 끝내고 다시 움직이게 한다.
	void FinishKick();

	int32 PatrolIndex = 0;
	int32 DoorBendZoneCount = 0;

	bool bKickingDoor = false;
	TWeakObjectPtr<ALCOOpenableBase> KickedDoor;
	TWeakObjectPtr<UAnimInstance> KickAnimInstance;
	TWeakObjectPtr<USkeletalMeshComponent> KickMeshComponent;
	FTimerHandle KickImpactTimer;
	FTimerHandle KickEndTimer;
};
