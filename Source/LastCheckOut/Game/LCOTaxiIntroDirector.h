#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UI/LCOLocationCaptionWidget.h"
#include "LCOTaxiIntroDirector.generated.h"

class USoundBase;
class UAudioComponent;

// 게임 인트로 (택시 맵) 진행 담당 (Taxi 맵에 1개 배치)
// - 로딩 화면이 사라진 뒤 StartDelay 뒤에 택시 기사 대화를 자동으로 시작 (로딩이 없으면 맵 시작 기준)
// - 대화가 정상 완료되면 NextLevel의 NextPlayerStartTag 위치로 이동 (도착 후 자동 저장)
// - 택시 안에서는 플레이어 이동을 막음 (bLockPlayerLook이면 시점 회전도)
// - 호텔 도착 맵: bStartScreenBlack이면 검은 화면 → 페이드 인 → 대화 시작, DepartureSoundNodeID 확인 시 택시 출발 사운드
// - NextLevel이 비어 있으면 대화가 끝날 때 이동 · 시점 잠금 해제
// - DriverLookTarget이 있으면 대사 전에 카메라를 그쪽으로 돌리고 시점 고정 (택시 뒷자리 → 기사)
// - TunnelNodeID 대사가 나오면 TunnelActor를 보이게 하고 택시 쪽으로 이동 (택시가 터널로 들어가는 연출)
UCLASS()
class LASTCHECKOUT_API ALCOTaxiIntroDirector : public AActor
{
	GENERATED_BODY()

public:
	ALCOTaxiIntroDirector();

	// 호텔 도착 페이드 인 (검은 화면 → 장면). BP에서 덮어써서 연출 변경 가능 (대화는 ArrivalFadeInDuration 뒤에 시작)
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "LCO|TaxiIntro")
	void PlayTaxiArrivalFadeIn();

	// 택시 엔진 · 출발 사운드. BP에서 덮어써서 연출 변경 가능
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "LCO|TaxiIntro")
	void PlayTaxiDepartureSound();

	// 페이드 인이 끝난 뒤 도착 브금. BP에서 덮어써서 연출 변경 가능
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "LCO|TaxiIntro")
	void PlayArrivalBGM();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 재생할 대화 (DialogueFlow_<DialogueID>.csv)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	FName DialogueID = TEXT("TaxiDriver");

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	FName StartNodeID = TEXT("FIRST_01_01");

	// 로딩이 끝나고 대화가 시작되기까지 대기 시간
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro", meta = (ClampMin = "0.1", Units = "s"))
	float StartDelay = 1.f;

	// 로딩 화면이 사라질 때까지 기다린 뒤 StartDelay 시작
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	bool bWaitForLoadingScreen = true;

	// 대화가 끝나면 이동할 맵 (Test_Outdoor)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	TSoftObjectPtr<UWorld> NextLevel;

	// 도착할 PlayerStart의 태그
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	FName NextPlayerStartTag = TEXT("TaxiSpawn");

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	bool bAutoSaveOnArrival = true;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	bool bLockPlayerMovement = true;

	// 대화가 끝날 때까지 시점 회전도 막음 (화면 고정)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	bool bLockPlayerLook = false;

	// 인트로를 본 기록 (상태 플래그, 세이브에 저장), 있으면 연출 전체를 건너뜀, 비우면 매번 실행
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro")
	FName PlayedStateFlag;

	// ---------- 호텔 도착 ----------

	// 맵 시작부터 검은 화면 유지 → StartDelay 뒤 페이드 인 → 끝나면 대화 시작
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	bool bStartScreenBlack = false;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0.0", Units = "s"))
	float ArrivalFadeInDuration = 1.5f;

	// 검은 화면에서 대화 전에 보여 줄 위치 자막 (WBP_LocationCaption). 비우면 자막 없음
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	TSubclassOf<ULCOLocationCaptionWidget> LocationCaptionClass;

	// 자막 줄 (UI.csv 키). 시계 줄은 Show Clock 체크
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	TArray<FLCOLocationCaptionLine> LocationCaptionLines;

	// 자막 시계 시작 시각
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0", ClampMax = "23"))
	int32 ClockStartHour = 15;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0", ClampMax = "59"))
	int32 ClockStartMinute = 20;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0", ClampMax = "59"))
	int32 ClockStartSecond = 0;

	// 이 대사를 넘길 때 페이드 인 (검은 화면 위에 대사 표시). 비우면 페이드 인 후 대화 시작
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	FName FadeInNodeID;

	// 페이드 인이 끝나면 재생 (맵을 떠날 때까지 유지, 반복은 사운드 에셋의 Looping)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	TObjectPtr<USoundBase> ArrivalBGM;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0.0"))
	float ArrivalBGMVolume = 1.f;

	// 브금이 작게 시작해서 커지는 시간
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0.0", Units = "s"))
	float ArrivalBGMFadeInTime = 1.f;

	// 이 노드를 확인(다음으로 진행)할 때 택시 출발 사운드
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	FName DepartureSoundNodeID = TEXT("ARRIVAL_01_04");

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival")
	TObjectPtr<USoundBase> TaxiDepartureSound;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Arrival", meta = (ClampMin = "0.0"))
	float DepartureSoundVolume = 1.f;

	// ---------- 좌석 ----------

	// 캐릭터 움직임을 꺼서 좌석에서 미끄러지거나 떨어지지 않게 함
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Seat")
	bool bFreezeCharacter = false;

	// 앉아서 볼 수 있는 각도 제한 (시작 방향 기준)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Seat")
	bool bLimitSeatedLook = false;

	// 시작 방향 기준 좌우로 볼 수 있는 각도
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Seat", meta = (EditCondition = "bLimitSeatedLook", ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float SeatedYawRange = 100.f;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Seat", meta = (EditCondition = "bLimitSeatedLook", ClampMin = "-89.0", ClampMax = "0.0", Units = "deg"))
	float SeatedPitchMin = -30.f;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Seat", meta = (EditCondition = "bLimitSeatedLook", ClampMin = "0.0", ClampMax = "89.0", Units = "deg"))
	float SeatedPitchMax = 20.f;

	// ---------- 기사 쪽으로 카메라 회전 ----------

	// 대사 전에 카메라가 바라볼 대상 (택시 기사 또는 기사 머리 위치의 빈 액터). 비우면 바로 대사 시작
	UPROPERTY(EditInstanceOnly, Category = "LCO|TaxiIntro|LookAtDriver")
	TObjectPtr<AActor> DriverLookTarget;

	// 기사 쪽으로 도는 시간
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|LookAtDriver", meta = (ClampMin = "0.0", Units = "s"))
	float LookAtDriverDuration = 1.f;

	// ---------- 터널 진입 ----------

	// 이 대사가 화면에 나오면 터널 등장 (비우면 사용 안 함)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Tunnel")
	FName TunnelNodeID;

	// 택시 앞쪽(안개 속)에 배치한 터널 액터. Mobility는 Movable이어야 움직임
	UPROPERTY(EditInstanceOnly, Category = "LCO|TaxiIntro|Tunnel")
	TObjectPtr<AActor> TunnelActor;

	// 대사가 나오기 전까지 터널 숨김
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Tunnel")
	bool bHideTunnelUntilTriggered = true;

	// 터널이 움직이는 방향 (월드 기준, 택시 앞 → 뒤)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Tunnel")
	FVector TunnelMoveDirection = FVector(-1.f, 0.f, 0.f);

	// 터널 이동 속도 (cm/s)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Tunnel", meta = (ClampMin = "0.0", Units = "cm/s"))
	float TunnelMoveSpeed = 1500.f;

	// 이만큼 움직이면 멈춤 (택시가 터널 안에 들어간 위치). 0이면 맵을 떠날 때까지 계속 이동
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiIntro|Tunnel", meta = (ClampMin = "0.0", Units = "cm"))
	float TunnelMoveDistance = 0.f;

