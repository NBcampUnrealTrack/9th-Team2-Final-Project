#include "Player/LCOPlayerController.h"
#include "UI/LCOInterfaceVisibilitySubsystem.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Core/LCONavigationConfig.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedInputComponent.h"
#include "Engine/LocalPlayer.h"
#include "UI/LCODialogueLogWidget.h"
#include "UI/LCOMapScreenWidget.h"
#include "UI/LCOPhoneMenuWidget.h"
#include "UI/LCOContainerWidget.h"
#include "UI/LCOPauseMenuWidget.h"
#include "UI/LCOLoadingSubsystem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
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
			// 저장된 키 설정에 M(지도) / L(대화 로그)처럼 고정 키가 다른 동작에 지정돼 있으면 기본 키로 되돌림
			if (ULCOGameSettingsSubsystem* GameSettings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
			{
				GameSettings->ResetBlockedKeyMappings();
			}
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

	// Fixed pause keys are handled in InputKey, including while paused.
	// Do not bind IA_Options: its legacy O mapping must never run in packaged builds.
}

void ALCOPlayerController::AddGamepadLookInput(float Yaw, float Pitch)
{
	if (!IsLookInputIgnored())
	{
		RotationInput.Yaw += Yaw;
		RotationInput.Pitch += Pitch;
	}
}

EMouseCursor::Type ALCOPlayerController::GetMouseCursor() const
{
	const UGameInstance* GI = GetGameInstance();
	const ULCOInterfaceVisibilitySubsystem* Interface = GI ? GI->GetSubsystem<ULCOInterfaceVisibilitySubsystem>() : nullptr;
	return Interface && Interface->ShouldHideGameplayCursor() ? EMouseCursor::None : Super::GetMouseCursor();
}

