#include "Player/LCOPlayerController.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Core/LCONavigationConfig.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedInputComponent.h"
#include "Engine/LocalPlayer.h"
#include "UI/LCODialogueLogWidget.h"
#include "InputKeyEventArgs.h"
#include "Interaction/LCOHidingComponent.h"
#include "UI/LCODialogueSubsystem.h"
#include "InputAction.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/PackageName.h"
#include "Kismet/GameplayStatics.h"

ALCOPlayerController::ALCOPlayerController()
{
	// Avoid ConstructorHelpers' missing-package error while the editor asset has not been created yet.
	if (FPackageName::DoesPackageExist(TEXT("/Game/Characters/Input/IA_Cancel")))
	{
		static ConstructorHelpers::FObjectFinder<UInputAction> CancelAsset(TEXT("/Game/Characters/Input/IA_Cancel.IA_Cancel"));
		if (CancelAsset.Succeeded()) CancelAction = CancelAsset.Object;
	}
	else if (FPackageName::DoesPackageExist(TEXT("/Game/Characters/Player/Input/IA_Cancel")))
	{
		// Retain compatibility with the input asset's current location in this project.
		static ConstructorHelpers::FObjectFinder<UInputAction> PlayerCancelAsset(TEXT("/Game/Characters/Player/Input/IA_Cancel.IA_Cancel"));
		if (PlayerCancelAsset.Succeeded()) CancelAction = PlayerCancelAsset.Object;
	}
	if (!CancelAction) UE_LOG(LogTemp, Warning, TEXT("[LCOPlayerController] IA_Cancel not found; cancel action binding unavailable"));
}

void ALCOPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext)
		{
			// 키 설정(사용자 설정)에 이 IMC의 매핑을 등록 → 키 변경 / 기본값 복원 / 저장 가능
			FModifyContextOptions Options;
			Options.bNotifyUserSettings = true;
			Subsystem->AddMappingContext(DefaultMappingContext, 0, Options);
			FLCONavigationConfig::SetInteractAcceptKey(
				ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Interact"), EKeys::F));
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOPlayerController] DefaultMappingContext is not set"));
		}
	}
	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = MinViewPitch;
		PlayerCameraManager->ViewPitchMax = MaxViewPitch;
	}

	SetUIMode(false);
}

void ALCOPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EIC)
	{
		UE_LOG(LogTemp, Error, TEXT("[LCOPlayerController] EnhancedInputComponent not found"));
		return;
	}

	if (CancelAction)
	{
		EIC->BindAction(CancelAction, ETriggerEvent::Started, this, &ALCOPlayerController::HandleCancel);
	}

	if (InventoryAction)
	{
		EIC->BindAction(InventoryAction, ETriggerEvent::Started, this, &ALCOPlayerController::RequestInventory);
	}

	if (NotebookAction)
	{
		EIC->BindAction(NotebookAction, ETriggerEvent::Started, this, &ALCOPlayerController::RequestNotebook);
	}

	if (OptionsAction)
	{
		EIC->BindAction(OptionsAction, ETriggerEvent::Started, this, &ALCOPlayerController::RequestOptions);
	}
}

bool ALCOPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// 대화 로그 (L): Enhanced Input 컴포넌트는 BindKey를 막아 두어 여기서 직접 처리
	// 게임 입력으로 넘어온 키만 들어옴 (로그 창 / 대화창이 처리한 키는 오지 않음). 일시정지 중에도 불려서 포커스를 잃어도 L로 닫힘
	// L은 키 설정에서 다른 동작에 지정할 수 없게 막음 (ULCOGameSettingsSubsystem::IsKeyBlocked)
	if (Params.Key == EKeys::L && Params.Event == IE_Pressed)
	{
		ToggleDialogueLog();
		return true;
	}

	// Direct B fallback remains available before IA_Cancel is created. Do not double-bind a mapped action.
	if (!CancelAction && Params.Key == EKeys::Gamepad_FaceButton_Right && Params.Event == IE_Pressed)
	{
		HandleCancel();
		// Still forward the physical key so puzzle-view BindKey can receive B in UI mode.
	}
	return Super::InputKey(Params);
}

void ALCOPlayerController::HandleCancel()
{
	if (IsInUIMode() || bShowMouseCursor || UGameplayStatics::IsGamePaused(this) || IsActionRestricted() || IsInPuzzleView()) return;
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (Dialogue && Dialogue->IsDialogueActive()) return;
	if (ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(GetPawn()))
	{
		if (ULCOHidingComponent* Hiding = PlayerCharacter->GetHiding(); Hiding && Hiding->IsHiding())
		{
			Hiding->ExitHiding();
			return;
		}
		if (ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot(); QuickSlot && QuickSlot->IsCameraEquipped())
		{
			QuickSlot->SetCameraEquipped(false);
		}
	}
}

void ALCOPlayerController::ToggleDialogueLog()
{
	if (CloseDialogueLogIfOpen())
	{
		return;
	}

	if (IsDialogueLogBlocked()) return;
	if (!ULCODialogueLogWidget::CanOpenFor(this))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Dialogue log blocked in current state"));
		return;
	}

	if (!DialogueLogWidget)
	{
		TSubclassOf<ULCODialogueLogWidget> WidgetClass = DialogueLogWidgetClass ? DialogueLogWidgetClass : TSubclassOf<ULCODialogueLogWidget>(ULCODialogueLogWidget::StaticClass());
		DialogueLogWidget = CreateWidget<ULCODialogueLogWidget>(this, WidgetClass);
	}
	if (DialogueLogWidget)
	{
		DialogueLogWidget->OpenLog();
	}
}

