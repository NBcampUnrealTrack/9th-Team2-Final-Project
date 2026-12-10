#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NPC/LCONPCBase.h"
#include "LCOActivitySpot.generated.h"

class UAnimMontage;
class UArrowComponent;
class UTextRenderComponent;
class ALCOOpenableBase;

// 활동 지점에서 NPC가 순서대로 실행하는 동작의 종류
UENUM(BlueprintType)
enum class ELCOActivityStepType : uint8
{
	MoveToSlot,          // 슬롯 위치로 이동하며 슬롯이 바라보는 방향을 몸을 돌림
	FaceSlotDirection,   // 슬롯이 바라보는 방향으로 몸을 돌림
	PlayMontage,         // 몽타주 재생
	Wait,                // 지정한 시간 대기
	WaitUntilPlayerNear, // 플레이어가 Distance 안으로 들어올 때까지 대기 (앉아 있다가 일어나기 등)
	WaitUntilPlayerFar,  // 플레이어가 Distance 밖으로 벗어날 때까지 대기
	FacePlayer,          // 플레이어를 바라본다. Duration이 0이면 한 번에 돌고, 0보다 크면 그 시간 동안 부드럽게 따라 본다.
	OpenDoor,            // 이 지점에 연결된 문(LinkedDoor)을 연다. Duration초 동안 열리는 연출을 기다린다.
	CloseDoor,           // 이 지점에 연결된 문(LinkedDoor)을 닫는다. Duration초 동안 닫히는 연출을 기다린다.
	GrabProp,            // 이 지점에 연결된 물건(LinkedProp)을 잡는다. NPC 앞에 붙어 함께 움직인다. (카트 밀기 등) Duration초 기다린다.
	ReleaseProp          // 들고 있던 물건을 그 자리에 놓는다. Duration초 기다린다.
};

// 플레이어를 바라볼 때 무엇을 돌릴지
UENUM(BlueprintType)
enum class ELCOFacePlayerMode : uint8
{
	Body,     // 몸 전체를 돌린다. (머리는 몸을 따라간다)
	HeadOnly, // 머리(목)만 돌린다. 몸은 그대로이다. 머리가 돌아가는 각도에는 한계가 있다.
	Mixed     // 머리를 먼저 돌리고, 많이 돌아가야 하면 몸이 따라 돈다. (가장 자연스럽다)
};

// 몽타주를 재생할 NPC 자세 조건
UENUM(BlueprintType)
enum class ELCOStepPostureCondition : uint8
{
	Any      UMETA(DisplayName = "항상"),
	Standing UMETA(DisplayName = "서 있을 때만"),
	Sitting  UMETA(DisplayName = "앉아 있을 때만")
};