bool ALCOPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	const ULocalPlayer* InputLocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* WaitingDialogue = InputLocalPlayer ? InputLocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (WaitingDialogue && WaitingDialogue->IsWaitingForExternalInput()) return true;
	const FKey PadPause = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("PadPause"));
	if (Params.Key == EKeys::Escape || Params.Key == PadPause)
	{
		if (Params.Event == IE_Pressed) RequestOptions();
		return true; // Do not forward the same press into IA_Options after lowering the camera.
	}
	if (Params.Key == EKeys::Gamepad_FaceButton_Right && Params.Event == IE_Pressed)
	{
		if (ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(GetPawn()))
		{
			if (ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot(); QuickSlot && QuickSlot->IsUsingGamepadWheel())
			{
				QuickSlot->CancelWheel();
				return true;
			}
		}
	}
	const FKey PadInventory = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("Inventory"));
	const FKey PadNotebook = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("Notebook"));
	if (Params.Key == PadInventory || Params.Key == PadNotebook)
	{
		if (Params.Event == IE_Pressed && !UGameplayStatics::IsGamePaused(this))
		{
			if (Params.Key == PadInventory)
			{
				RequestInventory();
			}
			else
			{
				RequestNotebook();
			}
		}
		return true;
	}
	if (Params.Key == EKeys::O)
	{
#if WITH_EDITOR
		// PIE fallback when Escape is reserved by the editor.
		if (Params.Event == IE_Pressed) RequestOptions();
#endif
		return true;
	}
	// 대화 로그 (L): Enhanced Input 컴포넌트는 BindKey를 막아 두어 여기서 직접 처리
	// 게임 입력으로 넘어온 키만 들어옴 (로그 창 / 대화창이 처리한 키는 오지 않음). 일시정지 중에도 불려서 포커스를 잃어도 L로 닫힘
	// L은 키 설정에서 다른 동작에 지정할 수 없게 막음 (ULCOGameSettingsSubsystem::IsKeyBlocked)
	if (Params.Key == EKeys::L && Params.Event == IE_Pressed)
	{
		ToggleDialogueLog();
		return true;
	}
	// 지도 (M): L과 같은 방식. 지도가 포커스를 잃었을 때도 M으로 닫힘. 키 설정에서 다른 동작에 지정할 수 없게 막음
	if (Params.Key == EKeys::M)
	{
		if (Params.Event == IE_Pressed) ToggleMapScreen();
		return true;
	}
	// 뷰파인더 줌: 마우스 휠 아래 / 십자키 아래 = 줌아웃, 휠 위 / 십자키 위 = 줌인 (뷰파인더 안에서는 지도보다 우선)
	if (Params.Key == EKeys::MouseScrollUp || Params.Key == EKeys::MouseScrollDown
		|| Params.Key == EKeys::Gamepad_DPad_Up || Params.Key == EKeys::Gamepad_DPad_Down)
	{
		ALCOPlayerCharacter* ViewfinderPawn = Cast<ALCOPlayerCharacter>(GetPawn());
		if (ViewfinderPawn && ViewfinderPawn->IsInViewfinder() && !UGameplayStatics::IsGamePaused(this) && !IsMapScreenOpen())
		{
			if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
			{
				const bool bZoomOut = Params.Key == EKeys::MouseScrollDown || Params.Key == EKeys::Gamepad_DPad_Down;
				ViewfinderPawn->AdjustViewfinderZoom(bZoomOut ? 1.f : -1.f);
			}
			return true;
		}
	}
	// 지도 (패드 십자키 위): 닫혀 있을 때 열고, 열린 새 지도에서는 위층으로 이동
	// 열 수 없는 상태(일시정지·메뉴·퍼즐·휴대폰·대화·퀵슬롯 휠 등)에서는 키를 먹지 않고 그대로 넘겨
	// 메뉴나 퍼즐의 위 이동이 그대로 동작함. 키 설정에서 다른 동작에 지정할 수 없게 막음 (CanBindGamepadKey)
	if (Params.Key == EKeys::Gamepad_DPad_Up)
	{
		if (IsMapScreenOpen())
		{
			if (Params.Event == IE_Pressed && !MapScreenWidget->HandleGamepadFloorDirection(-1))
			{
				CloseMapScreenIfOpen();
			}
			return true;
		}
		if (Params.Event == IE_Pressed && ULCOMapScreenWidget::CanOpenFor(this, GetMapScreenWidgetClass()))
		{
			ToggleMapScreen();
			return true;
		}
	}
	if (Params.Key == EKeys::Gamepad_DPad_Down && Params.Event == IE_Pressed && IsMapScreenOpen()
		&& MapScreenWidget->HandleGamepadFloorDirection(1))
	{
		return true;
	}

	if (UGameplayStatics::IsGamePaused(this) && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Params.Key))
	{
		if (Params.Event == IE_Pressed) HandleCancel();
		return true; // IA_Cancel may not tick while paused.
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
	// Fallback when a pause button/settings panel has lost Slate focus.
	TArray<UUserWidget*> PauseWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, PauseWidgets, ULCOPauseMenuWidget::StaticClass(), false);
	for (UUserWidget* Widget : PauseWidgets)
	{
		ULCOPauseMenuWidget* Pause = Cast<ULCOPauseMenuWidget>(Widget);
		if (Pause && Pause->GetOwningPlayer() == this && Pause->HandleCloseInput()) return;
	}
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

void ALCOPlayerController::ToggleMapScreen()
{
	if (CloseMapScreenIfOpen())
	{
		return;
	}

	const TSubclassOf<ULCOMapScreenWidget> WidgetClass = GetMapScreenWidgetClass();
	if (!ULCOMapScreenWidget::CanOpenFor(this, WidgetClass))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Map screen blocked in current state"));
		return;
	}

	if (!MapScreenWidget)
	{
		MapScreenWidget = CreateWidget<ULCOMapScreenWidget>(this, WidgetClass);
	}
	if (MapScreenWidget)
	{
		MapScreenWidget->OpenMap();
	}
}

bool ALCOPlayerController::CloseMapScreenIfOpen()
{
	if (MapScreenWidget && MapScreenWidget->IsMapOpen())
	{
		MapScreenWidget->CloseMap();
		return true;
	}
	return false;
}

bool ALCOPlayerController::IsMapScreenOpen() const
{
	return MapScreenWidget && MapScreenWidget->IsMapOpen();
}