bool ALCOPlayerController::CloseDialogueLogIfOpen()
{
	if (DialogueLogWidget && DialogueLogWidget->IsLogOpen())
	{
		DialogueLogWidget->CloseLog();
		return true;
	}
	return false;
}

bool ALCOPlayerController::IsDialogueLogOpen() const
{
	return DialogueLogWidget && DialogueLogWidget->IsLogOpen();
}

void ALCOPlayerController::SetUIMode(bool bEnable)
{
	bInUIMode = bEnable;

	if (bEnable)
	{
		// GameAndUI: 메뉴가 열려 있어도 I / J / O 키로 닫을 수 있도록
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
		bShowMouseCursor = true;

		// 이동·시점 차단은 카운트 방식 → UI 모드 몫으로 한 번만 추가 (이미 걸려 있으면 중복으로 쌓지 않음)
		if (!bUIModeInputBlocked)
		{
			SetIgnoreMoveInput(true);
			SetIgnoreLookInput(true);
			bUIModeInputBlocked = true;
		}
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;

		// UI 모드가 건 차단 한 번만 되돌림 → 메뉴를 열기 전의 차단 상태로 복귀
		// (예전에는 Reset으로 전부 풀어서 택시 연출 / 대화 / 공포 연출 등이 건 차단까지 같이 풀렸음)
		if (bUIModeInputBlocked)
		{
			SetIgnoreMoveInput(false);
			SetIgnoreLookInput(false);
			bUIModeInputBlocked = false;
		}
		ULCODialogueSubsystem::ReapplyActiveDialogueInput(this);
	}
}

void ALCOPlayerController::RequestInventory()
{
	if (IsActionRestricted()) return;
	const ULocalPlayer* MenuLocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* ActiveDialogue = MenuLocalPlayer ? MenuLocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (ActiveDialogue && ActiveDialogue->IsDialogueActive()) return;
	// 퍼즐 보기 중에는 무시
	if (IsInPuzzleView())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Inventory ignored (puzzle view)"));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Inventory requested"));
	OnInventoryRequested.Broadcast();
}

void ALCOPlayerController::RequestNotebook()
{
	if (IsActionRestricted()) return;
	const ULocalPlayer* MenuLocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* ActiveDialogue = MenuLocalPlayer ? MenuLocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (ActiveDialogue && ActiveDialogue->IsDialogueActive()) return;
	// 퍼즐 보기 중에는 무시
	if (IsInPuzzleView())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Notebook ignored (puzzle view)"));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Notebook requested"));
	OnNotebookRequested.Broadcast();
}

void ALCOPlayerController::RequestOptions()
{
	// 퍼즐 보기 중에는 일시정지 메뉴 대신 퍼즐에 나가기 전달
	if (IsInPuzzleView())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Puzzle exit requested: %s"), *GetNameSafe(CurrentPuzzleActor.Get()));
		OnPuzzleExitRequested.Broadcast(CurrentPuzzleActor.Get());
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Options requested"));
	OnOptionsRequested.Broadcast();
}

// ---------- 퍼즐 보기 ----------

void ALCOPlayerController::BeginPuzzleView(AActor* PuzzleActor)
{
	if (!IsValid(PuzzleActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPlayerController] BeginPuzzleView: PuzzleActor is null"));
		return;
	}

	CurrentPuzzleActor = PuzzleActor;
	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Puzzle view begin: %s"), *PuzzleActor->GetName());
}

void ALCOPlayerController::EndPuzzleView()
{
	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Puzzle view end: %s"), *GetNameSafe(CurrentPuzzleActor.Get()));
	CurrentPuzzleActor.Reset();
}
void ALCOPlayerController::SetDialogueLogBlocked(bool bBlocked, UObject* Source)
{
	if (!Source) return;
	for (auto It = DialogueLogBlockSources.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
	const TWeakObjectPtr<UObject> WeakSource(Source);
	if (bBlocked) DialogueLogBlockSources.Add(WeakSource);
	else DialogueLogBlockSources.Remove(WeakSource);
}

bool ALCOPlayerController::IsDialogueLogBlocked() const
{
	for (const TWeakObjectPtr<UObject>& BlockSource : DialogueLogBlockSources)
	{
		if (BlockSource.IsValid()) return true;
	}
	return false;
}

void ALCOPlayerController::SetActionRestricted(bool bRestricted, UObject* Source)
{
	if (!Source) return;
	const bool bWasRestricted = IsActionRestricted();
	for (auto It = ActionRestrictionSources.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
	const TWeakObjectPtr<UObject> WeakSource(Source);
	if (bRestricted) ActionRestrictionSources.Add(WeakSource);
	else ActionRestrictionSources.Remove(WeakSource);
	const bool bNowRestricted = IsActionRestricted();
	if (bNowRestricted == bWasRestricted) return;
	if (ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(GetPawn()))
	{
		if (bNowRestricted)
		{
			if (ULCOSenseComponent* Sense = PlayerCharacter->GetSenseComponent()) Sense->CancelSenseHold();
			if (ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot()) QuickSlot->CancelWheel();
		}
		if (ULCOPlayerInteractionComponent* Interaction = PlayerCharacter->GetInteraction()) Interaction->RefreshFocus();
	}
}

bool ALCOPlayerController::IsActionRestricted() const
{
	for (const TWeakObjectPtr<UObject>& Source : ActionRestrictionSources)
	{
		if (Source.IsValid()) return true;
	}
	return false;
}
