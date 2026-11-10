#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOScarePhone.generated.h"

class UBoxComponent;
class UArrowComponent;
class UAudioComponent;
class USoundBase;

// 공포 연출 전용 전화기 (빈 객실의 전화 등). 저장 / 통화 메뉴가 있는 LCOPhone과 별개
// 1) Condition(예: 객실 증거 획득)을 만족한 상태로 TriggerBox 안에서 ExitArrow 방향(출구)을 바라보면 전화벨
// 2) 울리는 동안 상호작용하면 벨이 멈추고 끊기는 소리 (울릴 때만 상호작용 가능)
// - BP 자식에서 전화기 메시 + LCOInteractComponent를 추가해서 사용 (전달 대상 비워두면 이 액터)
// - TriggerBox는 객실 문 안쪽 앞으로 옮기고, ExitArrow(빨간 화살표)가 문 쪽을 향하게 회전
// - RingSound는 반복 설정이 없어도 울리는 동안 자동으로 다시 재생
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 유지
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOScarePhone : public AActor, public ILCOInteractionReceiver, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOScarePhone();

	virtual void Tick(float DeltaSeconds) override;

	// ILCOInteractionReceiver: 울리는 중이면 받기 (벨 멈춤 + 끊기는 소리)
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;

	// 울리지 않을 때는 잠금 (상호작용 문구도 안 뜸)
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 조건 / 방향 검사 없이 바로 울리기 (테스트 / 다른 연출에서 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|Scare")
	void StartRinging();

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool IsRinging() const { return Phase == EPhonePhase::Ringing; }

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return Phase != EPhonePhase::Waiting; }

	// ILCOSaveableActor: 발생 여부 저장·복원 (bIsEnabled = 아직 발생 안 함)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// BP 연출 이벤트

	// 벨이 울리기 시작할 때
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnRingStarted();

	// 전화를 받았을 때 (끊기는 소리 다음. 독백 등 추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnAnswered();

	// 받지 않아 벨이 멈췄을 때 (MaxRingTime 사용 시)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnRingTimedOut();

	// 발동 조건 (예: Required Notebook Entries에 객실 증거 ID)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FLCOScareCondition Condition;

	// 출구(화살표 방향)를 봤다고 판단하는 각도 (화살표 기준 좌우 몇 도 안쪽)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float ExitLookAngle = 35.f;

	// 출구를 본 뒤 벨이 울리기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float RingStartDelay = 0.3f;

	// 받지 않으면 이 시간 후 벨이 멈춤 (0 = 받을 때까지 계속)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float MaxRingTime = 0.f;

	// 벨 소리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USoundBase> RingSound;

	// 받았을 때 끊기는 소리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USoundBase> HangUpSound;

	// 울릴 때 상호작용 문구 (비우면 LCOInteractComponent의 Interact Prompt)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FText AnswerPrompt;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USceneComponent> Root;

	// 출구 앞 감지 볼륨 (문 안쪽 앞으로 옮겨서 사용)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 출구 방향 표시 (에디터 전용)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UArrowComponent> ExitArrow;

	// 벨 소리 재생 위치 (전화기 위치)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UAudioComponent> RingAudio;

private:
	enum class EPhonePhase : uint8
	{
		Waiting,
		Ringing,
		Done
	};

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 벨 소리가 끝나면 울리는 동안 다시 재생
	UFUNCTION()
	void HandleRingAudioFinished();

	void HandleRingTimeout();

	// 벨 멈추고 끝난 상태로
	void StopRinging();

	EPhonePhase Phase = EPhonePhase::Waiting;

	bool bPlayerInside = false;
	bool bRingScheduled = false;

	FTimerHandle RingDelayTimer;
	FTimerHandle RingTimeoutTimer;
};
