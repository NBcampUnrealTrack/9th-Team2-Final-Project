#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOOpenableBase.h"
#include "LCODoor.generated.h"

class ALCOLevelTransitionTrigger;

// 상호작용으로 열고 닫는 문
// 열기 / 잠금 / 열쇠 로직은 ALCOOpenableBase에서 처리하고, 메시와 열림 연출은 BP 자식에서 구현한다
// TransitionOnOpen에 맵 이동 트리거를 지정하면 문을 열 때 그 트리거로 맵 이동 (예: 야외맵 → 호텔 정문)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCODoor : public ALCOOpenableBase
{
	GENERATED_BODY()

public:
	// 이동 대기 중에는 상호작용 막기 (열자마자 다시 닫는 것 방지)
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 맵 이동용 문은 열림 상태를 저장하지 않음 (돌아왔을 때 닫힌 문으로 시작)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 맵 이동 트리거가 지정돼 있으면 열기 + 이동, 아니면 기본 열기 / 닫기
	virtual void HandleUnlockedInteraction(AActor* Interactor) override;

	// 문을 열면 이동할 맵 이동 트리거 (레벨에 배치된 ALCOLevelTransitionTrigger 지정)
	// 트리거의 bTravelOnOverlap을 끄면 볼륨으로는 이동하지 않고 이 문으로만 이동
	// 트리거가 꺼져 있으면(bTriggerEnabled = false) 평범한 문처럼 열고 닫힘
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Openable|Travel")
	TObjectPtr<ALCOLevelTransitionTrigger> TransitionOnOpen;

	// 같이 열릴 반대쪽 문 (양문: Main_L에 지정하면 Main_R도 같이 열림). 반대쪽 문에도 서로 지정해두면 어느 쪽을 열어도 같이 열림
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Openable|Travel")
	TObjectPtr<ALCODoor> PairedDoor;

	// 문이 열리기 시작하고 맵 이동까지 기다리는 시간 (열림 애니메이션이 살짝 보이도록)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Openable|Travel", meta = (ClampMin = "0.0", Units = "s"))
	float TravelDelay = 0.5f;

	// 문이 열리는 동안(TravelDelay) 화면을 검게 페이드아웃 + 이동 입력 잠금 (문 너머 빈 공간이 보이지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Openable|Travel")
	bool bFadeOutOnTravel = true;

private:
	// TravelDelay 후 실제 맵 이동
	void StartTravel();

	// 페이드아웃 + 이동 입력 잠금 / 이동 실패 시 되돌리기
	void BeginTravelFade(AActor* Traveler);
	void CancelTravelFade();

	FTimerHandle TravelTimerHandle;

	TWeakObjectPtr<AActor> PendingTraveler;

	// 열기 후 이동 대기 중
	bool bTravelPending = false;
};
