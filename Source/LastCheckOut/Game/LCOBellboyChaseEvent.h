#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOBellboyChaseEvent.generated.h"

class UBoxComponent;
class UAudioComponent;
class ACharacter;
class USoundBase;
class USoundAttenuation;
class ULCOViewFocusComponent;
class ULCODialogueSubsystem;

// 쫓아오는 인물 이벤트 (야외 벨보이 추격)
// 1) 조건(예: 수첩 E02)을 만족한 뒤 볼륨에 들어오면 Chaser 위치에서 부스럭 소리 → 시점이 Chaser 쪽으로 돌아감 (LookBackTime 동안 잠금)
// 2) 잠금이 풀리면 StartedStateFlag를 켜고(목표 마커 표시 조건용) 추격 시작
//    - Chaser 속도 = 플레이어 현재 속도 × SpeedMultiplier (최소 MinChaseSpeed) → 음료 효과 중이어도 결국 따라잡힘
//    - 추격 중 대사(ChaseDialogueNode~)를 잠금 없는 대화창으로 PassiveLineSeconds마다 자동 진행
//    - 거리가 MaxGapDistance보다 벌어지고 Chaser가 화면 밖이면 플레이어 뒤쪽으로 옮김, MaxChaseTime이 지나면 바로 뒤로 붙음
// 3) CatchDistance 안으로 들어오면 잡힘: CaughtStateFlag 켜고, 시점이 Chaser 쪽으로 돌아간 채 대화창(DialogueID / CaughtDialogueNode) 시작 (F 불필요)
//    - 대화가 끝까지 진행되면 완료 (아이템 지급은 대화의 GIVE_ 이벤트로)
//    - 중간에 끊기면 다시 시작 (시작 자체가 실패하면 종료)
// 4) 대화 뒤 Chaser는 그 자리에 서 있고, 화면에서 VanishOutOfViewTime 동안 안 보이면 사라짐
//    → 사라질 때는 아무 연출 없음. 플레이어가 스스로 뒤를 돌아봐 사라진 자리가 화면 가운데(LookBackMargin)에
//      LookBackHoldTime 동안 들어오면 시점을 그 자리에 고정하고 대화창(VanishDialogueNode) 재생, 대화가 끝나면 해제
// - Chaser는 Character 기반 BP (AI 컨트롤러 + 내비메시 이동). 시작할 때 자동으로 숨김
// - 완료(대화 끝까지 봄) 여부만 저장. 완료 전에 불러오면 처음부터 다시 발생
UCLASS()
class LASTCHECKOUT_API ALCOBellboyChaseEvent : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOBellboyChaseEvent();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|Chase")
	bool IsCompleted() const { return bCompleted; }

	// Runtime phase, unlike the persistent Started flag, ends on catch/unload/restore.
	bool IsChasing() const { return Phase == EPhase::Chasing; }

	// ILCOSaveableActor: bIsEnabled = 아직 완료 안 함
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// BP 연출 이벤트
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Chase")
	void OnChaseStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Chase")
	void OnCaught();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Chase")
	void OnChaserVanished();

	// 발동 조건 (예: Required Notebook Entries = E02)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase")
	FLCOScareCondition Condition;

	// 쫓아올 인물 (Character 기반 BP, 볼륨 뒤쪽에 배치)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Chase")
	TObjectPtr<ACharacter> Chaser;

	// ---------- 시작 (뒤돌아보기) ----------

	// 시작할 때 Chaser 위치에서 나는 소리 (부스럭)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Start")
	TObjectPtr<USoundBase> RustleSound;

	// 시점이 Chaser 쪽으로 돌아가 있는 시간 (이동 잠금). 끝나면 추격 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Start", meta = (ClampMin = "0.0", Units = "s"))
	float LookBackTime = 1.2f;

	// 추격 시작 시 켤 상태 플래그 (목표 마커 표시 조건용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Start")
	FName StartedStateFlag = TEXT("OUT_BellboyChaseStarted");

	// ---------- 추격 ----------

	// 플레이어 현재 속도에 곱하는 배율 (1보다 크면 결국 따라잡음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "1.0"))
	float SpeedMultiplier = 1.25f;

	// 플레이어가 멈춰 있어도 다가오는 최소 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinChaseSpeed = 350.f;

	// 이 거리 안이면 잡힘
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "50.0", Units = "cm"))
	float CatchDistance = 180.f;

	// 이보다 벌어지고 Chaser가 화면 밖이면 플레이어 뒤로 옮김
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "200.0", Units = "cm"))
	float MaxGapDistance = 1500.f;

	// 옮길 때 플레이어 뒤쪽 거리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "100.0", Units = "cm"))
	float CatchUpDistance = 700.f;

	// 이 시간이 지나면 바로 뒤로 붙어서 잡음 (0 = 제한 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Move", meta = (ClampMin = "0.0", Units = "s"))
	float MaxChaseTime = 20.f;

	// ---------- 대화 (DialogueFlow_<DialogueID>.csv) ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Dialogue")
	FName DialogueID = TEXT("Outdoor");

	// 추격 중 대사 시작 노드 (잠금 없는 대화창, 비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Dialogue")
	FName ChaseDialogueNode = TEXT("OUTDOOR_CHASE_01");

	// 추격 중 대사 한 줄 표시 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Dialogue", meta = (ClampMin = "0.5", Units = "s"))
	float PassiveLineSeconds = 2.5f;

	// ---------- 소리 ----------

	// 추격 중 Chaser 위치에서 반복 재생할 발소리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Sound")
	TObjectPtr<USoundBase> ChaseFootstepSound;

	// Music plays from the start of the chase until the player is caught.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Sound")
	TObjectPtr<USoundBase> ChaseMusic;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Sound", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChaseMusicVolume = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Sound", meta = (ClampMin = "0.1", Units = "s"))
	float ChaseFootstepInterval = 0.35f;

	// 부스럭 · 발소리 거리 감쇠 (비우면 사운드 에셋 설정)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	// ---------- 잡힘 ----------

	// 잡혔을 때 켤 상태 플래그 (목표 마커 달성 조건용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught")
	FName CaughtStateFlag = TEXT("OUT_BellboyCaught");

	// 잡혔을 때 대화 시작 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught")
	FName CaughtDialogueNode = TEXT("OUTDOOR_CHASE_CAUGHT_01");

	// 대화가 끝난 뒤 켤 상태 플래그
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught")
	FName CompletedStateFlag = TEXT("OUT_BellboyChaseDone");

	// 대화 뒤 Chaser가 화면에서 이 시간 동안 안 보이면 사라짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught", meta = (ClampMin = "0.0", Units = "s"))
	float VanishOutOfViewTime = 0.3f;

	// 사라진 뒤 플레이어가 그 자리를 다시 돌아봤을 때 재생할 대화 (비우면 조용히 사라지고 끝. 현재 미사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught")
	FName VanishDialogueNode;

	// 사라진 자리가 화면 가운데에서 이 각도 안이면 돌아본 것으로 판정 (좌우 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught", meta = (ClampMin = "1.0", ClampMax = "60.0", Units = "deg"))
	float LookBackMargin = 15.f;

	// 이 시간 동안 계속 보고 있어야 대사 시작 (스쳐 지나가며 본 건 무시)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Chase|Caught", meta = (ClampMin = "0.0", Units = "s"))
	float LookBackHoldTime = 0.3f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chase")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 뒤돌아보기 · 잡힘 시점 연출 (회전 속도 등)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Chase")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	enum class EPhase : uint8
	{
		Idle,
		LookBack,
		Chasing,
		Caught,
		WaitVanish,
		WaitLookBack,
		VanishTalk,
		Done
	};

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	void BeginLookBack();
	void BeginChase();
	void TickChase(float DeltaSeconds);
	void Catch();
	void StartCaughtDialogue();
	void Vanish();
	void TickWaitLookBack(float DeltaSeconds);
	void StartVanishDialogue();
	void EndVanish();
	void Finish();

	void BindDialogueFinished();
	void UnbindDialogueFinished();
	void PlayChaseFootstep();
	void StopChaseMusic(float FadeOutSeconds = 0.f);
	void TeleportBehindPlayer(float Distance);

	void SetChaserActive(bool bActive);
	void StopChaserMove() const;
	void SetStateFlag(FName Flag) const;
	ACharacter* GetPlayer() const;
	ULCODialogueSubsystem* GetDialogue() const;

	EPhase Phase = EPhase::Idle;
	bool bCompleted = false;

	float ChaseElapsed = 0.f;
	float OutOfViewTime = 0.f;
	float LookBackViewTime = 0.f;
	FVector VanishLocation = FVector::ZeroVector;

	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogue;
	TWeakObjectPtr<UAudioComponent> ChaseMusicComponent;

	FTimerHandle LookBackTimer;
	FTimerHandle FootstepTimer;
};
