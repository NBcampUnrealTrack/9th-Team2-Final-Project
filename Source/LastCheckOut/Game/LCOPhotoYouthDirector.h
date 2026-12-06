#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Containers/Ticker.h"
#include "LCOPhotoYouthDirector.generated.h"

class ALCOPlayerController;

class ALCONPCBase;
class APawn;
class ULCOViewFocusComponent;
class ULCOPhotoQuestSubsystem;
class ULCODialogueSubsystem;
class USoundBase;

// 1막 서브퀘스트 "보고서용 현장 사진" 시골 청년 연출 (맵에 하나 배치)
// 본관 첫 촬영 / 마지막 촬영 성공 시
// 1. 카메라 내림 + 카메라 사용 금지 + 이동·시점 잠금
// 2. 진행도 독백이 끝나면 청년을 플레이어 뒤로 이동 → 나레이션 대화창 ("뒤에서 누군가 말을 걸어온다.")
// 3. 나레이션을 넘기면 청년 쪽으로 시점 회전 → 다 돌면 청년 대화
// 4. 대화가 끝나면 잠금 해제. 마지막 촬영이면 청년 사진 자동 등록 (본관 7/6)
// - 원래 숨어 있던 청년이면 대화 뒤 멀어지거나 시간이 지나면 (화면 밖일 때) 다시 숨김
// - 대사: DialogueFlow_<DialogueID>.csv (나레이션 노드는 그 줄에서 대화 종료)
UCLASS()
class LASTCHECKOUT_API ALCOPhotoYouthDirector : public AActor
{
	GENERATED_BODY()

public:
	ALCOPhotoYouthDirector();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 연출할 청년. 비우면 맵에서 시골 청년(LCOSigolYouth)을 찾음
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|PhotoYouth")
	TObjectPtr<ALCONPCBase> Youth;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName DialogueID = TEXT("SigolYouth_Photo");

	// 나레이션 노드 (넘기면 회전 시작)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName FirstNarrationNode = TEXT("FIRST_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName SecondNarrationNode = TEXT("SECOND_01");

	// 회전이 끝나면 시작할 청년 대화 노드
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName FirstTalkNode = TEXT("FIRST_02");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName SecondTalkNode = TEXT("SECOND_02");

	// 이 대사에 들어가면 셔터음 ("찰칵.")
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	FName ShutterNode = TEXT("SECOND_08");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth|Dialogue")
	TObjectPtr<USoundBase> ShutterSound;

	// 촬영 성공 후 최소 대기 (진행도 독백이 없어도 이 시간은 기다림)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "0.0", Units = "s"))
	float MinPrepareTime = 0.5f;

	// 독백이 길게 이어져도 이 시간이 지나면 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "1.0", Units = "s"))
	float MaxPrepareTime = 10.f;

	// 플레이어 뒤로 떨어진 거리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "50.0"))
	float BehindDistance = 150.f;

	// 회전 최소 시간 (빨리 돌아도 이 시간은 기다림)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "0.0", Units = "s"))
	float MinTurnTime = 0.5f;

	// 회전이 덜 끝나도 이 시간이 지나면 대화 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "0.5", Units = "s"))
	float MaxTurnTime = 4.f;

	// 시점이 청년과 이 각도 안이면 회전이 끝난 것으로 봄
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "1.0", ClampMax = "45.0"))
	float FacingAngle = 5.f;

	// 원래 숨어 있던 청년: 대화 뒤 이 거리보다 멀어지거나 HideDelay가 지나면 (화면 밖일 때) 다시 숨김
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "100.0"))
	float HideDistance = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth", meta = (ClampMin = "0.0", Units = "s"))
	float HideDelay = 10.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|PhotoYouth")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

private:
	enum class EStep : uint8 { None, Prepare, Narration, Turning, Talking };

	UFUNCTION()
	void HandleFirstMainSpotCaptured();

	UFUNCTION()
	void HandleMainSpotsCompleted();

	UFUNCTION()
	void HandleDialogueNodeEntered(FName InDialogueID, FName NodeID);

	UFUNCTION()
	void HandleDialogueFinished(FName InDialogueID, bool bCompletedNormally);

	void StartEncounter(bool bSecond);
	void TickPrepare();
	bool TickPreparation(float DeltaTime);
	void BeginNarration();
	void BeginTurn();
	void TickTurn();
	void BeginTalk();
	void EndEncounter();
	void TickHide();

	void SetCameraBlocked(bool bBlocked) const;

	ALCONPCBase* ResolveYouth();
	void PlaceYouthBehindPlayer(ALCONPCBase* InYouth, const APawn* PlayerPawn) const;
	bool IsPlayerFacingYouth() const;

	ULCOPhotoQuestSubsystem* GetPhotoQuest() const;
	ULCODialogueSubsystem* GetDialogue() const;

	EStep Step = EStep::None;
	bool bSecondEncounter = false;

	// 연출 전에 청년이 보이던 상태였는지 (숨어 있었으면 끝나고 다시 숨김)
	bool bYouthWasActive = true;
	bool bHidePending = false;

	float StepStartTime = 0.f;
	float HideStartTime = 0.f;

	FTSTicker::FDelegateHandle PreparationTicker;
	double PreparationStartTime = 0.0;
	TWeakObjectPtr<ALCOPlayerController> ActionRestrictionController;
	FTimerHandle StepTimer;
	FTimerHandle HideTimer;
};
