#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/LCOScareTypes.h"
#include "Notebook/LCONotebookTypes.h"
#include "LCONotebookEntryDialogueTrigger.generated.h"

class UBillboardComponent;
class ULCONotebookSubsystem;
class ALCOPlayerController;
class ULCOCameraCaptureComponent;
class ULCODialogueSubsystem;
class ULCOQuickSlotComponent;
class UTexture2D;

// Starts a dialogue after a newly acquired notebook entry; existing/restored entries do not trigger it.
UCLASS()
class LASTCHECKOUT_API ALCONotebookEntryDialogueTrigger : public AActor
{
	GENERATED_BODY()

public:
	ALCONotebookEntryDialogueTrigger();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue")
	FName RequiredNotebookEntry;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue", meta = (ClampMin = "0", Units = "s"))
	float Delay = 1.5f;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|Input")
	bool bRestrictInputWhileWaiting = true;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|Input", meta = (ClampMin = "0.01", Units = "s"))
	float MaxRestrictTime = 10.f;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|Input")
	bool bAutoExitCameraMode = true;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue")
	FName DialogueID;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue")
	FName DialogueStartNode;

	// Saved by the story subsystem; set only after StartDialogue succeeds.
	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue")
	FName OnceStateFlag;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue")
	FLCOScareCondition Condition;

	// ---------- 단서 조합 연습 (대사 전에 수첩에서 단서 조합) ----------
	// 비우면 사용 안 함. 이 추리가 아직 없으면 설정된 대사 전에 조합 연습을 하고,
	// 추리를 만든 뒤 수첩을 닫으면 DelayAfterPractice 뒤 원래 대사 (기다리는 동안 입력 제한은 위와 같음)
	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|CombinePractice")
	FName PracticeResultEntry;

	// 연습에서 안내할 두 단서 (B를 비우면 RequiredNotebookEntry)
	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|CombinePractice")
	FName PracticeEntryA;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|CombinePractice")
	FName PracticeEntryB;

	// 이동 제한 원의 중심 (비우면 연습 시작 때 플레이어 위치)
	UPROPERTY(EditInstanceOnly, Category = "LCO|NotebookEntryDialogue|CombinePractice")
	TObjectPtr<AActor> PracticeCenter;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|CombinePractice", meta = (ClampMin = "100", Units = "cm"))
	float PracticeRadius = 1200.f;

	UPROPERTY(EditAnywhere, Category = "LCO|NotebookEntryDialogue|CombinePractice", meta = (ClampMin = "0", Units = "s"))
	float DelayAfterPractice = 1.f;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> EditorSprite;
#endif

private:
	UFUNCTION()
	void HandleNotebookEntryAdded(const FLCONotebookEntry& Entry);

	void BeginInputRestriction();
	void ReleaseInputRestriction();
	void BeginAutoExitCamera();
	void TryAutoExitCamera();
	void StopAutoExitCamera();
	void FinishWaiting();
	UFUNCTION()
	void HandlePhotoCapturedForExit(FName CaptureID, UTexture2D* PhotoImage, FText PhotoTitle, FText PhotoDescription);

	void TryPlayDialogue();
	void RetryWhenReady();
	bool IsOnceFlagSet() const;
	// Leaves the configured dialogue pending while the intro or practice is running.
	bool TryStartCombinePractice(ULCODialogueSubsystem& Dialogue);
	void HandleCombinePracticeFinished();

	TWeakObjectPtr<ULCONotebookSubsystem> BoundNotebook;
	TWeakObjectPtr<ALCOPlayerController> RestrictedController;
	TWeakObjectPtr<ULCOCameraCaptureComponent> BoundCapture;
	TWeakObjectPtr<ULCOQuickSlotComponent> PendingCameraQuickSlot;
	FTimerHandle InputRestrictionTimer;
	FTimerHandle CameraExitTimer;
	bool bAutoExitCameraPending = false;
	bool bAwaitingPhotoResult = false;
	FTimerHandle DialogueTimer;
	bool bPending = false;
	bool bHasPlayed = false;
	bool bPracticeDone = false;
	bool bCombineIntroAttempted = false;
};
