#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOChandelierDeathEvent.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UArrowComponent;
class USoundBase;
class USoundAttenuation;
class UCameraShakeBase;
class ULCOViewFocusComponent;

// 샹들리에 낙하 사망 이벤트 (본관 서브홀). 저장 흐름은 사무실 벨보이 / 지하 가스 이벤트와 같음
// 1) 서브홀 입구(CheckpointBox)에 처음 닿으면 SaveCheckpoint (자동 저장 슬롯) + 그 위치를 다시 시작 위치로 기억
// 2) 샹들리에 아래(TriggerBox)에 들어가면 플래그를 켜고 CaptureEndingCheckpointAt(입구 위치) → 엔딩 직전으로 돌아가기용
// 3) 삐걱 소리 + 시점이 샹들리에 쪽으로 고정 → 흔들림 → 카메라 쪽으로 낙하 → 가까워지면 즉시 암전
// 4) 암전 유지 후 GameMode::ShowEndingRoute(Chandelier) → 엔딩 루트 화면 → 돌아가기를 누르면 서브홀 입구에서 시작
// - 플래그가 켜져 있으면 샹들리에는 바닥에 떨어진 채 남고 볼륨은 동작하지 않음 (한 번만 죽음)
// - 액터 위치 = 샹들리에 위치 (루트가 샹들리에 메시). 두 볼륨과 RespawnPoint는 아래로 옮겨서 배치
// - 입구를 거치지 않고 샹들리에 아래로 오면 RespawnPoint 위치에서 다시 시작
// - 샹들리에 조명은 BP에서 메시의 자식으로 붙이면(Movable) 같이 떨어지고, 바닥 상태에서는 꺼짐
UCLASS()
class LASTCHECKOUT_API ALCOChandelierDeathEvent : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOChandelierDeathEvent();

	virtual void Tick(float DeltaSeconds) override;

	// ILCOSaveableActor: bIsEnabled = 아직 발동 안 함
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Chandelier")
	void OnFallStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Chandelier")
	void OnBlackout();

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	FLCOScareCondition Condition;

	// ---------- 연출 시간 ----------

	// 시점이 샹들리에 쪽으로 돌아가는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float FocusTurnTime = 1.2f;

	// 흔들리는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float SwayTime = 0.8f;

	// 흔들림 각도 / 초당 횟수
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.0", Units = "deg"))
	float SwayAngle = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.1"))
	float SwayFrequency = 2.5f;

	// 낙하 가속도 (클수록 빨리 떨어짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "100.0"))
	float FallAcceleration = 2400.f;

	// 낙하 중 회전 속도 (초당 각도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing")
	float FallSpinSpeed = 30.f;

	// 샹들리에와 카메라 사이가 이 거리 안이면 암전
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.0", Units = "cm"))
	float BlackoutDistance = 40.f;

	// 낙하가 이 시간을 넘으면 거리와 상관없이 암전 (안전장치)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.5", Units = "s"))
	float MaxFallTime = 3.f;

	// 암전 유지 시간 (끝나면 엔딩 루트 화면)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float BlackoutHoldTime = 1.5f;

	// ---------- 소리 ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TObjectPtr<USoundBase> CreakSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TObjectPtr<USoundBase> SnapSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TObjectPtr<USoundBase> FallSound;

	// 암전 순간 (2D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TObjectPtr<USoundBase> CrashSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	// 암전 순간 화면 흔들림 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|Sound")
	TSubclassOf<UCameraShakeBase> CrashCameraShake;

	// ---------- 다시 시작 후 ----------

	// 다시 시작했을 때 샹들리에를 바닥에 떨어진 상태로 둘지 (끄면 숨김)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|After")
	bool bLeaveOnFloor = true;

	// 바닥에 놓을 때 기울기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier|After")
	FRotator FloorRotationOffset = FRotator(8.f, 25.f, -12.f);

	// ---------- 컴포넌트 ----------

	// 떨어질 샹들리에 (루트)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	TObjectPtr<UStaticMeshComponent> ChandelierMesh;

	// 서브홀 입구: 처음 닿으면 자동 저장 + 다시 시작 위치 기억
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	TObjectPtr<UBoxComponent> CheckpointBox;

	// 샹들리에 아래: 닿으면 이벤트 시작
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 입구를 거치지 않았을 때의 다시 시작 위치. 화살표 방향 = 바라보는 방향
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	TObjectPtr<USceneComponent> RespawnPoint;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chandelier")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> RespawnArrow;
#endif

private:
	enum class EPhase : uint8
	{
		Idle,
		Focus,
		Sway,
		Fall,
		Blackout,
		Done
	};

	UFUNCTION()
	void HandleCheckpointOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void BeginEvent();
	void BeginSway();
	void BeginFall();
	void Blackout();
	void ShowEnding();

	void CaptureRetryCheckpoint();
	void RemoveVolumes();
	void ApplyFallenState();
	void SetChandelierLightsVisible(bool bVisible) const;
	bool IsDone() const;
	void PlaySoundAtChandelier(USoundBase* Sound) const;
	void TurnViewToChandelier(float DeltaSeconds) const;

	EPhase Phase = EPhase::Idle;
	bool bTriggered = false;
	bool bFallenApplied = false;

	// 시점 회전은 ViewFocus 대신 직접 (액터 전체 중심이 아니라 샹들리에 메시를 보게)
	bool bTurnToChandelier = false;

	// 입구에서 기억한 다시 시작 위치
	bool bHasEntryTransform = false;
	FVector EntryLocation = FVector::ZeroVector;
	FRotator EntryRotation = FRotator::ZeroRotator;

	float PhaseElapsed = 0.f;
	float FallSpeed = 0.f;
	FRotator StartRotation = FRotator::ZeroRotator;

	FTimerHandle PhaseTimer;
};
