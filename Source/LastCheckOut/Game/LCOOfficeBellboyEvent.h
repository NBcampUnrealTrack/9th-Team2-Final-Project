#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "LCOOfficeBellboyEvent.generated.h"

class ACharacter;
class ALCOOpenableBase;
class UBoxComponent;
class UPointLightComponent;
class ULightComponent;
class ULCODialogueSubsystem;
class ULCOInteractComponent;
class ULCOViewFocusComponent;
class USoundBase;

// 벨보이가 달려올 때의 화면 흔들림 (설정에서 카메라 흔들림을 끄면 쓰지 않음)
UCLASS()
class ULCOOfficeChargeShake : public UCameraModifier
{
	GENERATED_BODY()

public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	void Kick(float Amount) { KickAmount = FMath::Max(KickAmount, Amount); }
	void RemoveFromCamera();

	// 계속 떨리는 정도 (0 ~ 1)
	float Strength = 0.f;

private:
	float Elapsed = 0.f;
	float KickAmount = 0.f;
};

// 사무실 벨보이 사망 기믹
// 1) 숨겨진 Bellboy가 열린 사무실 문에 플레이어가 접근하면 AwayPoint에서 창가까지 걸어 나온다.
// 2) 벨보이가 창가에 도착하고 플레이어가 방 안에 있으면 체크포인트 저장 → 시점 전환 → EntryNode 대사.
// 3) 플레이어가 RunTriggerLine을 넘어 창가 쪽으로 오고 벨보이를 보고 있으면: 엔딩 재시도 지점 저장, 벨보이가 RunEndPoint로 뛰어가 사라짐 → RunNode 대사
// 4) 대사가 끝나고 EscapeSeconds 뒤 플레이어가 방 밖이면 이벤트 끝 (생존)
//    방 안이면: 이동 / 시점을 문 쪽으로 고정, 벨보이가 오른쪽 복도(WalkStartPoint)에서 천천히 걸어옴 (약 2초)
//    → 문이 닫혀 있으면 열고 DoorInsidePoint까지 들어옴 → 돌아서 문을 닫고 잠금 → CaughtNode 대사
//    → 빠른 애니메이션 + 발소리 + 화면 흔들림으로 돌진
// 5) CatchDistance 안에 들어오면 얼굴이 카메라 앞까지 들이닥치며 확대 + 비명 → 암전 → 엔딩 루트(OfficeBellboy)
// - 위치 값은 모두 이 액터 기준 상대 위치 (뷰포트 다이아몬드 위젯). 벨보이 발 위치
// - 10초 뒤 연출 중 벨보이는 충돌 / 물리 이동 없이 이 액터가 위치를 직접 옮김 (돌진 경로: 문 안쪽 → 방 가운데 통로(이 액터의 Y줄) → 플레이어)
// - 생존 여부만 저장. 사망 후 다시 하기는 3)의 시점부터
UCLASS()
class LASTCHECKOUT_API ALCOOfficeBellboyEvent : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOOfficeBellboyEvent();

	virtual void Tick(float DeltaSeconds) override;

	// ILCOSaveableActor: bIsEnabled = 아직 생존하지 않음, bIsOpen = 입장 대사를 봄, bIsLocked = 탈출해서 문이 잠김
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 방 전체를 덮는 박스 (입장 감지 + 10초 뒤 방 안에 있는지 판정)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy")
	TObjectPtr<UBoxComponent> RoomBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

	// 잡혔을 때 얼굴을 살짝 비추는 약한 조명 (평소엔 꺼져 있음)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy")
	TObjectPtr<UPointLightComponent> FaceLight;

	// 창밖에 세워 둘 벨보이 (Character 기반 BP, 예: BP_Bellboy_Chaser)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|OfficeBellboy")
	TObjectPtr<ACharacter> Bellboy;


	// ---------- 창밖에서 지켜보기 ----------
	// 벨보이는 레벨에 놓인 자리에 그대로 서 있음. 머리가 먼저 플레이어를 따라 돌고 몸은 천천히 따라 돎

	// 몸을 플레이어 쪽으로 돌리는 속도 (작을수록 고개만 돌아감)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "0.0"))
	float BodyTurnSpeed = 1.2f;

	// 입장 후 뛰어가기 전에 방을 나가면 벨보이가 이 자리(창밖 왼쪽, 방 안에서 안 보이는 곳)로 천천히 걸어가 사라지고,
	// 다시 방 앞에 오면 여기서 원래 자리로 천천히 걸어옴
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (MakeEditWidget = true))
	FVector AwayPoint = FVector(-829.f, 600.f, -147.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "50.0", Units = "cm/s"))
	float AwayWalkSpeed = 140.f;

	// 방 박스 밖으로 이만큼 나가면 걸어가기 시작 (ReturnMargin보다 커야 왔다 갔다 하지 않음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "0.0", Units = "cm"))
	float LeaveMargin = 150.f;

	// 방 박스 바깥 이 거리 안으로 다시 다가오면 걸어옴 (문 앞)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "0.0", Units = "cm"))
	float ReturnMargin = 50.f;

	// 첫 등장에만 사용하는 열린 출입문 주변 거리.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "0.0", Units = "cm"))
	float FirstDoorApproachDistance = 150.f;

	// 입장 대사 중 몸을 돌리는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Watch", meta = (ClampMin = "0.1"))
	float StareTurnSpeed = 4.f;

	// ---------- 뛰어가서 사라짐 ----------

	// 이 줄(X)을 넘어 창가 쪽(-X)으로 오면 벨보이가 뛰어감 (Y / Z는 쓰지 않음). 회의 테이블 창가 쪽 1/3 지점
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Run", meta = (MakeEditWidget = true))
	FVector RunTriggerLine = FVector(-403.f, 0.f, -144.f);

	// 카메라 정면과 벨보이 방향의 각도가 이 안이어야 뛰어감 (벨보이가 화면에 보일 때만)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Run", meta = (ClampMin = "5.0", ClampMax = "90.0", Units = "deg"))
	float RunTriggerViewAngle = 35.f;

	// 벨보이가 뛰어가 사라질 곳 (창밖 왼쪽)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Run", meta = (MakeEditWidget = true))
	FVector RunEndPoint = FVector(-850.f, 900.f, -147.f);

	// 뛰어가는 속도 (BS_Bellboy_Chase의 달리기 샘플이 450)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Run", meta = (ClampMin = "100.0", Units = "cm/s"))
	float RunSpeed = 420.f;

	// 도착하지 못해도 이 시간이 지나면 사라짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Run", meta = (ClampMin = "0.5", Units = "s"))
	float MaxRunTime = 4.f;

	// ---------- 10초 뒤 ----------

	// 뛰어간 대사가 끝난 뒤 판정까지 시간 (이 안에 방을 나가면 생존)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "1.0", Units = "s"))
	float EscapeSeconds = 10.f;

	// 벨보이가 걸어오기 시작할 곳 (문 오른쪽 복도, 보이지 않는 곳)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (MakeEditWidget = true))
	FVector WalkStartPoint = FVector(843.f, 393.f, -144.f);

	// 문 바로 바깥 (여기서 문을 엶)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (MakeEditWidget = true))
	FVector DoorEntryPoint = FVector(843.f, 113.f, -144.f);

	// 문 안쪽 (여기까지 들어와서 문을 닫고 잠금)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (MakeEditWidget = true))
	FVector DoorInsidePoint = FVector(583.f, 113.f, -144.f);

	// 사무실 문. 비우면 DoorEntryPoint에서 DoorSearchRadius 안의 가장 가까운 문
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door")
	TObjectPtr<ALCOOpenableBase> Door;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "50.0", Units = "cm"))
	float DoorSearchRadius = 300.f;

	// 천천히 걸어오는 속도 (WalkStartPoint → 문까지 약 2초)
	// BS_Bellboy_Chase의 걷기 샘플이 140이라 140이면 발이 미끄러지지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "50.0", Units = "cm/s"))
	float WalkSpeed = 140.f;

	// 문을 연 뒤 걸어 들어가기까지 기다리는 시간 (문 열리는 애니메이션)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "0.0", Units = "s"))
	float DoorOpenWaitSeconds = 1.1f;

	// 들어와서 문 쪽으로 돌아선 뒤 문을 닫기까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "0.0", Units = "s"))
	float CloseDelaySeconds = 0.5f;

	// 문을 닫고 잠그기까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "0.0", Units = "s"))
	float LockDelaySeconds = 0.8f;

	// 잠근 뒤 플레이어 쪽으로 돌아서 대사하기까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Door", meta = (ClampMin = "0.0", Units = "s"))
	float TalkDelaySeconds = 0.9f;

	// ---------- 돌진 ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Charge", meta = (ClampMin = "100.0", Units = "cm/s"))
	float ChargeSpeed = 1150.f;

	// 달릴 때 애니메이션 배속 (클수록 팔다리가 기괴하게 빨라짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Charge", meta = (ClampMin = "0.5"))
	float ChargeAnimRate = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Charge", meta = (ClampMin = "50.0", Units = "cm"))
	float CatchDistance = 150.f;

	// 화면 흔들림 세기 (0이면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Charge", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ShakeScale = 1.f;

	// 돌진 중 줄어드는 시야각 (0이면 그대로)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Charge", meta = (ClampMin = "0.0"))
	float ChargeZoomFOV = 12.f;

	// ---------- 사망 (얼굴 확대) ----------

	// 잡힐 때 줄어드는 시야각 (클수록 얼굴이 크게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.0"))
	float CatchZoomFOV = 55.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.1"))
	float CatchZoomSpeed = 16.f;

	// 잡히는 순간 벨보이 얼굴이 나타나는 거리 (여기서 CatchFaceDistance까지 들이닥침)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "20.0", Units = "cm"))
	float CatchStartDistance = 150.f;

	// 잡힐 때 벨보이 얼굴이 카메라 앞 이 거리까지 들이닥침
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "20.0", Units = "cm"))
	float CatchFaceDistance = 55.f;

	// 얼굴이 화면을 채운 채로 있는 시간 (그 뒤 암전)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.0", Units = "s"))
	float CatchHoldSeconds = 0.75f;

	// 얼굴 조명 밝기 (칸델라, 0이면 끔). 카메라 바로 앞 살짝 위에서 얼굴 쪽을 비춤
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.0", Units = "cd"))
	float FaceLightIntensity = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death")
	FLinearColor FaceLightColor = FLinearColor(1.f, 0.9f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.0", Units = "s"))
	float FadeSeconds = 0.06f;

	// 사망 화면이 뜬 뒤 다음 입력을 받기까지의 최소 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Death", meta = (ClampMin = "0.0", Units = "s"))
	float HoldBlackSeconds = 2.f;

	// ---------- 소리 ----------

	// 벨보이 위치에서 나는 발소리 (3D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound")
	TObjectPtr<USoundBase> FootstepSound;

	// 천천히 걸을 때 발소리 간격
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound", meta = (ClampMin = "0.05", Units = "s"))
	float WalkStepInterval = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound", meta = (ClampMin = "0.05", Units = "s"))
	float ChargeStepInterval = 0.11f;

	// 문 여닫는 소리는 문 BP가 애니메이션에 맞춰 냄. 여기는 잠그는 소리만 (문 위치, 3D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound")
	TObjectPtr<USoundBase> DoorLockSound;

	// 달려들기 시작할 때 화면 전체 (2D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound")
	TObjectPtr<USoundBase> ChargeStingerSound;

	// 잡히는 순간 화면 전체 (2D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound")
	TObjectPtr<USoundBase> CatchSound;

	// 방을 나갔을 때 문이 이미 닫혀 있으면 대신 나는 쾅 소리 (열려 있으면 문 BP의 닫힘 소리)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Sound")
	TObjectPtr<USoundBase> EscapeSlamSound;

	// ---------- 돌진 중 조명 깜빡임 ----------

	// 방 안(RoomBox, 위로 FlickerExtraHeight 더) 조명이 돌진하는 동안 깜빡임 (Static 조명은 바꿀 수 없어 제외)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Flicker")
	bool bFlickerLights = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Flicker", meta = (ClampMin = "0.0", Units = "cm"))
	float FlickerExtraHeight = 300.f;

	// 깜빡이는 간격 (이 범위에서 무작위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Flicker", meta = (ClampMin = "0.01", Units = "s"))
	FVector2D FlickerInterval = FVector2D(0.04f, 0.14f);

	// 켜져 있을 확률 (낮을수록 어두운 시간이 김)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Flicker", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlickerOnChance = 0.5f;

	// 잡히는 순간 방 조명을 모두 끔 (얼굴 조명만 남음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Flicker")
	bool bLightsOffOnCatch = true;

	// ---------- 탈출 (10초 안에 방을 나감) ----------

	// 문이 쾅 닫힌 뒤 잠김. 열쇠로도 열리지 않고, 상호작용하면 DoorLockedNode 나레이션 (덜컹 소리는 문 BP의 잠김 피드백)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Escape")
	bool bLockDoorOnEscape = true;

	// 문이 닫힌 뒤 대사까지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Escape", meta = (ClampMin = "0.0", Units = "s"))
	float EscapeLineDelay = 1.4f;

	// 문이 닫히기 시작한 뒤 잠기는 소리까지 (문 닫힘 애니메이션 뒤)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Escape", meta = (ClampMin = "0.0", Units = "s"))
	float EscapeLockSoundDelay = 0.9f;

	// 방 박스 밖으로 이만큼 더 나가면 바로 문이 닫힘 (문짝이 플레이어에 걸리지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Escape", meta = (ClampMin = "0.0", Units = "cm"))
	float EscapeClearDistance = 100.f;

	// ---------- 대화 (DialogueFlow_<DialogueID>.csv) ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName DialogueID = TEXT("Office");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName EntryNode = TEXT("OFFICE_BELLBOY_ENTRY_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName RunNode = TEXT("OFFICE_BELLBOY_RUN_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName CaughtNode = TEXT("OFFICE_BELLBOY_CAUGHT_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue", meta = (ClampMin = "0.5", Units = "s"))
	float CaughtLineSeconds = 2.2f;

	// 탈출 후 주인공 대사 (화면 아래 자막, 이동 가능). 행이 없으면 대사 없이 끝
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName EscapeNode = TEXT("OFFICE_BELLBOY_ESCAPE_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue", meta = (ClampMin = "0.5", Units = "s"))
	float EscapeLineSeconds = 3.f;

	// 탈출 후 잠긴 문을 열려고 할 때 나레이션
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue")
	FName DoorLockedNode = TEXT("OFFICE_DOOR_LOCKED_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|OfficeBellboy|Dialogue", meta = (ClampMin = "0.5", Units = "s"))
	float DoorLockedLineSeconds = 2.f;

private:
	enum class EPhase : uint8
	{
		Staring,
		Leaving,
		Away,
		Returning,
		EntryTalk,
		Running,
		RunTalk,
		Waiting,
		Walking,
		OpeningDoor,
		WalkIn,
		ClosingDoor,
		Talking,
		Charging,
		Dead,
		Done
	};

	UFUNCTION()
	void HandleLockedDoorInteracted(ULCOInteractComponent* Component, AActor* Interactor);

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	void StartEntryTalk();
	void BeginEntryTalk();
	bool IsNearOpenEntry(float Distance) const;
	bool ShouldStartRun() const;
	void PlayEscapeLockSound();
	void TickWatch(float DeltaSeconds);
	void BeginRun();
	void BeginLeave();
	void BeginReturn(bool bFromHidden);
	void ArriveHome();
	void EndRun();
	void EscapeTimeUp();
	void ArriveDoor();
	void BeginWalkIn();
	void CloseDoor();
	void LockDoor();
	void SayCaughtLine();
	void BeginCharge();
	void TickCharge(float DeltaSeconds);
	void Catch();
	void ShowDeathScreen();
	void Finish();
	void SlamDoorOnEscape();
	void SayEscapeLine();
	// 탈출 후 문: 열쇠로 열리지 않게 하고 상호작용을 받음 (저장에서 불러올 때도)
	void ApplyEscapedDoor(bool bBind);
	void StartFlicker();
	void StepFlicker();
	void StopFlicker(bool bRestore);
	void PlayFootstep();
	void StopBellboy();
	FVector GetBellboyHead() const;
	void PlayDoorSound(USoundBase* Sound, float Volume) const;

	bool StartTalk(FName Node);
	void SetBellboyActive(bool bActive);
	void SetBellboyGhost(bool bGhost);
	void SetBellboySpeed(float Speed, float AnimRate);
	void SetBellboyHeadLook(AActor* Target);
	void FaceBellboy(const FVector& Target, float DeltaSeconds, float Speed);
	void PlaceBellboy(const FVector& FootLocation);
	// 목표 쪽으로 한 틱 이동. 도착하면 true
	bool MoveBellboyToward(const FVector& Target, float AcceptRadius, bool bFaceMove = true);
	void SetShake(float Strength, float KickAmount = 0.f);
	void ClearShake();
	FVector PointWorld(const FVector& Relative) const;
	// Margin만큼 방 박스를 넓혀서 판정
	bool IsPlayerInRoom(float Margin = 0.f) const;
	void PlayerEscaped();
	ALCOOpenableBase* FindDoor(const FVector& EntryLocation) const;
	ACharacter* GetPlayer() const;
	ULCODialogueSubsystem* GetDialogue() const;

	EPhase Phase = EPhase::Away;
	bool bEntrySeen = false;
	bool bCompleted = false;
	bool bEscaped = false;
	float PhaseElapsed = 0.f;


	TArray<FVector> ChargePath;
	float BellboySpeed = 0.f;
	FVector HomeLocation = FVector::ZeroVector;

	struct FFlickerLight
	{
		TWeakObjectPtr<ULightComponent> Light;
		float Intensity = 0.f;
	};
	TArray<FFlickerLight> FlickerLights;
	FTimerHandle FlickerTimer;
	bool bGhost = false;

	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogue;
	TWeakObjectPtr<ULCOOfficeChargeShake> Shake;
	FTimerHandle EscapeTimer;
	FTimerHandle EscapeLineTimer;
	FTimerHandle StepTimer;
	FTimerHandle SequenceTimer;
	TWeakObjectPtr<ALCOOpenableBase> ApproachDoor;
	TWeakObjectPtr<ALCOOpenableBase> ActiveDoor;
	FVector CatchCameraLocation = FVector::ZeroVector;
	FTimerHandle EndingTimer;
};
