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
};