TSubclassOf<ULCOMapScreenWidget> ALCOPlayerController::GetMapScreenWidgetClass() const
{
	return MapScreenWidgetClass ? MapScreenWidgetClass : TSubclassOf<ULCOMapScreenWidget>(ULCOMapScreenWidget::StaticClass());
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

void ALCOPlayerController::ForceCloseInteractiveUI()
{
	// Reuse the immediate, owner-filtered close paths for notebook, inventory, log and containers.
	ULCODialogueSubsystem::CloseMenusForDialogue(this);

	if (IsPhoneMenuOpen())
	{
		TArray<UUserWidget*> PhoneWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, PhoneWidgets, ULCOPhoneMenuWidget::StaticClass(), false);
		for (UUserWidget* Widget : PhoneWidgets)
		{
			ULCOPhoneMenuWidget* PhoneMenu = Cast<ULCOPhoneMenuWidget>(Widget);
			if (IsValid(PhoneMenu) && PhoneMenu->GetOwningPlayer() == this && PhoneMenu->IsInViewport() && PhoneMenu->IsMenuActive())
			{
				PhoneMenu->ClosePhoneMenu();
			}
		}
	}

	if (IsInPuzzleView())
	{
		OnPuzzleExitRequested.Broadcast(CurrentPuzzleActor.Get());
	}

	if (bInUIMode || bUIModeInputBlocked)
	{
		SetUIMode(false);
	}
	// Close paths normally restore GameOnly. Override only if dialogue restoration re-enabled the cursor.
	if (bShowMouseCursor)
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
}

bool ALCOPlayerController::IsPhoneMenuOpen() const
{
	return HasActivePhoneMenu(false);
}

bool ALCOPlayerController::IsPhoneMenuVisible() const
{
	return HasActivePhoneMenu(true);
}

bool ALCOPlayerController::HasActivePhoneMenu(bool bVisibleOnly) const
{
	TArray<UUserWidget*> PhoneWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), PhoneWidgets, ULCOPhoneMenuWidget::StaticClass(), false);
	for (UUserWidget* Widget : PhoneWidgets)
	{
		const ULCOPhoneMenuWidget* PhoneMenu = Cast<ULCOPhoneMenuWidget>(Widget);
		if (PhoneMenu && PhoneMenu->GetOwningPlayer() == this && PhoneMenu->IsInViewport() && PhoneMenu->IsMenuActive()
			&& (!bVisibleOnly || PhoneMenu->IsVisible())) return true;
	}
	return false;
}

bool ALCOPlayerController::IsContainerOpen() const
{
	TArray<UUserWidget*> ContainerWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), ContainerWidgets, ULCOContainerWidget::StaticClass(), false);
	for (UUserWidget* Widget : ContainerWidgets)
	{
		const ULCOContainerWidget* ContainerWidget = Cast<ULCOContainerWidget>(Widget);
		if (ContainerWidget && ContainerWidget->GetOwningPlayer() == this && ContainerWidget->IsInViewport()) return true;
	}
	return false;
}

bool ALCOPlayerController::IsLoadingActive() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLoadingSubsystem* Loading = GameInstance ? GameInstance->GetSubsystem<ULCOLoadingSubsystem>() : nullptr;
	return Loading && Loading->IsLoading();
}

void ALCOPlayerController::RequestInventory()
{
	if (IsActionRestricted() || IsPhoneMenuOpen() || IsLoadingActive()) return;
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
	if (IsActionRestricted() || IsPhoneMenuOpen() || IsLoadingActive()) return;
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
	const ULocalPlayer* InputLocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* WaitingDialogue = InputLocalPlayer ? InputLocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (WaitingDialogue && WaitingDialogue->IsWaitingForExternalInput()) return;
	// 퍼즐 보기 중에는 일시정지 메뉴 대신 퍼즐에 나가기 전달
	if (IsInPuzzleView())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerController] Puzzle exit requested: %s"), *GetNameSafe(CurrentPuzzleActor.Get()));
		OnPuzzleExitRequested.Broadcast(CurrentPuzzleActor.Get());
		return;
	}

	if (!UGameplayStatics::IsGamePaused(this) && !IsInUIMode() && !bShowMouseCursor)
	{
		if (ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(GetPawn()))
		{
			// Keep cancel priority: hiding first, then held camera, then pause.
			if (ULCOHidingComponent* Hiding = PlayerCharacter->GetHiding(); Hiding && Hiding->IsHiding())
			{
				Hiding->ExitHiding();
				return;
			}
			if (ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot(); QuickSlot && QuickSlot->IsCameraEquipped())
			{
				QuickSlot->SetCameraEquipped(false);
				return;
			}
		}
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
