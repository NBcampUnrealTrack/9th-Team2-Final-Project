#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOMonologueTriggerVolume.generated.h"

class UBoxComponent;
class USoundBase;
class ULCOViewFocusComponent;
class ULCODialogueSubsystem;

// 독백 트리거: 플레이어가 들어오면 주인공 독백을 하단 자막으로 표시 (게임은 멈추지 않음)
// - MonologueKeys: UI.csv 키. 여러 줄이면 순서대로 이어서 표시
// - DialogueID: 대화창 대사 (DialogueFlow_<ID>.csv). 독백 키와 같이 써도 됨
// - OnceStateFlag: 같은 플래그를 쓰는 볼륨끼리 한 번만 (입구가 여러 개인 곳에 각각 배치)
//   독백이 뜨면 플래그가 켜지므로 다른 연출의 Required State Flags 조건으로도 사용 가능
// - 한 번만 동작하며 맵 이동 / 세이브 시 유지
// - FocusTarget: 지정하면 이동 / 시점을 잠그고 대상 쪽으로 시점을 돌린 뒤(FocusTurnTime) 독백 · 대사 시작
//   대화창 대사가 끝나면 잠금 해제 (대사가 없으면 회전 직후 해제)
UCLASS()
class LASTCHECKOUT_API ALCOMonologueTriggerVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOMonologueTriggerVolume();

	UFUNCTION(BlueprintPure, Category = "LCO|Monologue")
	bool HasPlayed() const { return bHasPlayed; }

	// ILCOSaveableActor: 재생 여부 저장·복원 (bIsEnabled = 아직 안 나옴)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 독백이 뜬 순간 (BP에서 연출 추가용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Monologue")
	void OnMonologuePlayed();

	// 띄울 독백 (UI.csv 키)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	TArray<FName> MonologueKeys;

	// 띄울 대화창 대사 (DialogueFlow_<ID>.csv). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	FName DialogueID;

	// 대화 시작 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	FName DialogueStartNode = TEXT("FIRST_01");

	// 들어온 뒤 독백이 뜨기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 0.5f;

	// 이 플래그가 이미 켜져 있으면 안 나옴, 독백이 뜨면 켬. 비우면 이 볼륨만 한 번
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	FName OnceStateFlag;

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	FLCOScareCondition Condition;

	// 독백과 함께 재생할 소리 (선택)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	TObjectPtr<USoundBase> MonologueSound;

	// 바라볼 대상 (전등 등). 비우면 시점 연출 없음
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Monologue|Focus")
	TObjectPtr<AActor> FocusTarget;

	// 시점이 돌아가는 동안 기다리는 시간. 이 시간이 지나면 독백 · 대사 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Monologue|Focus", meta = (ClampMin = "0.0", Units = "s"))
	float FocusTurnTime = 1.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Monologue")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 회전 속도 / 줌 등 시점 연출 설정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Monologue|Focus")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void PlayMonologue();

	// 독백 · 대사 · 소리 (시점 회전이 있으면 회전 뒤)
	void PlayContent();

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	void ReleaseFocus();

	bool IsOnceFlagSet() const;
	bool IsBoilerLightDialogueReady() const;

	bool bHasPlayed = false;

	FTimerHandle StartTimer;
	FTimerHandle FocusTimer;

	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogue;
};
