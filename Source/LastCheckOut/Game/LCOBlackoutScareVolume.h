#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOBlackoutScareVolume.generated.h"

class UBoxComponent;

// 공포 연출: 암전 + 조명 아래 서 있는 인물 (벨보이 등)
// 1) 플레이어가 볼륨에 들어오면 LightsToTurnOff가 꺼지고 LightsToTurnOn이 켜지며 ApparitionActors가 나타남
//    (ApparitionLights = 인물을 비추는 조명은 켜진 채로 남음)
// 2) ApproachTarget에 ApproachDistance 안으로 다가가면 ApparitionLights / LightsToTurnOn도 꺼져 완전 암전 + 인물 사라짐
// 3) RestoreDelay 후 조명이 원래대로 돌아옴 (인물은 없음)
// - ApparitionActors는 시작할 때 자동으로 숨김, LightsToTurnOn은 시작할 때 자동으로 끔
// - 조명 Mobility는 Movable 또는 Stationary (Static 조명은 꺼지지 않음)
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 LCOWorldStateSubsystem이 저장·복원
// - PlayerStart를 볼륨 안에 두지 말 것 (시작하자마자 발생함)
UCLASS()
class LASTCHECKOUT_API ALCOBlackoutScareVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOBlackoutScareVolume();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return bHasTriggered; }

	// ILCOSaveableActor: 발생 여부 저장·복원 (bIsEnabled = 아직 발생 안 함)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// BP 연출 이벤트 (사운드 등)

	// 암전된 순간 (전기 끊기는 소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnBlackoutStarted();

	// 인물에게 다가가 완전히 암전된 순간 (탁 꺼지는 소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnApproached();

	// 조명이 돌아온 순간
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnRestored();

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FLCOScareCondition Condition;

	// 암전 때 끌 조명 액터 (앞쪽에 남길 조명은 넣지 않음)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> LightsToTurnOff;

	// 인물을 비추는 조명 (원래 켜져 있던 앞쪽 조명). 암전 중에도 켜져 있다가 다가가면 꺼짐
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> ApparitionLights;

	// 암전 때만 켤 조명 액터 (원래 꺼져 있던 스포트라이트 등, 선택). 다가가면 꺼짐
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> LightsToTurnOn;

	// 암전 때만 보일 액터 (벨보이 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> ApparitionActors;

	// 다가가면 발동할 대상. 비우면 ApparitionActors의 첫 번째
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<AActor> ApproachTarget;

	// 이 거리 안으로 다가가면 발동 (위아래 무시)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "50.0", Units = "cm"))
	float ApproachDistance = 250.f;

	// 완전 암전 후 원상복귀까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float RestoreDelay = 1.f;

	// 다가가지 않아도 이 시간이 지나면 원상복귀 (0 = 다가갈 때까지 유지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float MaxBlackoutTime = 0.f;

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UBoxComponent> TriggerBox;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void StartBlackout();
	void StartApproach();
	void Restore();

	AActor* GetApproachTarget() const;

	// 조명 액터 안의 모든 조명 컴포넌트 켜기 / 끄기
	static void SetLightsEnabled(const TArray<TObjectPtr<AActor>>& LightActors, bool bEnabled);

	enum class EBlackoutPhase : uint8
	{
		Idle,
		Dark,
		Approached,
		Done
	};

	EBlackoutPhase Phase = EBlackoutPhase::Idle;

	bool bHasTriggered = false;

	FTimerHandle RestoreTimer;
	FTimerHandle MaxBlackoutTimer;
};
