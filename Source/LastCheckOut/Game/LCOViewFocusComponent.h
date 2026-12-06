#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOViewFocusComponent.generated.h"

class APlayerController;
class UCameraComponent;

// 공용 시점 연출: 플레이어 이동 / 시점을 잠그고, 대상 쪽으로 천천히 시점을 돌리거나 살짝 줌인
// - 볼륨 등 연출 액터에 붙여서 StartFocus / StopFocus 호출
// - Duration > 0 이면 그 시간 뒤 자동 해제, 0 이면 StopFocus를 부를 때까지 유지
// - 액터가 사라지면(EndPlay) 자동 해제 (플레이어가 잠긴 채로 남지 않게)
UCLASS(ClassGroup = (LCO), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOViewFocusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOViewFocusComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 연출 시작. Target이 없거나 bTurnToTarget이 꺼져 있으면 회전 없이 잠금 / 줌만
	UFUNCTION(BlueprintCallable, Category = "LCO|ViewFocus")
	void StartFocus(AActor* Target, float Duration);

	// 연출 해제
	UFUNCTION(BlueprintCallable, Category = "LCO|ViewFocus")
	void StopFocus();

	UFUNCTION(BlueprintPure, Category = "LCO|ViewFocus")
	bool IsFocusing() const { return bFocusing; }

	// 연출 중 이동 잠금
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus")
	bool bLockMovement = true;

	// 연출 중 시점(마우스) 잠금
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus")
	bool bLockLook = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus")
	bool bRestrictActions = true;

	// 대상 쪽으로 시점 회전
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus")
	bool bTurnToTarget = true;

	// 회전 속도 (작을수록 천천히)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus", meta = (ClampMin = "0.1", EditCondition = "bTurnToTarget"))
	float TurnSpeed = 3.f;

	// 바라볼 대상 뼈 (캐릭터일 때 머리). 없으면 대상 중심
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus", meta = (EditCondition = "bTurnToTarget"))
	FName FocusBone = TEXT("head");

	// 줄어드는 시야각 (0이면 줌 없음)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus", meta = (ClampMin = "0.0"))
	float ZoomFOV = 0.f;

	// 줌인 속도
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|ViewFocus", meta = (ClampMin = "0.1"))
	float ZoomSpeed = 3.f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<APlayerController> LockedPlayerController;
	FVector GetFocusLocation() const;
	UCameraComponent* GetPlayerCamera(const APlayerController* PlayerController) const;

	TWeakObjectPtr<AActor> FocusTarget;

	bool bFocusing = false;
	bool bMovementLocked = false;
	bool bLookLocked = false;

	// 줌 시작 시 시야각 / 이 컴포넌트가 정한 현재 시야각 (플레이어 쪽 보간에 끌려가지 않게 따로 보관)
	float BaseFOV = 0.f;
	float CurrentFOV = 0.f;

	FTimerHandle DurationTimer;
};
