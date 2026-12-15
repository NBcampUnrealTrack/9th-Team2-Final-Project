#include "Game/LCONotebookEntryDialogueTrigger.h"

#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Player/LCOPlayerController.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStorySubsystem.h"
#include "TimerManager.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
#include "UObject/ConstructorHelpers.h"

ALCONotebookEntryDialogueTrigger::ALCONotebookEntryDialogueTrigger()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

#if WITH_EDITORONLY_DATA
	EditorSprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("EditorSprite"));
	if (EditorSprite)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Icon(TEXT("/Engine/EditorResources/S_TargetPoint.S_TargetPoint"));
		if (Icon.Succeeded()) EditorSprite->SetSprite(Icon.Get());
		EditorSprite->SetupAttachment(RootComponent);
		EditorSprite->SetHiddenInGame(true);
		EditorSprite->bIsScreenSizeScaled = true;
	}
#endif
}

void ALCONotebookEntryDialogueTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (RequiredNotebookEntry.IsNone() || DialogueID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotebookEntryDialogueTrigger] %s: RequiredNotebookEntry / DialogueID must be configured"), *GetName());
		return;
	}
	if (IsOnceFlagSet()) return;
	UGameInstance* GameInstance = GetGameInstance();
	ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	if (Notebook)
	{
		BoundNotebook = Notebook;
		// Subscribe only. Do not schedule anything for entries already present at BeginPlay.
		// RestoreEntries broadcasts OnNotebookChanged, not OnNotebookEntryAdded.
		Notebook->OnNotebookEntryAdded.AddUniqueDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}
}

void ALCONotebookEntryDialogueTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULCONotebookSubsystem* Notebook = BoundNotebook.Get())
	{
		Notebook->OnNotebookEntryAdded.RemoveDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}
	BoundNotebook.Reset();
	FinishWaiting();
	Super::EndPlay(EndPlayReason);
}

bool ALCONotebookEntryDialogueTrigger::IsOnceFlagSet() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return !OnceStateFlag.IsNone() && Story && Story->HasStateFlag(OnceStateFlag);
}

void ALCONotebookEntryDialogueTrigger::HandleNotebookEntryAdded(const FLCONotebookEntry& Entry)
{
	if (Entry.EntryID != RequiredNotebookEntry || bPending || bHasPlayed || IsOnceFlagSet()) return;
	bPending = true;
	BeginInputRestriction();
	BeginAutoExitCamera();
	if (Delay > 0.f)
	{
		GetWorldTimerManager().SetTimer(DialogueTimer, this, &ThisClass::TryPlayDialogue, Delay, false);
	}
	else
	{
		DialogueTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::TryPlayDialogue);
	}
}

void ALCONotebookEntryDialogueTrigger::RetryWhenReady()
{
	GetWorldTimerManager().SetTimer(DialogueTimer, this, &ThisClass::TryPlayDialogue, 0.25f, false);
}

void ALCONotebookEntryDialogueTrigger::TryPlayDialogue()
{
	if (!bPending) return;
	const ULCONotebookSubsystem* Notebook = BoundNotebook.Get();
	if (bHasPlayed || IsOnceFlagSet() || !Notebook || !Notebook->HasEntry(RequiredNotebookEntry))
	{
		FinishWaiting();
		return;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!PC || !PC->GetPawn() || !Dialogue || UGameplayStatics::IsGamePaused(this) || PC->bShowMouseCursor || Dialogue->IsDialogueActive())
	{
		RetryWhenReady();
		return;
	}
	const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>();
	const ULCOCameraUIWidget* CameraWidget = CameraUI ? CameraUI->GetCameraUIWidget() : nullptr;
	if (bAutoExitCameraPending || (CameraWidget && CameraWidget->IsCameraMode()))
	{
		RetryWhenReady();
		return;
	}

	// Evaluate optional conditions at playback time, after any UI wait.
	if (!Condition.IsMet(this))
	{
		FinishWaiting();
		return;
	}

	if (TryStartCombinePractice(*Dialogue))
	{
		return;
	}
	const bool bStarted = Dialogue->StartDialogue(DialogueID, DialogueStartNode, UGameplayStatics::GetPlayerPawn(this, 0));
	FinishWaiting();
	if (!bStarted)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotebookEntryDialogueTrigger] %s: Could not start %s / %s"),
			*GetName(), *DialogueID.ToString(), *DialogueStartNode.ToString());
		return;
	}
	bHasPlayed = true;
	if (!OnceStateFlag.IsNone())
	{
		if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>()) Story->SetStateFlag(OnceStateFlag);
	}
}

