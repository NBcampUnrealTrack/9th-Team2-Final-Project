#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "Interaction/LCODoor.h"
#include "Misc/DataValidation.h"
#include "Save/LCOSaveableActor.h"
#include "LCONPCBase.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnNPCConversationStarted, AActor*, Partner);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnNPCConversationEnded);

class ALCOActivitySpot;
class ALCOOpenableBase;
class UBehaviorTree;
class UAnimSequenceBase;

// 이동 위에 상체만 덧씌우는 동작의 종류. 한 번에 하나만 적용된다.
// 새 동작은 값을 추가하고 애님 블루프린트에서 해당 값에 에셋만 연결한다. (동작마다 bool을 늘리지 않는다)
UENUM(BlueprintType)
enum class ENPCUpperBodyState : uint8
{
	None,      // 기본 상체 (이동 모션 그대로)
	CarryBag,  // 한 손에 가방 들기
	PushCart,  // 두 손으로 카트 밀기
	Talk       // 대화 중 안내 동작 (대화가 시작되면 자동으로 적용된다)
};

// 이동 대신 몸 전체의 기본 자세를 정하는 값. (서기/앉기) 애님 블루프린트는 이 값으로 이동 모션과 자세 모션을 고른다.
UENUM(BlueprintType)
enum class ENPCPosture : uint8
{
	Standing,  // 서 있기 (이동 모션)
	Sitting    // 의자에 앉기 (앉은 자세 모션, 이동 불가)
};

// 이름이 붙은 활동 지점 목록. NPC가 상황에 따라 바꿔 쓰는 루틴 한 벌이다. (예: 지배인의 Office)
USTRUCT(BlueprintType)
struct FLCORoutineSet
{
	GENERATED_BODY()

	// 루틴 세트 이름. SwitchRoutineSet에 이 이름을 넘긴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routine")
	FName SetName;

	// 순서대로 도는 활동 지점
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routine")
	TArray<TObjectPtr<ALCOActivitySpot>> Spots;
};

// 호텔 NPC 공용 베이스 (관리인, 직원 등이 상속)
// 대화 가능한 NPC는 상호작용(F)을 받으면 이동을 멈추고 플레이어를 바라본다
UCLASS()
class LASTCHECKOUT_API ALCONPCBase : public ACharacter, public ILCOInteractionReceiver, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	// ILCOSaveableActor: 보임/숨김(ActivateNPC / DeactivateNPC) 상태를 맵 이동 / 세이브 때 유지 (bIsEnabled = 보임)
	// 트리거로 사라진 NPC가 맵에 다시 들어왔을 때 되살아나지 않게 한다.
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

#pragma region 초기화와 이동 속도
public:
	ALCONPCBase();

	FName GetNPCId() const { return NPCId; }

	// 현재 이동 속도(cm/s)를 변경한다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Movement")
	void SetMovementSpeed(float NewSpeed);

	UFUNCTION(BlueprintCallable, Category = "NPC|Movement")
	void SetWalkSpeed();

	UFUNCTION(BlueprintCallable, Category = "NPC|Movement")
	void SetRunSpeed();

	// 현재 속도에 곱하는 배율(문 통과 같은 구간에서 일시적으로 느리게). SetWalkSpeed/SetRunSpeed로 속도가 바뀌어도 유지된다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Movement")
	void SetMoveSpeedScale(float NewScale);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void PossessedBy(AController* NewController) override;

	// 대화 DataTable 등에서 NPC를 식별하는 ID
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC")
	FName NPCId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Movement")
	float WalkSpeed = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Movement")
	float RunSpeed = 450.f;

	// 멈출 때의 감속. 낮을수록 미끄러지듯 천천히 서고, 높을수록 급정지한다. (엔진 기본값은 2048이라 거의 즉시 선다.)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Movement", meta = (ClampMin = "50.0"))
	float StopBrakingDeceleration = 350.f;

	// 출발할 때 속도가 붙는 빠르기. 낮을수록 천천히 걷기 시작한다. (엔진 기본값은 2048이라 거의 즉시 출발한다.)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Movement", meta = (ClampMin = "50.0"))
	float NPCMaxAcceleration = 350.f;

	// ---------- 거리별 최적화 [2026-12-15] (0.2초마다 플레이어 거리 / 화면 표시 여부로 판단) ----------
	// 전부 끄려면 bDistancePerformance = false (수정 전 동작)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance")
	bool bDistancePerformance = true;

	// 애니메이션(숨겨진 구동 메시) 갱신 간격: 화면에 안 보임 / 멀리 / 중간 거리. 가까우면 매 프레임
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0"))
	float PerfOffscreenAnimInterval = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfAnimMidDistance = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfAnimFarDistance = 3000.f;

	// 이보다 멀면 얼굴 애니메이션을 0.1초 간격으로
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfFaceDistance = 800.f;

	// 이보다 멀면 옷 시뮬레이션 정지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfClothDistance = 1500.f;

	// 이 거리 안(가까운 거리 제외)에서는 LOD를 LOD1 이상으로 유지 (낮은 LOD에서 옷이 팔을 못 따라가는 문제). 밖은 자동
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfLODHoldDistance = 3000.f;

	// 이보다 가까우면 LOD 자동 (LOD0 / LOD1)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0", Units = "cm"))
	float PerfLODNearDistance = 300.f;

	// 위 거리에서 유지할 LOD (0 = 최고 품질). LOD1도 옷이 어색하면 0으로
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Performance", meta = (ClampMin = "0"))
	int32 PerfHeldLOD = 1;

