#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/LCOScareTypes.h"
#include "Save/LCOSaveableActor.h"
#include "LCOPassingFigureScare.generated.h"

class ULCOInteractComponent;
class ULCOViewFocusComponent;
class UAnimationAsset;
class USoundBase;
class ALCOPassingFigureScare;
class ALCOSwitch;
class ALCOPropaneLeakEvent;

// 연출이 실제로 시작될 때만 방송 (세이브 불러오기로 "발생함" 상태가 될 때는 방송하지 않음)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOPassingFigureSequenceStarted, ALCOPassingFigureScare*, Scare);

// 공포 연출: 지정한 액터(스탠드 등)를 조사한 뒤 대화가 끝나면, 시점이 이 액터 쪽으로 고정되고
// 검은 형체(FigureActor)가 StartPoint → EndPoint로 빠르게 지나간 뒤 사라짐
// - 액터 위치 = 시점이 바라볼 곳 (형체가 지나가는 길 가운데, 가슴 높이쯤에 두기)
// - StartPoint / EndPoint: 이 액터 기준 상대 위치 (뷰포트의 다이아몬드 위젯으로 조절). 형체 발 위치
// - FigureActor: 시작할 때 자동으로 숨김. 스켈레탈 메시면 RunAnimation을 반복 재생
// - RequiredInteractedActors 중 하나와 상호작용하면 켜지고, bWaitDialogueFinished면 대화창이 닫힌 뒤 시작
// - ArmStateFlag가 켜져도 켜짐 (구역 진입 독백 볼륨의 OnceStateFlag 등). ArmWaitDialogueID 대화가 끝난 뒤 시작
// - DialogueID: 형체가 사라진 뒤 띄울 대화창 대사 (DialogueFlow_<ID>.csv). 대사가 끝날 때까지 시점 잠금 유지
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 유지
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPassingFigureScare : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOPassingFigureScare();
	void SetPropaneInspectionAvailable(bool bAvailable);

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return bHasTriggered; }

	// 시점 고정이 시작되는 순간 (형체는 FigureLeadTime 뒤에 출발). 조명 깜빡임 등 이어지는 연출은 여기에 바인딩
	// 세이브 불러오기(LoadActorState)로 발생함 상태가 될 때는 방송하지 않으므로 이어하기 / 맵 이동 시 다시 실행되지 않음
	UPROPERTY(BlueprintAssignable, Category = "LCO|Scare")
	FOnLCOPassingFigureSequenceStarted OnSequenceStarted;

	// ILCOSaveableActor: bIsEnabled = 아직 발생 안 함, bIsOpen = 조건 액터와 상호작용해서 켜짐
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 형체가 움직이기 시작할 때 (BP에서 추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnFigureStarted();

	// 형체가 사라졌을 때
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnFigureFinished();

	// 이 액터들 중 하나와 상호작용하면 연출 시작 (InspectSpot 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> RequiredInteractedActors;

	// 상호작용으로 열린 대화창이 닫힌 뒤에 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	bool bWaitDialogueFinished = true;

	// 이 상태 플래그가 켜지면 연출 시작 준비 (상호작용 대신 사용 가능. 예: 독백 볼륨의 OnceStateFlag)
	// 맵에 들어올 때 이미 켜져 있으면 지나간 것으로 보고 다시 기다리지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FName ArmStateFlag;

	// ArmStateFlag로 준비된 뒤 이 대화(DialogueFlow_<ID>.csv)가 끝나면 시작. 비우면 지금 열린 대화창만 기다림
	// 독백 볼륨은 플래그를 켠 뒤 시점을 돌리고 나서 대화를 열기 때문에, 그 대화 ID를 넣어야 시점 고정이 겹치지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FName ArmWaitDialogueID;

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FLCOScareCondition Condition;

	// 대화가 닫힌 뒤(또는 상호작용 뒤) 시점 고정까지 기다리는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 0.4f;

	// 지나갈 형체 (검은 마네킹 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare|Figure")
	TObjectPtr<AActor> FigureActor;

	// Switches controlling the room lights turned off by the linked blackout sequence.
	UPROPERTY(EditInstanceOnly, Category = "LCO|Scare|Figure")
	TArray<TObjectPtr<ALCOSwitch>> BlackoutLightSwitches;

	// 형체 출발 위치 (이 액터 기준, 발 위치)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (MakeEditWidget = true))
	FVector StartPoint = FVector(0.f, -300.f, -110.f);

	// 형체 도착 위치 (이 액터 기준, 발 위치)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (MakeEditWidget = true))
	FVector EndPoint = FVector(0.f, 300.f, -110.f);

	// 출발 → 도착까지 걸리는 시간 (작을수록 빠름)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (ClampMin = "0.05", Units = "s"))
	float MoveDuration = 0.55f;

	// 시점이 돌아간 뒤 형체가 출발하기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (ClampMin = "0.0", Units = "s"))
	float FigureLeadTime = 0.7f;

	// 형체가 사라진 뒤 시점 고정을 유지하는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (ClampMin = "0.0", Units = "s"))
	float HoldAfterTime = 0.8f;

	// 형체 회전 보정 (마네킹은 메시 앞이 +Y라서 -90)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure")
	float FigureYawOffset = -90.f;

	// 이동 중 재생할 애니메이션 (달리기 등, 형체가 스켈레탈 메시일 때)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure")
	TObjectPtr<UAnimationAsset> RunAnimation;

	// 애니메이션 재생 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Figure", meta = (ClampMin = "0.1"))
	float RunAnimationRate = 1.3f;

	// 형체가 지나갈 때 형체에서 나는 소리 (발소리 등, 3D). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Sound")
	TObjectPtr<USoundBase> PassSound;

	// 형체가 출발할 때 화면 전체로 나는 효과음 (2D). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Sound")
	TObjectPtr<USoundBase> StingerSound;

	// 시점이 바라볼 곳 (충돌 없음, 게임 중 안 보임)
	// 형체가 사라진 뒤 띄울 대화 ID (DialogueFlow_<ID>.csv). 비우면 대사 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue")
	FName DialogueID;

	// 대화 시작 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue")
	FName DialogueStartNode;

	// 형체가 사라진 뒤 대화창이 뜨기까지 시간 (대사가 있으면 HoldAfterTime 대신 사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue", meta = (ClampMin = "0.0", Units = "s"))
	float DialogueDelay = 0.4f;

	// 시점이 바라볼 곳 (충돌 없음, 게임 중 안 보임)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<class UBoxComponent> FocusPoint;

	// 시점 고정 (회전 속도 / 줌은 여기서 조절)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	UFUNCTION()
	void HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor);

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	UFUNCTION()
	void HandleStateFlagChanged(FName FlagName, bool bIsSet);

	// 조건 확인 후 켜기. 성공하면 true
	bool TryArm(const TCHAR* Reason);
	void BindArmStateFlag(bool bBind);
	void WaitDialogueThenStart(FName WaitDialogueID);
	void BindRequiredActors(bool bBind);
	void CheckDialogueThenStart();
	void BeginSequence();
	void StartFigure();
	void FinishFigure();
	void EndSequence();
	void SetFigureVisible(bool bVisible);
	void ApplyFigureTransform(float Alpha);
	void UnbindDialogue();
	void StartAfterDialogue();

	UFUNCTION()
	void HandleAfterDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	bool bArmed = false;
	bool bHasTriggered = false;
	bool bFigureMoving = false;
	float MoveElapsed = 0.f;

	// 이 대화 ID가 끝날 때만 시작 (None = 아무 대화나)
	FName PendingDialogueID;

	TWeakObjectPtr<class ULCODialogueSubsystem> BoundDialogueSubsystem;
	TWeakObjectPtr<class ULCOStorySubsystem> BoundStorySubsystem;
	TWeakObjectPtr<ALCOPropaneLeakEvent> PropaneLeakEvent;
	FTimerHandle SequenceTimer;
};