USTRUCT(BlueprintType)
struct FLCOActivityStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity")
	ELCOActivityStepType Type = ELCOActivityStepType::Wait;

	// Wait일 때 대기 시간(초), FacePlayer일 때 플레이어를 따라 보는 시간(초, 0이면 한 번에 돈다)
	// OpenDoor / CloseDoor일 때 문이 열리고 닫히는 연출을 기다리는 시간(초)
	// GrabProp / ReleaseProp일 때 잡고 놓는 연출을 기다리는 시간(초)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::Wait || Type == ELCOActivityStepType::FacePlayer || Type == ELCOActivityStepType::OpenDoor || Type == ELCOActivityStepType::CloseDoor || Type == ELCOActivityStepType::GrabProp || Type == ELCOActivityStepType::ReleaseProp"))
	float Duration = 3.f;

	// WaitUntilPlayerNear / WaitUntilPlayerFar일 때 플레이어와의 거리(cm)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::WaitUntilPlayerNear || Type == ELCOActivityStepType::WaitUntilPlayerFar"))
	float Distance = 400.f;

	// WaitUntilPlayerNear / WaitUntilPlayerFar일 때 기다리는 동안 플레이어를 부드럽게 따라 볼지
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::WaitUntilPlayerNear || Type == ELCOActivityStepType::WaitUntilPlayerFar"))
	bool bFacePlayerWhileWaiting = false;

	// FacePlayer / WaitUntilPlayerNear / WaitUntilPlayerFar(따라 보기를 켰을 때)에서 플레이어를 바라보는 방식.
	// 앉아 있는 NPC는 몸을 돌리지 않고 항상 머리만 돌린다. 머리 시선은 다음 MoveToSlot 동작이나 활동이 끝날 때까지 유지된다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::FacePlayer || Type == ELCOActivityStepType::WaitUntilPlayerNear || Type == ELCOActivityStepType::WaitUntilPlayerFar"))
	ELCOFacePlayerMode FacePlayerMode = ELCOFacePlayerMode::Mixed;

	// OpenDoor일 때 문이 잠겨 있으면 먼저 잠금을 푼다. (직원이 열쇠를 가진 것으로 본다)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::OpenDoor"))
	bool bUnlockIfLocked = true;

	// PlayMontage일 때 재생할 몽타주
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::PlayMontage"))
	TObjectPtr<UAnimMontage> Montage;

	// PlayMontage일 때 몽타주가 끝날 때까지 기다릴지
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::PlayMontage"))
	bool bWaitForMontage = true;

	// PlayMontage일 때 몽타주를 반복 재생할지. 켜면 기다리지 않고 바로 다음 동작으로 넘어가며(bWaitForMontage 무시),
	// 활동이 끝나거나 다음 MoveToSlot으로 걸어가기 시작할 때 몽타주가 멈춘다. (닦기처럼 계속하는 동작을 거리 대기와 함께 쓸 때)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::PlayMontage"))
	bool bLoopMontage = false;

	// PlayMontage일 때 NPC 자세 조건. 조건에 맞지 않으면 재생하지 않고 바로 다음 동작으로 넘어간다.
	// 앉기 몽타주는 Standing, 일어서기 몽타주는 Sitting으로 두면, 활동이 반복될 때 이미 앉아 있는데 다시 앉는 일이 없다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::PlayMontage"))
	ELCOStepPostureCondition PlayOnlyWhen = ELCOStepPostureCondition::Any;

	// GrabProp일 때 물건이 놓이는 위치. NPC 기준(앞 +X, 오른쪽 +Y)이고, Z는 발바닥 기준 높이(cm)이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::GrabProp"))
	FVector PropOffset = FVector(90.f, 0.f, 0.f);

	// GrabProp일 때 물건이 NPC 정면에서 더 돌아가는 각도(도). 카트 손잡이 방향이 어긋날 때 맞춘다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::GrabProp"))
	float PropYaw = 0.f;

	// GrabProp일 때 물건을 붙일 메시 소켓/본 이름(예: hand_r). 비워 두면 NPC 앞에 붙는다(카트). 지정하면 PropOffset/PropYaw는 그 소켓 기준이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::GrabProp"))
	FName PropSocket = NAME_None;

	// GrabProp일 때 잡는 동안 적용할 상체 동작. 카트는 PushCart, 손에 드는 가방은 CarryBag으로 지정한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Activity",
		meta = (EditCondition = "Type == ELCOActivityStepType::GrabProp"))
	ENPCUpperBodyState GrabState = ENPCUpperBodyState::PushCart;
};

// NPC가 찾아가서 할 일을 하는 지점. 레벨에 배치하고, NPC 인스턴스의 Routine 목록에 순서대로 지정한다.
// 슬롯 위치와 방향은 이 액터의 위치와 회전이며(화살표가 바라보는 방향), 한 번에 한 명만 쓸 수 있다.
UCLASS()
class LASTCHECKOUT_API ALCOActivitySpot : public AActor
{
	GENERATED_BODY()

public:
	ALCOActivitySpot();

	const TArray<FLCOActivityStep>& GetSteps() const { return Steps; }

	// 지점 이름(ActivityName). 비어 있으면 액터 이름을 쓴다. 머리 위 디버그 문구와 에디터 표시에 쓴다.
	FString GetDisplayName() const;

	// NPC가 서야 할 위치와 바라볼 방향
	FVector GetSlotLocation() const { return GetActorLocation(); }
	FRotator GetSlotRotation() const { return GetActorRotation(); }

	// 슬롯 위치에 도착했다고 보는 거리(cm)
	float GetAcceptRadius() const { return AcceptRadius; }

