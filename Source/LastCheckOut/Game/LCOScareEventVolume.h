#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "LCOScareEventVolume.generated.h"

class UBoxComponent;
class ALCOScareDoor;
class ALCOOpenableBase;
class USoundBase;
class ULCOViewFocusComponent;
class ULCOInteractComponent;

// 연출 종류
UENUM(BlueprintType)
enum class ELCOScareType : uint8
{
	// 닫힌 문이 살짝 열렸다가 쾅 닫힘
	PeekAndSlam		UMETA(DisplayName = "살짝 열렸다 닫힘"),

	// 살짝 열려 있던 문(bStartAjar)이 쾅 닫힘 (틈으로 엿보던 NPC 연출 등)
	SlamFromAjar	UMETA(DisplayName = "열린 문 쾅 닫힘")
};

// 일반 문(LCOOpenableBase: BP_Door 등)에 할 동작
UENUM(BlueprintType)
enum class ELCOOpenableScareAction : uint8
{
	Open			UMETA(DisplayName = "저절로 열림"),
	Close			UMETA(DisplayName = "저절로 닫힘"),
	OpenThenClose	UMETA(DisplayName = "열렸다 닫힘"),
	CloseAndLock	UMETA(DisplayName = "닫히고 잠김"),
	UnlockAndOpen	UMETA(DisplayName = "잠금 풀리고 열림")
};

