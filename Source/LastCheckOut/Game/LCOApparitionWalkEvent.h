#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOApparitionWalkEvent.generated.h"

class UBoxComponent;
class ALevelSequenceActor;
class ULCOViewFocusComponent;
class ULCODialogueSubsystem;
class UAnimationAsset;
class USkeletalMeshComponent;
class USoundBase;
class USoundAttenuation;

// 걸어가다 사라지는 인물 연출 (보일러실 벨보이 등)
// 1) 플레이어가 볼륨에 들어오면 이동 / 시점 잠금 + ApparitionActor 표시 후 걷기 시작
//    - WalkSequence를 비우면 코드로 걷기: WalkEndPoint까지 WalkSpeed로 이동 + Mesh에 WalkAnimation 반복 재생
//    - WalkSequence를 넣으면 시퀀스 재생
// 2) 걷는 동안 시점(손전등)이 인물을 따라감 (ViewFocus)
// 3) 도착하면(시퀀스면 끝나면) 인물을 즉시 숨김 → 잠금 해제 (AfterDialogue가 있으면 대사가 끝난 뒤 해제)
// 4) FinishedStateFlag 켜기 (다른 볼륨 조건용), 도전과제 달성
// - ApparitionActor는 시작할 때 자동으로 숨김 (충돌 포함)
// - 도착 지점은 플레이어 위치에서 보이지 않는 곳(벽 · 문 뒤)에 둘 것
// - 걷기 애니메이션은 제자리 걷기(In Place)를 쓸 것
// - 시퀀스를 쓸 때는 시퀀스 액터 Auto Play 끄기
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 유지
UCLASS()
class LASTCHECKOUT_API ALCOApparitionWalkEvent : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOApparitionWalkEvent();

	UFUNCTION(BlueprintPure, Category = "LCO|ApparitionWalk")
	bool HasTriggered() const { return bHasTriggered; }

	// ILCOSaveableActor: bIsEnabled = 아직 발생 안 함
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	// BP 연출 이벤트 (발소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|ApparitionWalk")
	void OnApparitionStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|ApparitionWalk")
	void OnApparitionVanished();

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk")
	FLCOScareCondition Condition;

	// 나타났다 사라질 인물 (연출용 BP, NPC BP 말고)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|ApparitionWalk")
	TObjectPtr<AActor> ApparitionActor;

	// 도착 지점 (이 액터 기준 위치, 뷰포트의 ◇ 핸들로 이동). 높이는 무시
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk", meta = (MakeEditWidget))
	FVector WalkEndPoint = FVector(500.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk", meta = (ClampMin = "10.0", Units = "cm/s"))
	float WalkSpeed = 150.f;

	// 걷는 방향으로 도는 속도 (도/초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk", meta = (ClampMin = "0.0"))
	float TurnRate = 360.f;

	// 제자리 걷기 애니메이션 (예: Unarmed_Walk_F)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk")
	TObjectPtr<UAnimationAsset> WalkAnimation;

	// 애니메이션을 재생할 컴포넌트 이름 (메타휴먼 BP는 숨겨 둔 Mesh). 못 찾으면 첫 스켈레탈 메시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk")
	FName WalkMeshComponentName = TEXT("Mesh");

	// 걷는 동안 인물 위치에서 반복 재생할 발소리 (예: SCue_Footstep_Concrete). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	TObjectPtr<USoundBase> FootstepSound;

	// 발소리 간격 (걷기 애니메이션 발 디딤에 맞출 것)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound", meta = (ClampMin = "0.1", Units = "s"))
	float FootstepInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	float FootstepVolume = 1.f;

	// 발소리 · 나타남 · 사라짐 소리 거리 감쇠 (비우면 사운드 에셋 설정)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	// 나타날 때 소리 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	TObjectPtr<USoundBase> AppearSound;

	// 나타남 소리를 화면 전체(2D)로 재생 (스팅어용). 끄면 인물 위치에서 3D
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	bool bAppearSound2D = true;

	// 사라질 때 소리 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	TObjectPtr<USoundBase> VanishSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Sound")
	bool bVanishSound2D = true;

	// (선택) 걷기 시퀀스를 놓은 Level Sequence Actor. 넣으면 코드 걷기 대신 시퀀스 재생 (Auto Play 끄기)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|ApparitionWalk|Walk")
	TObjectPtr<ALevelSequenceActor> WalkSequence;

	// 들어온 뒤 시작까지 대기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 0.f;

	// 도착하지 못할 때 대비 (이 시간이 지나면 강제로 숨김)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk", meta = (ClampMin = "1.0", Units = "s"))
	float MaxDuration = 15.f;

	// 사라진 뒤 대사 (DialogueFlow_<ID>.csv). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|After")
	FName AfterDialogueID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|After")
	FName AfterDialogueNode;

	// 끝나면 켤 상태 플래그 (다른 독백 볼륨의 Required State Flags 조건용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|After")
	FName FinishedStateFlag;

	// 끝나면 달성할 도전과제 ID. 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk|After")
	FName AchievementID;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 따라가는 속도 / 줌 설정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|ApparitionWalk")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleSequenceFinished();

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	void StartEvent();
	void StartCodeWalk();
	void TickWaterWatcher(float DeltaSeconds);
	USkeletalMeshComponent* FindWalkMesh() const;
	void Vanish();
	void Finish();

	void SetApparitionVisible(bool bVisible) const;
	void PlayFootstep();
	void PlayEventSound(USoundBase* Sound, bool b2D) const;
	ULCODialogueSubsystem* GetDialogue() const;

	bool bHasTriggered = false;
	bool bVanished = false;
	bool bWalking = false;
	float WaterWatcherRise = 0.f;
	FVector WaterWatcherSurfacePoint = FVector::ZeroVector;

	FVector WalkTargetWorld = FVector::ZeroVector;

	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogue;

	FTimerHandle StartTimer;
	FTimerHandle MaxTimer;
	FTimerHandle FootstepTimer;
};