private:
	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	UFUNCTION()
	void HandleLoadingFinished(bool bSuccess);

	UFUNCTION()
	void HandleDialogueNodeConfirmed(FName ConfirmedDialogueID, FName NodeID);

	UFUNCTION()
	void HandleDialogueNodeEntered(FName EnteredDialogueID, FName NodeID);

	// 터널 보이기 + 이동 시작 / 매 프레임 이동
	void StartTunnelApproach();
	void TickTunnelApproach();

	// 검은 화면이면 (자막 →) 페이드 인 후, 아니면 바로 대화 시작
	void BeginIntroSequence();

	// 자막 이후 진행
	void ContinueIntroSequence();

	UFUNCTION()
	void HandleLocationCaptionFinished();

	// 페이드 인 1회 + 끝나면 브금
	void TriggerArrivalFadeIn();

	// 이동 · 시점 잠금 해제 (NextLevel이 없을 때)
	void UnlockPlayerInput();

	// 이동 · 시점 잠금 (BeginPlay 다음 프레임. PlayerController BeginPlay의 입력 초기화 이후에 걸어야 유지됨)
	void LockPlayerInput();

	// 좌석 각도 제한 적용 / 원래대로
	void ApplySeatedLookLimit();
	void RestoreSeatedLookLimit();

	// 기사 쪽으로 카메라 회전 시작 / 매 프레임 회전 / 끝나면 대사 시작
	void BeginLookAtDriver();
	void TickLookAtDriver();

	void ScheduleIntroDialogue();
	void StartIntroDialogue();
	void TravelToNextLevel();

	FTimerHandle StartDialogueTimerHandle;
	FTimerHandle ArrivalFadeTimerHandle;
	FTimerHandle ArrivalBGMTimerHandle;
	FTimerHandle LockInputTimerHandle;
	FTimerHandle LookAtDriverTimerHandle;
	FTimerHandle TunnelMoveTimerHandle;

	float TunnelMovedDistance = 0.f;
	float TunnelLastMoveTime = 0.f;

	FRotator LookAtStartRotation = FRotator::ZeroRotator;
	float LookAtStartTime = 0.f;

	// 좌석 각도 제한 전 원래 값
	float SavedViewYawMin = 0.f;
	float SavedViewYawMax = 359.999f;
	float SavedViewPitchMin = -89.9f;
	float SavedViewPitchMax = 89.9f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ArrivalBGMComponent;

	UPROPERTY(Transient)
	TObjectPtr<ULCOLocationCaptionWidget> LocationCaptionWidget;

	bool bLocationCaptionShown = false;
	bool bTravelStarted = false;
	bool bArrivalFadePlayed = false;
	bool bDepartureSoundPlayed = false;
	bool bInputLocked = false;

	// 잠금 해제가 이미 요청됨 (다음 프레임 잠금보다 해제가 먼저 오면 잠그지 않음)
	bool bInputUnlockRequested = false;

	bool bLookAtDriverDone = false;
	bool bLookLockedByDriver = false;
	bool bSeatedLookLimited = false;
	bool bCharacterFrozen = false;
	bool bTunnelStarted = false;
};