private:
	FTimerHandle PerformanceTimerHandle;
	bool bPerfClothSuspended = false;
	int32 PerfForcedLOD = -1;
	void UpdateDistancePerformance();
	// 배율을 곱하기 전의 속도와 현재 배율
	float BaseMoveSpeed = 0.f;
	float MoveSpeedScale = 1.f;

protected:
#pragma endregion

#pragma region 들고 있는 물건
public:
	// 물건(예: 짐 카트)을 NPC 앞에 붙여 함께 움직이게 한다. Offset은 NPC 기준 위치(Z는 발바닥 기준), Yaw는 정면에서 더 돌릴 각도이다.
	// 붙어 있는 동안 물건의 충돌은 꺼서 NPC나 플레이어가 막히지 않게 한다. 이미 들고 있으면 먼저 놓는다.
	// Socket을 지정하면(예: hand_r) 메시의 그 소켓/본에 붙고 Offset/Yaw는 그 소켓 기준이다(가방 등 손에 드는 물건).
	UFUNCTION(BlueprintCallable, Category = "NPC|Prop")
	void AttachCarriedProp(AActor* Prop, FVector Offset, float Yaw, FName Socket = NAME_None);

	// 들고 있던 물건을 현재 위치에 놓는다. 충돌을 다시 켠다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Prop")
	void DropCarriedProp();

	// 들고 있던 물건을 지정한 위치와 방향에 놓는다. 충돌을 다시 켠다.
	void DropCarriedPropAt(const FVector& Location, const FRotator& Rotation);

	UFUNCTION(BlueprintPure, Category = "NPC|Prop")
	AActor* GetCarriedProp() const { return CarriedProp.Get(); }

protected:
	// 물건을 들고(밀고) 있는 동안의 이동 속도 배율. 무거운 것을 미는 느낌으로 느리게 걷는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Prop", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float CarriedPropSpeedScale = 0.7f;

private:
	TWeakObjectPtr<AActor> CarriedProp;

	// 대화하는 동안 앞에 붙인 물건(카트)을 그 자리에 잠시 내려놓는다. 몸을 돌려도 카트가 따라 돌며 플레이어와 겹치지 않게 한다.
	// 손(소켓)에 든 물건은 내려놓지 않는다. 내려놓아도 CarriedProp은 그대로 두어, 대화가 끝나면 같은 자리를 다시 잡는다.
	void ParkCarriedProp();

	// 내려놓았던 물건을 놓기 전과 같은 위치로 다시 붙이고 상체 동작을 되돌린다.
	void RegrabParkedProp();

	// 내려놓은 상태 정보를 지운다. (물건을 완전히 놓거나 다시 잡을 때)
	void ClearParkedPropState();

	// 대화가 끝난 뒤 카트를 놓았던 방향으로 몸을 되돌린다. 다 돌면 카트를 다시 잡고 BT를 재개한다.
	void TickReturnToParkedProp(float DeltaSeconds);

	// 대화 동안 물건을 내려놓은 상태인지
	bool bPropParked = false;

	// 대화가 끝나고 카트 쪽으로 몸을 되돌리는 중인지
	bool bReturningToParkedProp = false;

	// 몸을 되돌리기 시작한 뒤 지난 시간(초). 너무 오래 걸리면 바로 맞춘다.
	float ReturnToPropElapsed = 0.f;

	// 내려놓기 직전의 NPC 기준 물건 위치/방향, NPC 방향, 상체 동작
	FTransform ParkedPropRelative;
	FRotator ParkedActorRotation = FRotator::ZeroRotator;
	ENPCUpperBodyState ParkedUpperBodyState = ENPCUpperBodyState::None;