	// 동작이 MoveToSlot뿐인 경유 지점인지. 경유 지점은 도착해도 멈추지 않고 바로 다음 지점으로 이어 걷는다.
	// (예: 카트를 놓은 뒤 카트 오른쪽으로 돌아 나가는 길목)
	bool IsPassThrough() const
	{
		if (Steps.IsEmpty())
		{
			return false;
		}
		for (const FLCOActivityStep& Step : Steps)
		{
			if (Step.Type != ELCOActivityStepType::MoveToSlot)
			{
				return false;
			}
		}
		return true;
	}

	// 세트를 바꾼 뒤 한 번만 실행하는 지점인지
	bool IsVisitOnce() const { return bVisitOnce; }

	// OpenDoor / CloseDoor 동작이 여닫는 문
	ALCOOpenableBase* GetLinkedDoor() const { return LinkedDoor; }

	// GrabProp 동작이 잡는 물건 (벨보이가 미는 카트 등)
	AActor* GetLinkedProp() const { return LinkedProp; }

	// ReleaseProp 동작이 물건을 놓는 자리. 없으면 NPC가 서 있는 앞에 그대로 놓는다.
	AActor* GetPropDropPoint() const { return PropDropPoint; }

	// 슬롯을 예약한다. 이미 다른 NPC가 쓰고 있으면 실패한다.
	bool TryReserve(AActor* User);
	void Release(AActor* User);

#if WITH_EDITOR
	// 에디터에 입력한 동작 값 검증: 비어 있는 몽타주/문/물건, 음수 시간, 0 이하 거리와 도착 반경
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

#if WITH_EDITOR
	// ActivityName을 바꾸면 월드 아웃라이너의 액터 이름도 같이 바꾼다.
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UPROPERTY(VisibleAnywhere, Category = "Activity")
	TObjectPtr<USceneComponent> Root;

	// 지점 이름을 에디터 뷰포트 위에 글자로 보여 준다. (게임 중에는 숨김)
	UPROPERTY(VisibleAnywhere, Category = "Activity")
	TObjectPtr<UTextRenderComponent> NameLabel;

	// 슬롯이 바라보는 방향을 에디터에서 보여 준다.
	UPROPERTY(VisibleAnywhere, Category = "Activity")
	TObjectPtr<UArrowComponent> Arrow;

	// 지점 이름. 레벨에서 지점을 구별하는 데 쓴다. (예: Bellboy_CartPickup) 뷰포트 글자, 월드 아웃라이너 이름, 머리 위 디버그 문구에 표시된다.
	UPROPERTY(EditAnywhere, Category = "Activity")
	FName ActivityName;

	// NPC가 이 지점에서 위에서부터 순서대로 실행하는 동작 목록 
	UPROPERTY(EditAnywhere, Category = "Activity")
	TArray<FLCOActivityStep> Steps;

	UPROPERTY(EditAnywhere, Category = "Activity")
	float AcceptRadius = 40.f;

	// 켜면 루틴 세트를 바꾼 뒤 이 지점을 한 번만 실행하고, 이후 바퀴에서는 건너뛴다. 세트를 다시 바꾸면 처음부터 다시 한 번 실행한다.
	// 예: 지배인실로 들어가는 문 열기(OpenDoor) / 문 닫기(CloseDoor) 지점
	UPROPERTY(EditAnywhere, Category = "Activity")
	bool bVisitOnce = false;

	// OpenDoor / CloseDoor 동작이 여닫는 문. 레벨에 놓은 지점에서 문을 지정한다.
	UPROPERTY(EditInstanceOnly, Category = "Activity")
	TObjectPtr<ALCOOpenableBase> LinkedDoor;

	// GrabProp 동작이 잡는 물건(예: 짐 카트). 레벨에 놓은 지점에서 물건을 지정한다.
	UPROPERTY(EditInstanceOnly, Category = "Activity")
	TObjectPtr<AActor> LinkedProp;

	// ReleaseProp 동작이 물건을 놓는 자리(예: TargetPoint). 길 한쪽이나 벽 옆에 두면 NPC와 플레이어가 물건을 돌아갈 필요가 없다.
	// 위치와 정면 방향(Yaw)을 쓴다. 비워 두면 물건이 NPC 앞에 그대로 놓인다.
	UPROPERTY(EditInstanceOnly, Category = "Activity")
	TObjectPtr<AActor> PropDropPoint;

private:
	TWeakObjectPtr<AActor> Occupant;
};
