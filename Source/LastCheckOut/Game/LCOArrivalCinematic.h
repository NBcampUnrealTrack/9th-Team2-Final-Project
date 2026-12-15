#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOArrivalCinematic.generated.h"

class APlayerController;

class ULevelSequence;
class ULevelSequencePlayer;
class ALevelSequenceActor;
class ACameraActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOArrivalCinematicEvent);

// 야외맵 도착 연출 (야외맵에 1개 배치, 택시 인트로 액터의 Arrival Cinematic에 연결)
// 1. 시퀀스 A (터널에서 나오는 택시를 따라감, 끝에 페이드 아웃)
// 2. 시퀀스 B 첫 프레임 (본관 정면)으로 페이드 인
// - bDialogueAfterPullBack 켜짐 (기본): 바로 시퀀스 B 재생 → 끝나면 1인칭 → 택시 기사 대화 (OnReadyForDialogue) → 마지막 대사 → 잠금 해제
// - 꺼짐: 택시 기사 대화 시작 → PullBackStartNode 대사를 넘기면 시퀀스 B 재생 → B 끝 + 대화 끝 → 1인칭 → 마지막 대사
// - 시퀀스에는 Camera Cuts 트랙 필요. B의 마지막 카메라는 주인공 눈 위치 · 본관 방향에 맞추면 전환이 자연스러움
UCLASS()
class LASTCHECKOUT_API ALCOArrivalCinematic : public AActor
{
	GENERATED_BODY()

public:
	ALCOArrivalCinematic();

	// Start before arrival fade-in; optionally require the pull-back shot before dialogue.
	void StartCinematic(bool bRequirePullBackBeforeDialogue = false);

	// Camera transition is ready for dialogue; the caller may still be waiting for its caption.
	UPROPERTY(BlueprintAssignable, Category = "LCO|ArrivalCinematic")
	FOnLCOArrivalCinematicEvent OnReadyForDialogue;

	// Fired when the pull-back shot actually resumes playback, not when its first frame is prepared.
	UPROPERTY(BlueprintAssignable, Category = "LCO|ArrivalCinematic")
	FOnLCOArrivalCinematicEvent OnPullBackStarted;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 터널 장면 (택시 + 카메라 + 끝에 페이드 아웃)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	TObjectPtr<ULevelSequence> TunnelSequence;

	// 본관 후진 장면 (첫 프레임 = 본관 정면, 마지막 = 주인공 눈 위치)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	TObjectPtr<ULevelSequence> PullBackSequence;

	// 켜면 본관 화면 후 바로 뒤로 빠짐 → 1인칭이 된 뒤 택시 기사 대화. 끄면 대화 도중(PullBackStartNode)에 뒤로 빠짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	bool bDialogueAfterPullBack = true;

	// 본관 화면 페이드 인 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic", meta = (ClampMin = "0.0", Units = "s"))
	float HotelFadeInDuration = 1.5f;

	// 택시 기사 대화 ID / 이 대사를 넘기면 후진 시작 (bDialogueAfterPullBack이 꺼져 있을 때만)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	FName TaxiDialogueID = TEXT("TaxiDriver");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	FName PullBackStartNode = TEXT("ARRIVAL_01_04");

	// 1인칭으로 넘어가는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic", meta = (ClampMin = "0.0", Units = "s"))
	float FirstPersonBlendTime = 0.5f;

	// 1인칭 시점 방향을 마지막 카메라 방향에 맞춤 (전환이 덜 튐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	bool bMatchControlRotation = true;

	// 1인칭이 된 뒤 대사 ("이제 조사를 시작할 시간이다.")
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	FName EndDialogueID = TEXT("ArrivalStart");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|ArrivalCinematic")
	FName EndDialogueNode = TEXT("FIRST_01");

private:
	TWeakObjectPtr<APlayerController> LockedPlayerController;
	UFUNCTION()
	void HandleTunnelFinished();

	UFUNCTION()
	void HandlePullBackFinished();

	UFUNCTION()
	void HandleDialogueNodeConfirmed(FName DialogueID, FName NodeID);

	UFUNCTION()
	void HandleDialogueFinished(FName DialogueID, bool bCompletedNormally);

	void ShowHotelShot();
	void HandleHotelFadedIn();
	void StartPullBack();
	void NotifyReadyForDialogue();
	void TryBlendToFirstPerson();
	void BeginBlend();
	void FinishBlend();
	void StartEndDialogue();
	void FinishCinematic();

	void SetPlayerLocked(bool bLocked);
	void SetHUDHidden(bool bHideHUD) const;

	ULevelSequencePlayer* CreatePlayer(ULevelSequence* Sequence, TObjectPtr<ALevelSequenceActor>& OutActor);

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> TunnelPlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> TunnelActor;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> PullBackPlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> PullBackActor;

	// 1인칭 블렌드용 임시 카메라 (마지막 시퀀스 카메라 위치)
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> BlendCamera;

	bool bStarted = false;
	bool bPlayDialogueAfterPullBack = true;
	bool bPullBackStarted = false;
	bool bPullBackFinished = false;
	bool bTaxiDialogueFinished = false;
	bool bBlendStarted = false;
	bool bEndDialogueStarted = false;
	// 택시 대화 안에서 마지막 대사(TaxiEndLineNode)까지 이어서 나왔으면 따로 끝 대사를 띄우지 않음
	// (대화창이 닫혔다 다시 열리는 사이 틈이 없게)
	bool bTaxiShowedEndLine = false;
	FName TaxiEndLineNode = TEXT("ARRIVAL_01_06");
	bool bPlayerLocked = false;

	FTimerHandle StepTimer;
};