#pragma endregion

#pragma region 상체 상태
public:
	// 상체 동작을 지정한다. 물건을 놓으면 None으로 돌아간다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Pose")
	void SetUpperBodyState(ENPCUpperBodyState NewState) { UpperBodyState = NewState; }

	// 현재 상체 동작. 대화 중이면 항상 Talk이다. 애님 블루프린트는 이 값만 읽는다.
	UFUNCTION(BlueprintPure, Category = "NPC|Pose")
	ENPCUpperBodyState GetUpperBodyState() const { return bInConversation ? ENPCUpperBodyState::Talk : UpperBodyState; }

	// 멈춰 서 있을 때 상체에 섞을 대기 자세. 비우면 이동 블렌드 스페이스의 일반 서 있기 그대로다. 직원은 AS_Polite_Idle(배꼽손)처럼 NPC마다 지정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	TObjectPtr<UAnimSequenceBase> IdleAnim;

	// 대기 자세를 섞는 비율(0~1)을 한 프레임 진행해 돌려준다. 애님 블루프린트가 매 프레임 한 번 부른다.
	// IdleAnimDelay초 넘게 멈춰 서 있을 때만 올라가고, 걷거나 대화·물건 들기·앉기 중이면 내려간다. (활동 지점을 지나며 잠깐 멈출 때 손이 깜빡이지 않게)
	UFUNCTION(BlueprintCallable, Category = "NPC|Pose")
	float UpdateIdleAnimAlpha(float DeltaSeconds);

protected:
	// 이 시간(초) 넘게 멈춰 있어야 대기 자세를 섞기 시작한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0"))
	float IdleAnimDelay = 0.5f;

	// 이 속도(cm/s)보다 느리면 멈춘 것으로 본다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0"))
	float IdleAnimSpeedThreshold = 10.f;

	// 대기 자세가 섞여 들어가는 속도 / 풀리는 속도 (FInterpTo 속도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0"))
	float IdleAnimBlendInSpeed = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0"))
	float IdleAnimBlendOutSpeed = 8.f;

private:
	ENPCUpperBodyState UpperBodyState = ENPCUpperBodyState::None;

	// 멈춰 서 있은 시간(초)과 현재 대기 자세 비율
	float IdleStillTime = 0.f;
	float IdleAnimAlpha = 0.f;
#pragma endregion