bool ALCONotebookEntryDialogueTrigger::TryStartCombinePractice(ULCODialogueSubsystem& Dialogue)
{
	if (bPracticeDone || PracticeResultEntry.IsNone()) return false;
	const ULCONotebookSubsystem* Notebook = BoundNotebook.Get();
	if (!Notebook || Notebook->HasEntry(PracticeResultEntry)) return false;

	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ULCOTutorialSubsystem* Tutorials = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
	if (!Pawn || !Tutorials) return false;

	if (RequiredNotebookEntry == FName(TEXT("E02")) && !bCombineIntroAttempted)
	{
		bCombineIntroAttempted = true;
		if (Dialogue.StartDialogue(FName(TEXT("Outdoor")), FName(TEXT("OUTDOOR_COMBINE_INTRO_01")), Pawn))
		{
			// TryPlayDialogue waits until the dialogue UI has closed before starting practice.
			RetryWhenReady();
			return true;
		}
	}

	// 연습 중에는 수첩(J)을 써야 하므로 입력 제한을 풂
	FinishWaiting();
	const FVector Center = IsValid(PracticeCenter) ? PracticeCenter->GetActorLocation() : Pawn->GetActorLocation();
	Tutorials->StartCombinePractice(Pawn, Center, PracticeRadius,
		PracticeEntryA, PracticeEntryB.IsNone() ? RequiredNotebookEntry : PracticeEntryB, PracticeResultEntry,
		FSimpleDelegate::CreateUObject(this, &ThisClass::HandleCombinePracticeFinished));
	return true;
}

void ALCONotebookEntryDialogueTrigger::HandleCombinePracticeFinished()
{
	bPracticeDone = true;
	if (bHasPlayed || IsOnceFlagSet()) return;

	// 처음과 같은 방식으로 입력을 막고 기다렸다가 대사
	bPending = true;
	BeginInputRestriction();
	if (DelayAfterPractice > 0.f)
	{
		GetWorldTimerManager().SetTimer(DialogueTimer, this, &ThisClass::TryPlayDialogue, DelayAfterPractice, false);
	}
	else
	{
		DialogueTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::TryPlayDialogue);
	}
}

void ALCONotebookEntryDialogueTrigger::BeginInputRestriction()
{
	if (!bRestrictInputWhileWaiting) return;
	ALCOPlayerController* PC = Cast<ALCOPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!PC) return;
	RestrictedController = PC;
	PC->SetActionRestricted(true, this);
	// Separate from the dialogue retry timer; releasing does not cancel the pending dialogue.
	GetWorldTimerManager().SetTimer(InputRestrictionTimer, this, &ThisClass::ReleaseInputRestriction,
		FMath::Max(MaxRestrictTime, 0.01f), false);
}

void ALCONotebookEntryDialogueTrigger::ReleaseInputRestriction()
{
	GetWorldTimerManager().ClearTimer(InputRestrictionTimer);
	if (ALCOPlayerController* PC = RestrictedController.Get()) PC->SetActionRestricted(false, this);
	RestrictedController.Reset();
}

void ALCONotebookEntryDialogueTrigger::BeginAutoExitCamera()
{
	if (!bAutoExitCameraMode) return;
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ULCOQuickSlotComponent* QuickSlot = Pawn ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr;
	if (!QuickSlot || !QuickSlot->IsCameraEquipped()) return;
	PendingCameraQuickSlot = QuickSlot;
	bAutoExitCameraPending = true;
	ULCOCameraCaptureComponent* Capture = Pawn->FindComponentByClass<ULCOCameraCaptureComponent>();
	// Notebook acquisition happens before the asynchronous photo result and its shutter effect.
	bAwaitingPhotoResult = Capture && Capture->IsProcessingCapture();
	if (bAwaitingPhotoResult)
	{
		BoundCapture = Capture;
		Capture->OnPhotoCaptured.AddUniqueDynamic(this, &ThisClass::HandlePhotoCapturedForExit);
	}
	// Never lower the camera inside the acquisition/capture delegate itself.
	GetWorldTimerManager().SetTimer(CameraExitTimer, this, &ThisClass::TryAutoExitCamera, 0.05f, true);
}

void ALCONotebookEntryDialogueTrigger::HandlePhotoCapturedForExit(FName CaptureID, UTexture2D* PhotoImage, FText PhotoTitle, FText PhotoDescription)
{
	if (CaptureID == RequiredNotebookEntry) bAwaitingPhotoResult = false;
}

void ALCONotebookEntryDialogueTrigger::TryAutoExitCamera()
{
	if (!bPending || !PendingCameraQuickSlot.IsValid())
	{
		StopAutoExitCamera();
		return;
	}
	if (bAwaitingPhotoResult || UGameplayStatics::IsGamePaused(this)) return;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	const ULCOCameraUISubsystem* CameraUI = LP ? LP->GetSubsystem<ULCOCameraUISubsystem>() : nullptr;
	const ULCOCameraUIWidget* CameraWidget = CameraUI ? CameraUI->GetCameraUIWidget() : nullptr;
	if (CameraWidget && CameraWidget->IsCaptureFlashPlaying()) return;
	// Normal unequip path also restores character meshes, viewfinder state and animations.
	PendingCameraQuickSlot->SetCameraEquipped(false);
	StopAutoExitCamera();
}

void ALCONotebookEntryDialogueTrigger::StopAutoExitCamera()
{
	GetWorldTimerManager().ClearTimer(CameraExitTimer);
	if (ULCOCameraCaptureComponent* Capture = BoundCapture.Get())
	{
		Capture->OnPhotoCaptured.RemoveDynamic(this, &ThisClass::HandlePhotoCapturedForExit);
	}
	BoundCapture.Reset();
	PendingCameraQuickSlot.Reset();
	bAutoExitCameraPending = false;
	bAwaitingPhotoResult = false;
}

void ALCONotebookEntryDialogueTrigger::FinishWaiting()
{
	bPending = false;
	GetWorldTimerManager().ClearTimer(DialogueTimer);
	StopAutoExitCamera();
	ReleaseInputRestriction();
}
