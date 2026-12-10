#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Misc/DataValidation.h"
#include "Save/LCOSaveableActor.h"
#include "LCONPCGroupTrigger.generated.h"

class UBoxComponent;

UENUM(BlueprintType)
enum class ELCONPCGroupAction : uint8
{
	StartRoutine,	// 대상 NPC를 보이게 하고 루틴을 시작한다. (NPC가 아닌 액터는 보이게만 한다)
	Despawn,		// 대상 NPC를 숨기고 멈춘다. 들고 있는 카트도 같이 숨긴다. (NPC가 아닌 액터는 숨기고 충돌을 끈다)
	SwitchRoutine,	// 대상 NPC의 루틴을 RoutineSetName 세트로 바꾼다. (NPC가 아닌 액터는 무시한다)
};

// 플레이어가 영역에 들어오면 지정한 NPC들을 시작시키거나 사라지게 하는 트리거.
// 예: 로비 쪽 트리거는 복도 NPC를 시작시키고, 계단 쪽 트리거는 그 NPC들을 사라지게 한다.
UCLASS()
class LASTCHECKOUT_API ALCONPCGroupTrigger : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCONPCGroupTrigger();

	// ILCOSaveableActor: 발동 여부 저장·복원 (bIsEnabled = 아직 발동 안 함)
	// 대상 NPC의 보임/숨김은 NPC가 직접 저장하므로 여기서는 다시 실행하지 않는다.
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

#if WITH_EDITOR
	// 에디터에 입력한 값 검증: 대상 목록이 비었는지, 비어 있는 칸, SwitchRoutine의 세트 이름이 대상 NPC에 있는지
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trigger")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 플레이어가 들어왔을 때 할 일
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	ELCONPCGroupAction Action = ELCONPCGroupAction::StartRoutine;

	// 대상 액터. NPC뿐 아니라 카트 같은 소품도 넣을 수 있다. 레벨에 배치한 인스턴스에서 지정한다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Trigger")
	TArray<TObjectPtr<AActor>> Targets;

	// Action이 SwitchRoutine일 때 대상 NPC가 바꿀 루틴 세트 이름. NPC 인스턴스의 RoutineSets에 같은 이름이 있어야 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	FName RoutineSetName;

	// 켜면 한 번만 동작한다. 끄면 들어올 때마다 동작한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	bool bOnce = true;

	// 겹침과 발동을 화면에 표시한다. 테스트할 때만 켠다. (패키징용으로 기본은 끔)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trigger|Debug")
	bool bDebugLog = false;

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:
	void Execute();

	bool bTriggered = false;
};