#pragma region 자세
public:
	// 기본 자세를 지정한다. (서기/앉기) 앉기/일어서기 몽타주의 SetPosture 노티파이(ULCOAnimNotify_SetPosture)가 호출한다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Pose")
	// 앉는 동안에는 캡슐이 환경(WorldStatic/WorldDynamic)을 무시하고 이동을 잠가 의자에 밀려나지 않게 한다. 서면 원래대로 복구한다.
	void SetPosture(ENPCPosture NewPosture);

	// 의자 위에 겹쳐 배치한 NPC용. 켜면 시작(BeginPlay) 때 바로 충돌 무시/이동 잠금을 걸어 첫 프레임에 의자 밖으로 밀려나지 않게 한다.
	// 일어서기 몽타주 끝의 '충돌 잠금만(Standing)' 노티파이가 잠금을 푼다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	bool bSeatLockOnStart = false;

	// 이 NPC가 앉을 의자. 지정하면 캡슐이 이 의자 하나와의 충돌만 계속 무시한다.
	// 캡슐(반지름 34)이 의자와 겹쳐도 시작 때 밀려나거나 의자 위로 올라타지 않는다. 바닥 충돌과 중력은 그대로다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NPC|Pose")
	TObjectPtr<AActor> SeatActor;

	// 켜면 처음부터 앉은 자세(Sitting)로 시작한다. 앉기 몽타주 없이 바로 앉은 idle이 나온다.
	// 의자에 앉혀 둔 채 시작하는 NPC(교수 등)용. 일어서기 몽타주의 Standing 노티파이로 평소처럼 일어난다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	bool bStartSitting = false;

	// 에디터에서 배치한 위치. 캡슐이 카운터/계단과 겹치면 플레이 시작 전에 위로 밀려 올라가므로,
	// bStartSitting NPC는 앉기 잠금 뒤 이 위치로 되돌린다. OnConstruction에서 에디터 월드일 때만 저장한다.
	UPROPERTY(VisibleInstanceOnly, Category = "NPC|Pose")
	FVector PlacedLocation = FVector::ZeroVector;

	UPROPERTY(VisibleInstanceOnly, Category = "NPC|Pose")
	bool bHasPlacedLocation = false;

	// 앉아 있을 때 애님 BP가 반복 재생할 모션. 비우면 ABP 기본값(Sit_Chair_Idle)을 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	TObjectPtr<UAnimSequenceBase> SitIdleAnim;

	// 앉은 채 대화할 때 하체에 재생할 모션. 비우면 ABP 기본값(AS_Sit_03, 다리 꼬기)을 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	TObjectPtr<UAnimSequenceBase> SitTalkAnim;

	// 서서 대화할 때 상체에 재생할 모션. 비우면 ABP 기본값(MTN_N_Idle, 평범하게 서 있기)을 쓴다. 직원은 AS_Polite_Idle처럼 NPC마다 지정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	TObjectPtr<UAnimSequenceBase> TalkAnim;

	// 자세 값만 바꾸고 충돌/이동 잠금은 건드리지 않는다. (일어서기 몽타주 시작에서 자세만 먼저 바꿀 때)
	void SetPostureOnly(ENPCPosture NewPosture) { Posture = NewPosture; }

	// 앉는 동안의 충돌 무시/이동 잠금만 켜고 끈다. 자세 값은 바꾸지 않는다. (앉기 몽타주 시작에서 켜고, 일어서기 몽타주 끝에서 끈다)
	void SetSeatLock(bool bLocked);

	// 현재 자세. 애님 블루프린트는 이 값만 읽는다.
	UFUNCTION(BlueprintPure, Category = "NPC|Pose")
	ENPCPosture GetPosture() const { return Posture; }

private:
	ENPCPosture Posture = ENPCPosture::Standing;

	// 앉는 동안의 충돌 무시/이동 잠금이 켜져 있는지
	bool bSeatLocked = false;

	// 앉기 직전의 캡슐 환경 충돌 응답. 일어설 때 이 값으로 복구한다.
	ECollisionResponse SavedWorldStaticResponse = ECR_Block;
	ECollisionResponse SavedWorldDynamicResponse = ECR_Block;
#pragma endregion

#pragma region 머리 시선
public:
	// 머리가 바라볼 대상을 지정한다. 몸은 돌리지 않는다. 대상이 없으면 대화 상대를 바라본다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Pose")
	void SetHeadLookTarget(AActor* Target);

	// 머리가 정면으로 돌아오게 한다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Pose")
	void ClearHeadLookTarget();

	// 몸 정면 기준으로 머리가 돌아가 있는 좌우 각도(도). 오른쪽이 +이다. 애님 블루프린트가 머리/목뼈를 돌리는 데 쓴다.
	UFUNCTION(BlueprintPure, Category = "NPC|Pose")
	float GetHeadLookYaw() const { return HeadLookYaw; }

	// 몸 정면 기준으로 머리가 돌아가 있는 위아래 각도(도). 위쪽이 +이다.
	UFUNCTION(BlueprintPure, Category = "NPC|Pose")
	float GetHeadLookPitch() const { return HeadLookPitch; }

protected:
	// 머리가 몸 정면에서 좌우로 돌아갈 수 있는 최대 각도(도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxHeadYaw = 90.f;

	// 머리가 위아래로 돌아갈 수 있는 최대 각도(도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float MaxHeadPitch = 30.f;

	// 머리가 대상을 따라 돌아가는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Pose")
	float HeadLookInterpSpeed = 6.f;

	// 머리 시선 확인용. 파랑 구(NPC 눈 위치), 빨강 구(바라보는 목표), 초록 선(시선)과 현재 각도를 그린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Debug")
	bool bDrawHeadLookDebug = false;

