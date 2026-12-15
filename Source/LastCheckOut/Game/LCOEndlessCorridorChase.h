#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOEndlessCorridorChase.generated.h"

class UBoxComponent;
class UAudioComponent;
class UPrimitiveComponent;
class ULightComponent;
class ACharacter;
class USoundBase;
class USoundAttenuation;
class UCameraShakeBase;
class ALCOScareDoor;
class ULCOViewFocusComponent;

// 무한 직선 복도 벨보이 추격
// - 같은 모양의 복도 모듈을 SegmentLength 간격으로 이어 붙여 두고, 플레이어가 LoopTriggerX(액터 로컬 X)를 넘으면
//   플레이어 / Chaser / 떨어진 액자를 -SegmentLength만큼 순간이동 (카메라 컷 처리) → 끝없이 이어지는 복도처럼 보임
// - 루프 단계별 연출
//   0) StartTriggerBox 진입: 플레이어 뒤 ChaserSpawnBackOffset 위치에 Chaser 등장 + 추격 BGM / 발소리
//   1) 천장 조명이 같은 박자로 불규칙하게 깜빡임
//   2) 플레이어 앞쪽 액자가 차례로 떨어짐 (물리, Pawn 충돌 무시)
//   3) 천장 조명 꺼짐 → 붉은 비상등 + 문들이 차례로 쾅 (ScareDoor)
//   4) RequiredLoops를 채운 뒤 LoopTriggerX를 넘으면 순간이동 없이 막힌 벽이 사라지고 엘리베이터 등장 (딩 → 문 열림)
// - EscapeTriggerBox(엘리베이터 안) 진입 시 탈출: 추격 종료 + 문 닫힘
//   → Chaser는 사라지지 않고 엘리베이터 앞(ChaserWaitLocation)까지 걸어가 멈춘 뒤 플레이어를 계속 바라봄
// - Chaser와 2D 거리가 CatchDistance 이하면 잡힘: 암전 → 처음 상태로 되돌리고 PlayerStartLocation에서 다시 시작
// - 위치 값(LoopTriggerX, PlayerStartLocation)은 이 액터 기준 로컬 좌표. 복도는 액터의 +X 방향으로 이어지게 배치
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOEndlessCorridorChase : public AActor
{
	GENERATED_BODY()

public:
	ALCOEndlessCorridorChase();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|EndlessCorridor")
	int32 GetLoopCount() const { return LoopCount; }

	UFUNCTION(BlueprintPure, Category = "LCO|EndlessCorridor")
	bool IsChasing() const { return Phase == EPhase::Chasing || Phase == EPhase::Escaping; }

	UFUNCTION(BlueprintPure, Category = "LCO|EndlessCorridor")
	bool IsCleared() const { return Phase == EPhase::Cleared; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 컴포넌트 ----------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor")
	TObjectPtr<USceneComponent> RootScene;

	// 추격 시작 볼륨 (PlayerStartLocation보다 앞쪽에 두기)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor")
	TObjectPtr<UBoxComponent> StartTriggerBox;

	// 엘리베이터 안 탈출 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor")
	TObjectPtr<UBoxComponent> EscapeTriggerBox;

	// 잡혔을 때 Chaser 쪽으로 시점 고정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

	// ---------- 루프 ----------

	// 복도 모듈 한 칸 길이 (실제 메시 길이와 같아야 이음새가 안 보임)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Loop", meta = (ClampMin = "100.0"))
	float SegmentLength = 1000.f;

	// 이 로컬 X를 넘으면 순간이동 (또는 마지막 단계에서 엘리베이터 등장)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Loop")
	float LoopTriggerX = 3000.f;

	// 순간이동 횟수 (단계 1 ~ RequiredLoops), 다 채우면 다음 통과 때 엘리베이터 등장
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Loop", meta = (ClampMin = "1"))
	int32 RequiredLoops = 3;

	// 잡힌 뒤 다시 시작할 위치 (로컬)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Loop", meta = (MakeEditWidget = true))
	FVector PlayerStartLocation = FVector(1200.f, 0.f, 100.f);

	// ---------- 추격자 ----------

	// 쫓아오는 캐릭터 (레벨에 배치, 시작 시 자동으로 숨김)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser")
	TObjectPtr<ACharacter> Chaser;

	// 추격 시작 시 플레이어 뒤쪽 거리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float ChaserSpawnBackOffset = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "10.0"))
	float CatchDistance = 130.f;

	// 거리가 FarDistanceThreshold보다 멀면 FarCatchUpSpeed로 따라붙음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float FarDistanceThreshold = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float FarCatchUpSpeed = 520.f;

	// 중간 거리 기본 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float BaseChaseSpeed = 370.f;

	// 거리가 CloseDistanceThreshold보다 가까우면 살짝 느려져서 긴장 유지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float CloseDistanceThreshold = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float CloseTensionSpeed = 330.f;

	// 잡혔을 때 암전 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float CaughtFadeDuration = 0.6f;

	// 잡힌 뒤 되돌리기까지 대기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float CaughtResetDelay = 1.2f;

	// 탈출 뒤 Chaser가 멈춰 서서 기다릴 위치 (로컬, 엘리베이터 문 앞)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (MakeEditWidget = true))
	FVector ChaserWaitLocation = FVector(4820.f, 0.f, 0.f);

	// 대기 위치로 걸어가는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.0"))
	float ChaserWaitWalkSpeed = 180.f;

	// 대기 중 플레이어 쪽으로 몸을 돌리는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser", meta = (ClampMin = "0.1"))
	float ChaserFaceTurnSpeed = 5.f;

	// 잡혔을 때 Chaser 쪽으로 시점 돌리기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Chaser")
	bool bFocusChaserOnCaught = true;

	// ---------- 조명 ----------

	// 천장 조명 (액터 안의 Light 컴포넌트를 모두 사용)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Light")
	TArray<TObjectPtr<AActor>> CeilingLights;

	// 단계 3에서 켜지는 붉은 비상등 (시작 시 자동으로 꺼짐)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Light")
	TArray<TObjectPtr<AActor>> EmergencyLights;

	// 깜빡임 꺼짐 상태 밝기 비율
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Light", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlickerDimRatio = 0.03f;

	// 깜빡임 켜짐 유지 시간 범위
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Light", meta = (ClampMin = "0.01"))
	FVector2D FlickerOnTimeRange = FVector2D(0.08f, 0.7f);

	// 깜빡임 꺼짐 유지 시간 범위
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Light", meta = (ClampMin = "0.01"))
	FVector2D FlickerOffTimeRange = FVector2D(0.04f, 0.18f);

	// ---------- 액자 ----------

	// 단계 2에서 떨어지는 액자 (시작 위치 저장 → 리셋 때 복구)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame")
	TArray<TObjectPtr<AActor>> FallingFrames;

	// 플레이어 앞 이 거리 안의 액자만 떨어짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FrameFallMinAhead = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FrameFallMaxAhead = 1600.f;

	// 액자끼리 떨어지는 간격
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FrameFallInterval = 0.35f;

	// 벽에서 떨어져 나오는 힘 (복도 중심 방향)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FramePushImpulse = 120.f;

	// 떨어지기 시작해서 바닥에 닿는 소리 / 흔들림까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FrameImpactDelay = 0.4f;

	// 액자가 떨어질 때 가벼운 흔들림 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame")
	TSubclassOf<UCameraShakeBase> FrameImpactShake;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Frame", meta = (ClampMin = "0.0"))
	float FrameImpactShakeScale = 0.4f;

	// ---------- 문 / 엘리베이터 ----------

	// 단계 3에서 차례로 쾅 하는 문
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Door")
	TArray<TObjectPtr<ALCOScareDoor>> ScareDoors;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Door", meta = (ClampMin = "0.0"))
	float ScareDoorInterval = 0.45f;

	// 복도 끝을 막는 벽 (엘리베이터 등장 때 숨김 + 충돌 끔)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator")
	TArray<TObjectPtr<AActor>> EndCapWallActors;

	// 엘리베이터 본체 / 내부 조명 등 (시작 시 숨김, 등장 때 표시)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator")
	TArray<TObjectPtr<AActor>> ElevatorExitActors;

	// 열고 닫을 엘리베이터 문 (ElevatorDoorOpenOffsets 만큼 월드 기준으로 미끄러짐)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator")
	TArray<TObjectPtr<AActor>> ElevatorDoorActors;

	// 문별 열림 이동량 (월드). 항목이 없으면 열릴 때 숨기고 충돌 끔
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator")
	TArray<FVector> ElevatorDoorOpenOffsets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator", meta = (ClampMin = "0.01"))
	float ElevatorDoorMoveTime = 1.2f;

	// 딩 → 문 열림까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Elevator", meta = (ClampMin = "0.0"))
	float ElevatorOpenDelay = 0.7f;

	// ---------- 사운드 ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> ChaseMusic;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound", meta = (ClampMin = "0.0"))
	float ChaseMusicVolume = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> ChaseFootstepSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound", meta = (ClampMin = "0.05"))
	float ChaseFootstepInterval = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> FlickerSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound", meta = (ClampMin = "0.0"))
	float FlickerVolume = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> BlackoutSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> FrameImpactSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> ElevatorDingSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> ElevatorOpenSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundBase> ElevatorCloseSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|EndlessCorridor|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	// ---------- BP 이벤트 ----------

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnChaseStarted();

	// 순간이동 직후 (NewLoopCount = 1 ~ RequiredLoops)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnLoopStageChanged(int32 NewLoopCount);

	// 깜빡임 켜짐 / 꺼짐 (발광 메시 등 BP 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnLightFlickerToggle(bool bLightOn);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnBlackoutStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnElevatorRevealed();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnPlayerCaught();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|EndlessCorridor")
	void OnPlayerEscaped();

private:
	enum class EPhase : uint8
	{
		Idle,
		Chasing,
		CaughtResetting,
		Escaping,
		Cleared
	};

	struct FLightCache
	{
		TWeakObjectPtr<ULightComponent> Light;
		float Intensity = 0.f;
		bool bVisible = true;
	};

	struct FFrameCache
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UPrimitiveComponent> Body;
		TWeakObjectPtr<USceneComponent> AttachParent;
		FName AttachSocket;
		FTransform ActorTransform;
		FTransform BodyRelativeTransform;
		ECollisionEnabled::Type CollisionEnabled = ECollisionEnabled::NoCollision;
		ECollisionResponse PawnResponse = ECR_Block;
		bool bFallen = false;
	};

	struct FDoorCache
	{
		TWeakObjectPtr<AActor> Actor;
		FVector ClosedLocation = FVector::ZeroVector;
		FVector OpenOffset = FVector::ZeroVector;
		bool bHideWhenOpen = false;
	};

	UFUNCTION()
	void HandleStartOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEscapeOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void CacheInitialState();
	void ApplyInitialState();

	void BeginChase();
	void TickChase(float DeltaSeconds);
	void PerformLoopTeleport();
	void ApplyLoopStage(int32 Stage);

	void StartFlicker();
	void StopFlicker();
	void FlickerStep();
	void SetCeilingLightAlpha(float Alpha);

	void StartFrameFall();
	void DropFrameAt(int32 CacheIndex);
	void PlayFrameImpactAt(int32 CacheIndex);
	void RestoreFrames();

	void StartBlackout();
	void PlayScareDoorAt(int32 DoorIndex);

	void RevealElevator();
	void OpenElevatorDoors();
	void SetElevatorDoorTarget(float NewTarget, bool bInstant);
	void ApplyElevatorDoorAlpha();

	void FinishEscape();
	void BeginChaserWait();
	void TickChaserWait(float DeltaSeconds);
	void HandleCaught();
	void ResetAfterCaught();

	void SetChaserActive(bool bActive);
	void StopChaserMove() const;
	void StopChaseMusic(float FadeOutSeconds = 0.f);
	void PlayChaseFootstep();
	void RefreshTickEnabled();

	ACharacter* GetPlayer() const;
	float GetLocalX(const FVector& WorldLocation) const;

	static void SetActorsRevealed(const TArray<TObjectPtr<AActor>>& Actors, bool bRevealed);
	static void SetLightActorsOn(const TArray<TObjectPtr<AActor>>& Actors, bool bOn);

	EPhase Phase = EPhase::Idle;
	int32 LoopCount = 0;

	TArray<FLightCache> CeilingLightCaches;
	TArray<FFrameCache> FrameCaches;
	TArray<FDoorCache> DoorCaches;

	bool bFlickerLightOn = true;
	float DoorAlpha = 0.f;
	float DoorTargetAlpha = 0.f;
	bool bMoveInputIgnored = false;
	bool bChaserWaiting = false;
	bool bChaserWaitArrived = false;
	float ChaserWaitElapsed = 0.f;
	FVector ChaserWaitTarget = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ChaseMusicComponent;

	FTimerHandle FootstepTimer;
	FTimerHandle FlickerTimer;
	FTimerHandle ResetTimer;
	FTimerHandle ElevatorOpenTimer;
};