// 공포 연출 볼륨: 플레이어가 들어오면 StartDelay 후 지정한 문들에 연출 실행
// - 맵에 배치 후 디테일 패널의 TargetDoors에 연출할 LCOScareDoor를 지정, ScareType으로 연출 선택
// - TargetOpenableDoors: 일반 문(BP_Door 계열)을 지정하면 OpenableAction으로 열기 / 닫기 / 잠그기 (여닫는 속도는 문 BP 애니메이션 그대로)
// - ActorsToHideAfter: 문이 닫힌 뒤 숨길 액터 (문 틈으로 엿보던 NPC 등)
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 LCOWorldStateSubsystem이 저장·복원 (ILCOSaveableActor)
// - bFocusOnDoor: 연출 시 이동 / 시점을 잠그고 시점이 문 쪽으로 천천히 돌아감 (설정은 ViewFocus 컴포넌트)
// - MonologueKeys: 연출 후 하단 자막 독백 (UI.csv 키)
// - DialogueID: 연출 후 대화창 대사 (DialogueFlow_<ID>.csv). 시점 연출 중이면 대화가 끝날 때까지 잠금 유지
// - RequiredInteractedActors: 이 액터(문 등)에 플레이어가 한 번이라도 상호작용한 뒤에만 볼륨이 켜짐
// - PlayerStart를 볼륨 안에 두지 말 것 (시작하자마자 발생함)
UCLASS()
class LASTCHECKOUT_API ALCOScareEventVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOScareEventVolume();

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return bHasTriggered; }

	// ILCOSaveableActor: 발생 여부 저장·복원 (bIsEnabled = 아직 발생 안 함)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// 연출이 시작될 때 (StartDelay 이후). 조명 깜빡임 등 추가 연출을 BP에서 연결 (비워둬도 됨)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnScareTriggered();

	// 일반 문을 연 순간 (추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnOpenableDoorsOpened();

	// 일반 문을 닫은 순간 (추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnOpenableDoorsClosed();

	// 연출 종류
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	ELCOScareType ScareType = ELCOScareType::PeekAndSlam;

	// 연출할 문들
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<ALCOScareDoor>> TargetDoors;

	// 연출할 일반 문 (BP_Door 계열, F로 여닫는 문)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<ALCOOpenableBase>> TargetOpenableDoors;

	// 일반 문에 할 동작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	ELCOOpenableScareAction OpenableAction = ELCOOpenableScareAction::Close;

	// 열렸다 닫힘: 열린 채로 기다리는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s", EditCondition = "OpenableAction == ELCOOpenableScareAction::OpenThenClose"))
	float OpenableHoldTime = 1.f;

	// 열지는 않고 잠금만 풀 일반 문 (연출 후 플레이어가 F로 열 수 있게)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<ALCOOpenableBase>> DoorsToUnlock;

	// 일반 문을 열 때 각 문 위치에서 재생할 소리 (비우면 없음, 문 BP의 기본 소리에 추가로 재생)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USoundBase> DoorOpenSound;

	// 일반 문을 닫을 때 각 문 위치에서 재생할 소리 (비우면 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USoundBase> DoorCloseSound;

	// 이 연출에서 일반 문이 열리는 속도 (1 = 문 BP 기본, 0.3 = 약 3배 느리게). 다 열리면 원래 속도로 돌아감
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Openable", meta = (ClampMin = "0.05", ClampMax = "5.0"))
	float OpenableOpenSpeed = 1.f;

	// 이 연출에서 일반 문이 열리는 정도 (1 = 끝까지, 0.3 = 30%만 살짝 열림)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Openable", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float OpenableOpenRatio = 1.f;

	// 문이 닫힌 뒤 숨길 액터 (문 틈으로 엿보던 NPC 등)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> ActorsToHideAfter;

	// 볼륨에 들어간 뒤 연출 시작까지 기다리는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 0.5f;

	// 연출 시 이동 / 시점 잠금 + 시점이 문 쪽으로 돌아감 (첫 번째 문 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus")
	bool bFocusOnDoor = false;

	// 잠금 유지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus", meta = (ClampMin = "0.1", Units = "s", EditCondition = "bFocusOnDoor"))
	float DoorFocusDuration = 1.5f;

	// 켜면 일반 문이 다 열린 뒤에 시점이 문 쪽으로 돌아감 (그 전에는 이동 · 시점만 잠금)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus", meta = (EditCondition = "bFocusOnDoor"))
	bool bFocusAfterDoorOpened = false;

	// 시점이 돌아가기 전 추가 대기 (문이 다 열린 뒤 기준, Focus After Door Opened가 꺼져 있으면 연출 시작 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus", meta = (ClampMin = "0.0", Units = "s", EditCondition = "bFocusOnDoor"))
	float DoorFocusDelay = 0.f;

	// 연출 후 띄울 대화창 대사 (DialogueFlow_<ID>.csv). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue")
	FName DialogueID;

	// 대화 시작 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue")
	FName DialogueStartNode = TEXT("FIRST_01");

	// 연출 시작 후 대화창이 뜨기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Dialogue", meta = (ClampMin = "0.0", Units = "s"))
	float DialogueDelay = 1.f;

	// 이 액터(문 등)에 플레이어가 한 번이라도 상호작용한 뒤에만 볼륨이 켜짐. 비우면 조건 없음
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare|Condition")
	TArray<TObjectPtr<AActor>> RequiredInteractedActors;

	// 연출 후 띄울 독백 (UI.csv 키, 하단 자막). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Monologue")
	TArray<FName> MonologueKeys;

	// 연출 시작 후 독백이 뜨기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Monologue", meta = (ClampMin = "0.0", Units = "s"))
	float MonologueDelay = 1.f;

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 시점 연출 (회전 속도 / 줌 등은 여기서 조절)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	// StartDelay 후 호출: 문 연출 실행
	void PlayScareOnDoors();

	// 문이 닫혔을 때: ActorsToHideAfter 숨김
	void HandleDoorSlammed(ALCOScareDoor* Door);

	void HideActorsAfter();

	// 일반 문 동작
	void PlayOpenableAction();
	void OpenOpenableDoors();
	void CloseOpenableDoors();

	// 연출 대상 문 중 첫 번째 (시점 연출용)
	AActor* GetFirstTargetDoor() const;

	// 시점 연출 예약 / 시작
	void ScheduleDoorFocus(float Delay);
	void BeginDoorFocus();

	// 일반 문 열림 속도 · 열림 정도 조절 (문 BP의 Timeline 재생 속도를 잠깐 바꿈)
	void TickOpeningDoors();
	void HandleOpeningDoorsFinished();

	struct FOpeningDoorTimeline
	{
		TWeakObjectPtr<class UTimelineComponent> Timeline;
		float OriginalPlayRate = 1.f;
	};
	TArray<FOpeningDoorTimeline> OpeningTimelines;

	FTimerHandle OpeningDoorsTimer;
	FTimerHandle DoorFocusTimer;
	bool bWaitingDoorOpenForFocus = false;
	bool bScareDialogueFinished = false;

	void ShowMonologue();

	FTimerHandle MonologueTimer;

	// 볼륨 발동 (조건 확인 후)
	void TriggerScare();

	// 조건 액터와 상호작용했을 때 볼륨 켜기
	UFUNCTION()
	void HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor);

	// bTriggerIfInside: 켜는 순간 플레이어가 볼륨 안에 있으면 바로 발동 (세이브 복원 시에는 false)
	void ArmVolume(bool bTriggerIfInside = true);

	void StartScareDialogue();

	UFUNCTION()
	void HandleScareDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	FTimerHandle DialogueTimer;

	// 조건 액터와 상호작용해서 볼륨이 켜졌는지 (조건이 없으면 처음부터 true)
	bool bArmed = false;

	FTimerHandle OpenableHoldTimer;

	// 이미 발생했는지 (한 번만 발생)
	bool bHasTriggered = false;

	FTimerHandle StartDelayTimer;
};