private:
	// 머리 각도를 목표로 한 프레임 진행한다. 아직 움직이는 중이거나 대상이 있으면 true를 돌려준다.
	bool UpdateHeadLook(float DeltaSeconds);

	TWeakObjectPtr<AActor> HeadLookTarget;
	float HeadLookYaw = 0.f;
	float HeadLookPitch = 0.f;

	// 대상이 머리 한계(MaxHeadYaw) 밖으로 나가 머리를 정면으로 되돌린 상태.
	// 경계에서 머리가 왔다 갔다 하지 않도록, 한계보다 HeadLookReturnMargin만큼 안으로 들어와야 다시 본다.
	bool bHeadLookOutOfRange = false;
	static constexpr float HeadLookReturnMargin = 10.f;
#pragma endregion

#pragma region 대화
public:
	// 대화를 시작한다. AI를 멈추고 대화 상대를 바라본다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Conversation")
	void BeginConversation(AActor* Partner);

	bool IsConversationBlockedByTutorial() const;

	// 대화를 끝낸다. 대화 UI가 닫힐 때 호출하며, AI가 이어서 동작한다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Conversation")
	void EndConversation();

	UFUNCTION(BlueprintPure, Category = "NPC|Conversation")
	bool IsInConversation() const { return bInConversation; }

	// NPC 대사가 타이핑되는 동안 true (얼굴 애님 블루프린트가 이 값으로 입을 움직임). 대화창이 설정함
	UFUNCTION(BlueprintPure, Category = "NPC|Conversation")
	bool IsSpeakingLine() const { return bSpeakingLine; }
	void SetSpeakingLine(bool bNewSpeaking) { bSpeakingLine = bNewSpeaking; }

	// 대화가 시작될 때 호출 (대화 UI/시스템이 바인딩)
	UPROPERTY(BlueprintAssignable, Category = "NPC|Conversation")
	FOnNPCConversationStarted OnConversationStarted;

	// 대화가 끝날 때 호출
	UPROPERTY(BlueprintAssignable, Category = "NPC|Conversation")
	FOnNPCConversationEnded OnConversationEnded;

	// ILCOInteractionReceiver
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 플레이어가 관리인에게 쫓기는 중인지 (체이싱 중에는 F 대화를 막는다)
	bool IsPlayerBeingChased() const;

protected:
	virtual void Tick(float DeltaSeconds) override;

	// 대화가 가능한 NPC인지 (관리인은 false)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Conversation")
	bool bCanTalk = false;

	// 대화 상대를 향해 몸을 돌리는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Conversation")
	float TurnInterpSpeed = 6.f;

private:
	// 대화 때문에 멈췄던 BT를 다시 이어서 실행한다.
	void ResumeLogicAfterConversation();
	bool IsConversationOnCooldown() const;

	TWeakObjectPtr<AActor> ConversationPartner;
	double NextConversationTime = 0.0;

	bool bInConversation = false;
	bool bSpeakingLine = false;
#pragma endregion

#pragma region 루틴 (활동 지점)
public:
	// 루틴 목록에서 다음 활동 지점을 돌려준다. 끝에 도달하면 처음으로 돌아가고, 목록이 비어 있으면 nullptr이다.
	ALCOActivitySpot* GetNextRoutineSpot();

	// 루틴(활동 지점 일)을 켜고 끈다. 꺼져 있으면 Do Activity 태스크가 바로 실패해 BT의 다음 분기로 넘어간다.
	// 예: 관리인의 복도 정비는 2막 의심 단계에서만 켠다.
	bool IsRoutineEnabled() const { return bRoutineEnabled; }

	UFUNCTION(BlueprintCallable, Category = "NPC|Routine")
	void SetRoutineEnabled(bool bEnabled) { bRoutineEnabled = bEnabled; }

