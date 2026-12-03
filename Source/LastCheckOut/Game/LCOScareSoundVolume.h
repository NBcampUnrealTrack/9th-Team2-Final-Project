#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/LCOScareTypes.h"
#include "Save/LCOSaveableActor.h"
#include "LCOScareSoundVolume.generated.h"

class UBoxComponent;
class ULCOInteractComponent;
class USoundBase;

// 공포 연출: 지정한 액터(InspectSpot 등)와 상호작용한 뒤, 플레이어가 볼륨에서 나가면(또는 들어오면) 소리 재생
// - 예: 분실물 상자를 조사하고 선반 통로를 빠져나올 때 상자 쪽에서 시계 알람이 울림
// - SoundSourceActor: 소리가 날 위치 (비우면 볼륨 위치). 3D 소리
// - RequiredInteractedActors를 비우면 처음부터 켜져 있음
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 유지
// - PlayerStart를 볼륨 안에 두지 말 것
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOScareSoundVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOScareSoundVolume();

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return bHasTriggered; }

	// ILCOSaveableActor: bIsEnabled = 아직 발생 안 함, bIsOpen = 조건 액터와 상호작용해서 켜짐
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 소리가 난 순간 (BP에서 추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnScareSoundPlayed();

	// 이 액터들 중 하나와 상호작용해야 볼륨이 켜짐 (비우면 처음부터 켜짐)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> RequiredInteractedActors;

	// 체크하면 볼륨에서 나갈 때, 끄면 들어올 때 발동
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	bool bTriggerOnExit = true;

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FLCOScareCondition Condition;

	// 나가거나 들어온 뒤 소리가 나기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 0.3f;

	// 재생할 소리 (시계 알람 등). 비어 있으면 로그만 남김
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Sound")
	TObjectPtr<USoundBase> ScareSound;

	// 소리가 날 위치 (분실물 상자 등). 비우면 볼륨 위치
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare|Sound")
	TObjectPtr<AActor> SoundSourceActor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Sound", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.f;

	// 0보다 크면 이 시간 뒤 소리를 끊음 (알람이 울리다 뚝 끊기게). 0이면 끝까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float CutOffTime = 0.f;

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UBoxComponent> TriggerBox;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	UFUNCTION()
	void HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor);

	void BindRequiredActors(bool bBind);
	void TryTrigger();
	void PlayScareSound();
	void StopScareSound();

	bool bArmed = false;
	bool bHasTriggered = false;

	TWeakObjectPtr<class UAudioComponent> ActiveAudio;
	FTimerHandle SoundTimer;
};