protected:
	// AI가 빙의되면 자동으로 실행할 Behavior Tree. 루틴으로 움직이는 NPC에 지정한다. (관리인은 컨트롤러가 직접 실행하므로 비워 둔다)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Routine")
	TObjectPtr<UBehaviorTree> DefaultBehaviorTree;

	// 이 NPC가 순서대로 돌며 할 일을 하는 활동 지점 목록. 레벨에 배치한 인스턴스에서 지정한다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NPC|Routine")
	TArray<TObjectPtr<ALCOActivitySpot>> Routine;

	// 나중에 바꿔 쓸 루틴 세트들. Routine은 시작할 때 쓰고, 여기 세트는 SwitchRoutineSet으로 이름을 불러 바꾼다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NPC|Routine")
	TArray<FLCORoutineSet> RoutineSets;

	// 루틴을 실행할지 여부. 시작할 때 꺼 두었다가 조건이 되면 SetRoutineEnabled(true)로 켠다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Routine")
	bool bRoutineEnabled = true;

public:
	// NPC를 보이게 하고 루틴을 켠다. (구역 트리거가 호출한다)
	UFUNCTION(BlueprintCallable, Category = "NPC|Routine")
	void ActivateNPC();

	// NPC를 숨기고 충돌과 루틴을 끈다. 들고 있는 물건(카트)도 같이 숨긴다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Routine")
	void DeactivateNPC();

	UFUNCTION(BlueprintPure, Category = "NPC|Routine")
	bool IsNPCActive() const { return bNPCActive; }

	// RoutineSets에서 이름이 맞는 세트로 루틴을 바꾸고 처음 지점부터 다시 시작한다.
	// 지금 하던 지점은 끝까지 마친 뒤 새 세트로 넘어간다. 이미 그 세트를 쓰고 있으면 순서를 되감지 않고 true만 돌려준다.
	// 이름이 없으면 아무것도 바꾸지 않고 false를 돌려준다.
	// 트리거나 대화 종료 이벤트(블루프린트)에서 부른다.
	UFUNCTION(BlueprintCallable, Category = "NPC|Routine")
	bool SwitchRoutineSet(FName SetName);

	// RoutineSets에 이름이 맞는 세트가 있는지. (전환하지 않고 확인만 한다. 트리거 입력 검증용)
	bool HasRoutineSet(FName SetName) const;

#if WITH_EDITOR
	// 레벨에 입력한 값 검증: 대화 NPC의 NPCId, 루틴 세트 이름(비어 있음/중복), 비어 있는 활동 지점 칸
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	// 켜면 시작할 때 숨겨지고 루틴이 꺼진다. 트리거가 ActivateNPC를 부를 때 나타나 일을 시작한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Routine")
	bool bStartInactive = false;

private:
	bool bNPCActive = true;

	UFUNCTION()
	void RefreshArrivalBellboyVisibility();
	int32 RoutineIndex = 0;

	// 지금 쓰는 루틴 세트 이름. 시작할 때 쓰는 Routine은 이름이 없다(NAME_None). 같은 세트로 또 바꾸라는 요청은 무시한다.
	FName CurrentRoutineSetName;

	// 이번 세트에서 이미 실행한 한 번짜리(bVisitOnce) 지점. 세트를 바꾸면 비운다.
	TSet<TWeakObjectPtr<ALCOActivitySpot>> VisitedOnceSpots;
#pragma endregion

#pragma region 문 자동 처리
public:
	// 문 여는 연출을 지점의 OpenDoor/CloseDoor 단계가 맡는 동안, 이 문은 자동으로 열지 않는다. (루틴 태스크가 지점을 시작할 때 지정하고 끝나면 비운다)
	void SetScriptedDoor(ALCOOpenableBase* Door);

	// 잠기지 않은 문을 여는 중(짧게 멈춘 상태)인지
	UFUNCTION(BlueprintPure, Category = "NPC|Door")
	bool IsOpeningDoor() const { return bOpeningDoor; }

protected:
	// 켜면 이동하는 방향 앞에 닫힌 문이 있을 때 스스로 문을 연다. 지점마다 OpenDoor/CloseDoor를 넣지 않아도 길에 있는 문을 지나갈 수 있다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door")
	bool bAutoOpenDoors = true;

	// 이동 방향 앞 이 거리(cm) 안의 문을 감지한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door", meta = (ClampMin = "30.0", Units = "cm"))
	float DoorDetectDistance = 130.f;

	// 문을 감지하는 주기(초). 작을수록 빨리 반응하지만 비용이 는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door", meta = (ClampMin = "0.02", Units = "s"))
	float DoorDetectInterval = 0.1f;

	// 잠기지 않은 문을 열기 전에 멈추는 시간(초). 문을 여는 모션이 생기면 그 길이에 맞춘다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door", meta = (ClampMin = "0.0", Units = "s"))
	float PlainDoorOpenPause = 0.4f;

	// 켜면 자신이 자동으로 연 문을 지나간 뒤 닫는다. NPC가 문에서 DoorCloseDistance 이상 멀어지고 플레이어가 DoorCloseSafeDistance 안에 없을 때 닫는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door")
	bool bAutoCloseDoorsBehind = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door", meta = (EditCondition = "bAutoCloseDoorsBehind", ClampMin = "50.0", Units = "cm"))
	float DoorCloseDistance = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door", meta = (EditCondition = "bAutoCloseDoorsBehind", ClampMin = "50.0", Units = "cm"))
	float DoorCloseSafeDistance = 250.f;

	// 문에 사용법(NPCUsages)이 적혀 있지 않을 때 잠긴 문을 만나면 할 일. 일반 NPC는 열지 않고(Ignore), 관리인은 차서 연다(Kick).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NPC|Door")
	ELCODoorLockedAction DefaultLockedDoorAction = ELCODoorLockedAction::Ignore;

	// 이동 방향 앞에 닫힌 문이 있을 때 부른다. 문의 사용법(NPCUsages에서 이 NPC의 NPCId에 맞는 항목)이 있으면 그것을, 없으면 이 NPC의 기본값을 쓴다.
	// 잠기지 않은 문은 짧게 멈춘 뒤 열고, 잠긴 문은 사용법의 LockedAction(없으면 DefaultLockedDoorAction)대로 한다.
	virtual void HandleDoorAhead(ALCOOpenableBase* Door);

	// LockedAction이 Kick인 잠긴 문을 만났을 때 부른다. 차는 연출이 있는 NPC(관리인)가 재정의한다. 기본은 아무것도 하지 않는다.
	virtual void OpenLockedDoorByForce(ALCOOpenableBase* Door);

	// 잠기지 않은 문을 Pause초 동안 멈췄다가 연다. (Pause가 0보다 작으면 PlainDoorOpenPause)
	void BeginPlainDoorOpen(ALCOOpenableBase* Door, float Pause = -1.f);

	bool bOpeningDoor = false;

	// 켜면 문 감지 상태를 1초마다 로그(LogTemp, [NPCDoor])에 남긴다. 이동 방향, 앞에 막고 있는 것, 이동 경로(부분 경로 여부)를 보여 준다. (문제 확인용)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Door|Debug")
	bool bDebugDoor = false;

private:
	// 디버그 로그를 마지막으로 남긴 시각
	float LastDoorDebugTime = -100.f;

	// 이동 경로 상태를 한 줄 글자로 만든다. (디버그 로그용)
	FString DescribePathState() const;

	// 주기적으로 앞의 문을 감지하고, 지나간 문을 닫는다.
	void TickDoorHandling();
	void CheckDoorAhead();
	void CheckCloseDoorsBehind();
	void FinishPlainDoorOpen();

	// 이 문을 지나간 뒤 닫을지. 문의 사용법이 정하고, 없으면 bAutoCloseDoorsBehind를 따른다.
	bool ShouldCloseBehind(const ALCOOpenableBase* Door) const;

	TWeakObjectPtr<ALCOOpenableBase> ScriptedDoor;
	TWeakObjectPtr<ALCOOpenableBase> PlainOpenDoor;
	TArray<TWeakObjectPtr<ALCOOpenableBase>> DoorsOpenedByMe;
	float PreDoorMoveSpeedScale = 1.f;
	FTimerHandle DoorCheckTimer;
	FTimerHandle PlainOpenTimer;
#pragma endregion

#pragma region 머리 위 동작 표시 (디버그)
public:
	// 머리 위에 표시할 디버그 문구를 지정한다. (루틴 태스크가 현재 동작을 알린다)
	void SetDebugStatus(const FString& Text) { DebugStatus = Text; }

protected:
	// NPC 머리 위에 현재 동작(DebugStatus)을 표시한다. 테스트할 때만 켠다. (패키징용으로 기본은 끔)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Debug")
	bool bDrawDebugStatus = false;

private:
	FString DebugStatus;
#pragma endregion
};
