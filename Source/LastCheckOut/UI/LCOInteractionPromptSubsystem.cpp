#include "UI/LCOInteractionPromptSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/ProgressBar.h"
#include "Components/Widget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/LCOContainer.h"
#include "Interaction/LCODoor.h"
#include "Interaction/LCODrawerContainer.h"
#include "Interaction/LCOInspectSpot.h"
#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOPhone.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "NPC/LCONPCBase.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "Player/LCOStaminaComponent.h"
#include "UI/LCOStaminaBarWidget.h"
#include "UI/LCOQuickKeyHintWidget.h"
#include "TimerManager.h"
#include "UI/LCOInteractionWidget.h"
#include "UI/LCOUIWidgetLookup.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOSenseUISubsystem.h"
#include "UI/LCOSenseWidget.h"
#include "GameFramework/Pawn.h"

void ULCOInteractionPromptSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem())
		{
			LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
			LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
		}

		TryCreateInteractionPrompt(LocalPlayer->GetPlayerController(GetWorld()));
	}

	// 조준점 표시 갱신 (매 프레임, 일시정지 중에도)
	CrosshairTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickCrosshair));
}

void ULCOInteractionPromptSubsystem::Deinitialize()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}

	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	FTSTicker::GetCoreTicker().RemoveTicker(CrosshairTickerHandle);
	CrosshairTickerHandle.Reset();
	CrosshairWidget.Reset();

	CleanupInteractionPrompt();
	UnbindFromPlayerController();

	Super::Deinitialize();
}

void ULCOInteractionPromptSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	CleanupInteractionPrompt();
	UnbindFromPlayerController();
	TryCreateInteractionPrompt(NewPlayerController);
}

void ULCOInteractionPromptSubsystem::NotifyBlockingWidgetVisibilityChanged(UUserWidget* Widget, bool bIsVisible)
{
	if (bIsVisible)
	{
		TrackBlockingWidget(Widget);
	}
	else
	{
		UntrackBlockingWidget(Widget);
	}

	RefreshInteractionPrompt();
}

void ULCOInteractionPromptSubsystem::RefreshInteractionPrompt()
{
	if (!IsValid(InteractionWidget))
	{
		InteractionWidget = FindExistingInteractionWidget(BoundPlayerController.Get());
		if (InteractionWidget)
		{
			InteractionWidget->HideInteraction();
		}
		else
		{
			return;
		}
	}

	ULCOInteractComponent* FocusedComponent = FocusedInteractionComponent.Get();
	AActor* Interactor = nullptr;
	if (APlayerController* PlayerController = BoundPlayerController.Get())
	{
		Interactor = PlayerController->GetPawn();
	}

	if (!IsInteractionPromptSuppressed() && IsValid(FocusedComponent) && FocusedComponent->CanInteract(Interactor))
	{
		InteractionWidget->ShowInteraction(GetPromptText(FocusedComponent, Interactor));
	}
	else
	{
		InteractionWidget->HideInteraction();
	}
}

void ULCOInteractionPromptSubsystem::HandleFocusChanged(ULCOInteractComponent* NewFocus)
{
	BindToFocusedInteractComponent(NewFocus);
	FocusedInteractionComponent = NewFocus;
	RefreshInteractionPrompt();
}

void ULCOInteractionPromptSubsystem::HandleFocusedInteraction(ULCOInteractComponent* Component, AActor* Interactor)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::RefreshInteractionPrompt));
	}
}

void ULCOInteractionPromptSubsystem::HandleLanguageChanged(FName NewLanguage)
{
	RefreshInteractionPrompt();
}

void ULCOInteractionPromptSubsystem::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindToPawn(NewPawn);
	RefreshInteractionPrompt();
	RefreshStaminaBar();
}

void ULCOInteractionPromptSubsystem::HandleStaminaChanged(int32 CurrentStamina, int32 MaxStamina, float Percent)
{
	UpdateStaminaBar(CurrentStamina, MaxStamina, Percent);
}

void ULCOInteractionPromptSubsystem::HandleSprintStateChanged(bool bIsSprinting)
{
	RefreshStaminaBar();
}

void ULCOInteractionPromptSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if ((InteractionWidget && InteractionWidget->GetWorld() == World)
		|| (StaminaBarWidget && StaminaBarWidget->GetWorld() == World)
		|| (QuickKeyHintWidget && QuickKeyHintWidget->GetWorld() == World))
	{
		CleanupInteractionPrompt();
	}

	if (StaminaProgressBar && StaminaProgressBar->GetWorld() == World)
	{
		StaminaProgressBar = nullptr;
	}
	if (BoundPlayerController.IsValid() && BoundPlayerController->GetWorld() == World)
	{
		UnbindFromPlayerController();
	}
}

void ULCOInteractionPromptSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		TryCreateInteractionPrompt(LocalPlayer->GetPlayerController(LoadedWorld));
	}
}

void ULCOInteractionPromptSubsystem::TryCreateInteractionPrompt(APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->IsLocalPlayerController())
	{
		return;
	}

	if (!ShouldCreateInteractionPromptForWorld(PlayerController->GetWorld()))
	{
		return;
	}

	BindToPlayerController(PlayerController);

	if (InteractionWidget && InteractionWidget->GetOwningPlayer() == PlayerController)
	{
		RefreshInteractionPrompt();
		StaminaProgressBar = FindExistingStaminaBar(PlayerController);
		RefreshStaminaBar();
		return;
	}

	InteractionWidget = FindExistingInteractionWidget(PlayerController);
	if (InteractionWidget)
	{
		InteractionWidget->HideInteraction();
		RefreshInteractionPrompt();
	}

	StaminaProgressBar = FindExistingStaminaBar(PlayerController);
	RefreshStaminaBar();
}

void ULCOInteractionPromptSubsystem::CleanupInteractionPrompt()
{
	UnbindFromFocusedInteractComponent();
	UnbindFromInteractionComponent();
	FocusedInteractionComponent.Reset();
	BlockingWidgets.Empty();
	StaminaProgressBar = nullptr;
	LegacyStaminaSearchCooldown = 0.f;
	if (IsValid(StaminaBarWidget)) StaminaBarWidget->RemoveFromParent();
	StaminaBarWidget = nullptr;
	if (IsValid(QuickKeyHintWidget)) QuickKeyHintWidget->RemoveFromParent();
	QuickKeyHintWidget = nullptr;
	StaminaWidgetStatus = TEXT("CleanedUp");

	if (!IsValid(InteractionWidget))
	{
		return;
	}

	InteractionWidget->HideInteraction();
	InteractionWidget = nullptr;
}

ULCOInteractionWidget* ULCOInteractionPromptSubsystem::FindExistingInteractionWidget(APlayerController* PlayerController) const
{
	if (!PlayerController)
	{
		return nullptr;
	}

	// 1) HUD 안에 InteractionWidgetName으로 배치한 위젯
	if (ULCOInteractionWidget* NamedWidget = LCOUIWidgetLookup::FindChildInPlayerWidgets<ULCOInteractionWidget>(PlayerController, HudWidgetName, InteractionWidgetName))
	{
		return NamedWidget;
	}

	// 2) 이름이 달라도 LCOInteractionWidget이면 사용 (WBP 이름을 바꿔도 동작 유지)
	return Cast<ULCOInteractionWidget>(LCOUIWidgetLookup::FindFirstPlayerWidgetOfClass(PlayerController, ULCOInteractionWidget::StaticClass()));
}

void ULCOInteractionPromptSubsystem::BindToPlayerController(APlayerController* PlayerController)
{
	if (BoundPlayerController.Get() == PlayerController)
	{
		BindToPawn(PlayerController ? PlayerController->GetPawn() : nullptr);
		return;
	}

	UnbindFromPlayerController();
	BoundPlayerController = PlayerController;

	if (PlayerController)
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		PlayerController->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		BindToPawn(PlayerController->GetPawn());
	}
}

void ULCOInteractionPromptSubsystem::UnbindFromPlayerController()
{
	if (APlayerController* PlayerController = BoundPlayerController.Get())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}

	BoundPlayerController.Reset();
	UnbindFromInteractionComponent();
	UnbindFromStaminaOwner();
}

void ULCOInteractionPromptSubsystem::BindToPawn(APawn* Pawn)
{
	BindToStaminaOwner(Cast<ALCOPlayerCharacter>(Pawn));

	ULCOPlayerInteractionComponent* InteractionComponent = Pawn ? Pawn->FindComponentByClass<ULCOPlayerInteractionComponent>() : nullptr;
	if (BoundInteractionComponent.Get() == InteractionComponent)
	{
		FocusedInteractionComponent = InteractionComponent ? InteractionComponent->GetFocusedComponent() : nullptr;
		BindToFocusedInteractComponent(FocusedInteractionComponent.Get());
		return;
	}

	UnbindFromInteractionComponent();
	BoundInteractionComponent = InteractionComponent;

	if (InteractionComponent)
	{
		InteractionComponent->OnFocusChanged.RemoveDynamic(this, &ThisClass::HandleFocusChanged);
		InteractionComponent->OnFocusChanged.AddDynamic(this, &ThisClass::HandleFocusChanged);
		FocusedInteractionComponent = InteractionComponent->GetFocusedComponent();
		BindToFocusedInteractComponent(FocusedInteractionComponent.Get());
	}
	else
	{
		UnbindFromFocusedInteractComponent();
		FocusedInteractionComponent.Reset();
	}
}

void ULCOInteractionPromptSubsystem::UnbindFromInteractionComponent()
{
	UnbindFromFocusedInteractComponent();

	if (ULCOPlayerInteractionComponent* InteractionComponent = BoundInteractionComponent.Get())
	{
		InteractionComponent->OnFocusChanged.RemoveDynamic(this, &ThisClass::HandleFocusChanged);
	}

	BoundInteractionComponent.Reset();
}

void ULCOInteractionPromptSubsystem::BindToStaminaOwner(ALCOPlayerCharacter* Character)
{
	ULCOStaminaComponent* StaminaComponent = Character ? Character->GetStamina() : nullptr;
	if (BoundStaminaCharacter.Get() == Character && BoundStaminaComponent.Get() == StaminaComponent)
	{
		return;
	}

	UnbindFromStaminaOwner();

	BoundStaminaCharacter = Character;
	BoundStaminaComponent = StaminaComponent;

	if (Character)
	{
		Character->OnSprintStateChanged.RemoveDynamic(this, &ThisClass::HandleSprintStateChanged);
		Character->OnSprintStateChanged.AddDynamic(this, &ThisClass::HandleSprintStateChanged);
	}

	if (StaminaComponent)
	{
		StaminaComponent->OnStaminaChanged.RemoveDynamic(this, &ThisClass::HandleStaminaChanged);
		StaminaComponent->OnStaminaChanged.AddDynamic(this, &ThisClass::HandleStaminaChanged);
	}
	RefreshStaminaBar();
}

void ULCOInteractionPromptSubsystem::UnbindFromStaminaOwner()
{
	if (ALCOPlayerCharacter* Character = BoundStaminaCharacter.Get())
	{
		Character->OnSprintStateChanged.RemoveDynamic(this, &ThisClass::HandleSprintStateChanged);
	}

	if (ULCOStaminaComponent* StaminaComponent = BoundStaminaComponent.Get())
	{
		StaminaComponent->OnStaminaChanged.RemoveDynamic(this, &ThisClass::HandleStaminaChanged);
	}

	BoundStaminaCharacter.Reset();
	BoundStaminaComponent.Reset();
	if (IsValid(StaminaBarWidget)) StaminaBarWidget->SetStaminaSource(nullptr);
}

void ULCOInteractionPromptSubsystem::BindToFocusedInteractComponent(ULCOInteractComponent* InteractComponent)
{
	if (BoundFocusedInteractComponent.Get() == InteractComponent)
	{
		return;
	}

	UnbindFromFocusedInteractComponent();
	BoundFocusedInteractComponent = InteractComponent;

	if (InteractComponent)
	{
		InteractComponent->OnInteracted.RemoveDynamic(this, &ThisClass::HandleFocusedInteraction);
		InteractComponent->OnInteracted.AddDynamic(this, &ThisClass::HandleFocusedInteraction);
	}
}

void ULCOInteractionPromptSubsystem::UnbindFromFocusedInteractComponent()
{
	if (ULCOInteractComponent* InteractComponent = BoundFocusedInteractComponent.Get())
	{
		InteractComponent->OnInteracted.RemoveDynamic(this, &ThisClass::HandleFocusedInteraction);
	}

	BoundFocusedInteractComponent.Reset();
}

void ULCOInteractionPromptSubsystem::EnsureStaminaBarWidget()
{
	APlayerController* PlayerController = BoundPlayerController.Get();
	if (!PlayerController)
	{
		StaminaWidgetStatus = TEXT("NoController");
		return;
	}
	if (!PlayerController->IsLocalPlayerController() || !ShouldCreateInteractionPromptForWorld(PlayerController->GetWorld()))
	{
		StaminaWidgetStatus = TEXT("ControllerOrWorldNotReady");
		return;
	}
	if (IsValid(StaminaBarWidget) && (StaminaBarWidget->GetOwningPlayer() != PlayerController || StaminaBarWidget->GetWorld() != PlayerController->GetWorld()))
	{
		StaminaBarWidget->RemoveFromParent();
		StaminaBarWidget = nullptr;
	}
	if (!IsValid(StaminaBarWidget))
	{
		StaminaBarWidget = CreateWidget<ULCOStaminaBarWidget>(PlayerController, ULCOStaminaBarWidget::StaticClass());
	}
	if (StaminaBarWidget)
	{
		StaminaBarWidget->SetStaminaSource(BoundStaminaCharacter.Get());
		if (!StaminaBarWidget->IsInViewport())
		{
			const bool bAdded = StaminaBarWidget->AddToPlayerScreen(5);
			StaminaWidgetStatus = bAdded && StaminaBarWidget->IsInViewport() ? TEXT("Added") : TEXT("AddToPlayerScreenFailed");
		}
		else
		{
			StaminaWidgetStatus = TEXT("Ready");
		}
	}
	else
	{
		StaminaWidgetStatus = TEXT("CreateWidgetFailed");
	}
}

void ULCOInteractionPromptSubsystem::EnsureQuickKeyHintWidget()
{
	APlayerController* PlayerController = BoundPlayerController.Get();
	if (!PlayerController || !PlayerController->IsLocalPlayerController() || !ShouldCreateInteractionPromptForWorld(PlayerController->GetWorld()))
	{
		return;
	}
	// 플레이어 캐릭터가 있는 맵에서만 (메인 메뉴 등 제외)
	if (!Cast<ALCOPlayerCharacter>(PlayerController->GetPawn()))
	{
		return;
	}
	if (IsValid(QuickKeyHintWidget) && (QuickKeyHintWidget->GetOwningPlayer() != PlayerController || QuickKeyHintWidget->GetWorld() != PlayerController->GetWorld()))
	{
		QuickKeyHintWidget->RemoveFromParent();
		QuickKeyHintWidget = nullptr;
	}
	if (!IsValid(QuickKeyHintWidget))
	{
		QuickKeyHintWidget = CreateWidget<ULCOQuickKeyHintWidget>(PlayerController, ULCOQuickKeyHintWidget::StaticClass());
	}
	if (QuickKeyHintWidget && !QuickKeyHintWidget->IsInViewport())
	{
		QuickKeyHintWidget->AddToPlayerScreen(5);
	}
}

void ULCOInteractionPromptSubsystem::RefreshStaminaBar()
{
	EnsureStaminaBarWidget();
	if (!IsValid(StaminaProgressBar)) StaminaProgressBar = FindExistingStaminaBar(BoundPlayerController.Get());
	if (IsValid(StaminaProgressBar)) StaminaProgressBar->SetVisibility(ESlateVisibility::Collapsed);
	if (const ULCOStaminaComponent* StaminaComponent = BoundStaminaComponent.Get())
	{
		UpdateStaminaBar(StaminaComponent->GetCurrentStamina(), StaminaComponent->GetMaxStamina(), StaminaComponent->GetStaminaPercent());
	}
}

void ULCOInteractionPromptSubsystem::UpdateStaminaBar(int32 /*CurrentStamina*/, int32 /*MaxStamina*/, float Percent)
{
	EnsureStaminaBarWidget();
	if (!IsValid(StaminaProgressBar)) StaminaProgressBar = FindExistingStaminaBar(BoundPlayerController.Get());
	if (IsValid(StaminaProgressBar)) StaminaProgressBar->SetVisibility(ESlateVisibility::Collapsed);
	if (StaminaBarWidget) StaminaBarWidget->SetStaminaPercent(Percent);
}

UProgressBar* ULCOInteractionPromptSubsystem::FindExistingStaminaBar(APlayerController* PlayerController) const
{
	if (!PlayerController || StaminaProgressBarName.IsNone())
	{
		return nullptr;
	}

	return LCOUIWidgetLookup::FindChildInPlayerWidgets<UProgressBar>(PlayerController, HudWidgetName, StaminaProgressBarName);
}

FText ULCOInteractionPromptSubsystem::GetPromptText(ULCOInteractComponent* FocusedComponent, AActor* Interactor) const
{
	if (!FocusedComponent)
	{
		return FText::GetEmpty();
	}

	ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem();
	AActor* InteractionTarget = FocusedComponent->GetInteractionTarget();
	AActor* FocusedActor = InteractionTarget ? InteractionTarget : FocusedComponent->GetOwner();

	if (const ALCODoor* Door = Cast<ALCODoor>(FocusedActor))
	{
		if (Door->IsLocked())
		{
			return FocusedComponent->GetInteractPrompt(Interactor);
		}
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(Door->IsOpen() ? TEXT("INTERACT_CLOSE_DOOR") : TEXT("INTERACT_OPEN_DOOR"))
			: FocusedComponent->GetInteractPrompt(Interactor);
	}

	if (const ALCODrawerContainer* Drawer = Cast<ALCODrawerContainer>(FocusedActor))
	{
		if (Drawer->IsLocked() || !LocalizationSubsystem)
		{
			return FocusedComponent->GetInteractPrompt(Interactor);
		}
		if (Drawer->IsContentsComponent(FocusedComponent))
		{
			return LocalizationSubsystem->GetUIText(TEXT("INTERACT_EXAMINE"));
		}
		return LocalizationSubsystem->GetUIText(Drawer->IsDrawerOpen() ? TEXT("INTERACT_CLOSE_DRAWER") : TEXT("INTERACT_OPEN_DRAWER"));
	}

	if (const ALCOInspectSpot* Spot = Cast<ALCOInspectSpot>(FocusedActor))
	{
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(Spot->GetPromptKey())
			: FocusedComponent->GetInteractPrompt(Interactor);
	}

	if (const ALCOContainer* Container = Cast<ALCOContainer>(FocusedActor))
	{
		if (Container->IsLocked())
		{
			return FocusedComponent->GetInteractPrompt(Interactor);
		}
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(TEXT("INTERACT_EXAMINE"))
			: FocusedComponent->GetInteractPrompt(Interactor);
	}

	if (Cast<ALCOPhone>(InteractionTarget ? InteractionTarget : FocusedActor))
	{
		if (LocalizationSubsystem)
		{
			const FName TextKey(TEXT("INTERACT_USE_PHONE"));
			const FText LocalizedPrompt = LocalizationSubsystem->GetUIText(TextKey);
			if (!LocalizedPrompt.IsEmpty() && LocalizedPrompt.ToString() != TextKey.ToString()) return LocalizedPrompt;
		}
		return FocusedComponent->GetInteractPrompt(Interactor);
	}
	if (Cast<ALCONPCBase>(InteractionTarget ? InteractionTarget : FocusedActor))
	{
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(TEXT("INTERACT_TALK"))
			: FocusedComponent->GetInteractPrompt(Interactor);
	}

	return FocusedComponent->GetInteractPrompt(Interactor);
}

ULCOLocalizationSubsystem* ULCOInteractionPromptSubsystem::GetLocalizationSubsystem() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return LocalPlayer && LocalPlayer->GetGameInstance()
		? LocalPlayer->GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;
}

bool ULCOInteractionPromptSubsystem::ShouldCreateInteractionPromptForWorld(const UWorld* World) const
{
	return World && World->IsGameWorld();
}

bool ULCOInteractionPromptSubsystem::IsInteractionPromptSuppressed() const
{
	if (const ALCOPlayerController* PC = Cast<ALCOPlayerController>(BoundPlayerController.Get()))
		if (PC->IsActionRestricted()) return true;
	if (const UWorld* World = GetWorld())
	{
		if (World->IsPaused())
		{
			return true;
		}
	}

	if (const APlayerController* PlayerController = BoundPlayerController.Get())
	{
		if (PlayerController->bShowMouseCursor)
		{
			return true;
		}
	}

	for (const TWeakObjectPtr<UUserWidget>& BlockingWidget : BlockingWidgets)
	{
		const UUserWidget* Widget = BlockingWidget.Get();
		if (Widget && Widget->IsInViewport())
		{
			return true;
		}
	}

	return false;
}

bool ULCOInteractionPromptSubsystem::IsPlayerInDirectControl(bool bAllowCameraMode) const
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || IsInteractionPromptSuppressed())
	{
		return false;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const APlayerController* PlayerController = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	const APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}

	// 대화 / 인트로 / 컷신 / 퀵슬롯 휠은 이동·시점 입력을 막음
	if (PlayerController->IsMoveInputIgnored() || PlayerController->IsLookInputIgnored())
	{
		return false;
	}

	// 연출 카메라로 보고 있는 중
	if (PlayerController->GetViewTarget() != Pawn)
	{
		return false;
	}

	if (const UGameInstance* GameInstance = LocalPlayer->GetGameInstance())
	{
		if (const ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			if (Loading->IsLoading())
			{
				return false;
			}
		}
	}

	// 카메라 모드는 뷰파인더가 따로 있음
	if (const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>())
	{
		const ULCOCameraUIWidget* CameraWidget = CameraUI->GetCameraUIWidget();
		if (CameraWidget && CameraWidget->IsCameraMode() && !bAllowCameraMode)
		{
			return false;
		}
	}

	return true;
}

bool ULCOInteractionPromptSubsystem::TickCrosshair(float DeltaTime)
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return true;
	}

	if (IsValid(StaminaProgressBar))
	{
		if (StaminaProgressBar->GetVisibility() != ESlateVisibility::Collapsed) StaminaProgressBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	LegacyStaminaSearchCooldown -= DeltaTime;
	if (LegacyStaminaSearchCooldown <= 0.f)
	{
		LegacyStaminaSearchCooldown = 0.5f;
		// Recover if the controller/pawn was not ready during initialization or map-load callbacks.
		APlayerController* CurrentController = LocalPlayer->GetPlayerController(GetWorld());
		if (CurrentController && ShouldCreateInteractionPromptForWorld(CurrentController->GetWorld()))
		{
			if (BoundPlayerController.Get() != CurrentController)
			{
				TryCreateInteractionPrompt(CurrentController);
			}
			else
			{
				ALCOPlayerCharacter* CurrentCharacter = Cast<ALCOPlayerCharacter>(CurrentController->GetPawn());
				if (BoundStaminaCharacter.Get() != CurrentCharacter || BoundStaminaComponent.Get() != (CurrentCharacter ? CurrentCharacter->GetStamina() : nullptr))
				{
					BindToPawn(CurrentController->GetPawn());
				}
			}
		}
		if (!IsValid(StaminaProgressBar)) StaminaProgressBar = FindExistingStaminaBar(BoundPlayerController.Get());
		if (IsValid(StaminaProgressBar)) StaminaProgressBar->SetVisibility(ESlateVisibility::Collapsed);
		if (!IsValid(StaminaBarWidget) || !StaminaBarWidget->IsInViewport()) EnsureStaminaBarWidget();
		if (!IsValid(QuickKeyHintWidget) || !QuickKeyHintWidget->IsInViewport()) EnsureQuickKeyHintWidget();
	}

	// Log from the subsystem ticker, so a missing, zero-sized or culled widget is still diagnosable.
	if (ULCOStaminaBarWidget::IsDebugEnabled())
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastStaminaDebugTime >= 0.5)
		{
			LastStaminaDebugTime = Now;
			if (IsValid(StaminaBarWidget))
			{
				StaminaBarWidget->LogDebugState(*StaminaWidgetStatus);
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("[StaminaBar] Created=0 InViewport=0 Status=%s Geometry=(0,0) TargetPercent=-1 VisibilityAlpha=0 Suppressed=1 Reasons=WidgetMissing PC=%s Source=%s"),
					*StaminaWidgetStatus, *GetNameSafe(BoundPlayerController.Get()), *GetNameSafe(BoundStaminaCharacter.Get()));
			}
		}
	}
	else
	{
		LastStaminaDebugTime = 0.0;
	}

	UWidget* Crosshair = CrosshairWidget.Get();
	if (!Crosshair)
	{
		// HUD가 늦게 생기므로 못 찾으면 0.5초마다 다시 찾음
		CrosshairSearchCooldown -= DeltaTime;
		if (CrosshairSearchCooldown <= 0.f)
		{
			CrosshairSearchCooldown = 0.5f;
			APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld());
			if (PlayerController && !CrosshairWidgetName.IsNone())
			{
				Crosshair = LCOUIWidgetLookup::FindChildInPlayerWidgets(PlayerController, HudWidgetName, CrosshairWidgetName);
				CrosshairWidget = Crosshair;
			}
		}
	}

	const bool bDirectControl = IsPlayerInDirectControl();
	if (IsValid(QuickKeyHintWidget))
	{
		// 달리는 중에도 숨김
		const APlayerController* HintPC = LocalPlayer->GetPlayerController(GetWorld());
		const ALCOPlayerCharacter* HintCharacter = HintPC ? Cast<ALCOPlayerCharacter>(HintPC->GetPawn()) : nullptr;
		// 창(인벤토리 / 지도 / 옵션 등)이 열리거나 일시정지면 페이드 없이 바로 숨김
		QuickKeyHintWidget->SetShown(bDirectControl && !(HintCharacter && HintCharacter->IsSprinting()), IsInteractionPromptSuppressed());
	}

	if (Crosshair)
	{
		const ESlateVisibility Wanted = bDirectControl ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		if (Crosshair->GetVisibility() != Wanted)
		{
			Crosshair->SetVisibility(Wanted);
		}
	}

	// 직감(능력) HUD도 같은 기준으로 숨김 (화면 전환 / 대화 / 인트로 / 컷신 중에는 안 보이게)
	if (const ULCOSenseUISubsystem* SenseUI = LocalPlayer->GetSubsystem<ULCOSenseUISubsystem>())
	{
		if (ULCOSenseWidget* SenseWidget = SenseUI->GetSenseWidget())
		{
			// 카메라 뷰파인더에서도 보이게 (직감으로 드러난 사진 대상 표시를 카메라로 보며 찍을 수 있게)
			const bool bSenseVisible = bDirectControl || IsPlayerInDirectControl(true);
			const ESlateVisibility SenseWanted = bSenseVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden;
			if (SenseWidget->GetVisibility() != SenseWanted)
			{
				SenseWidget->SetVisibility(SenseWanted);
			}
		}
	}
	return true;
}

void ULCOInteractionPromptSubsystem::TrackBlockingWidget(UUserWidget* Widget)
{
	if (!Widget || Widget == InteractionWidget.Get())
	{
		return;
	}

	CompactBlockingWidgets();
	for (const TWeakObjectPtr<UUserWidget>& BlockingWidget : BlockingWidgets)
	{
		if (BlockingWidget.Get() == Widget)
		{
			return;
		}
	}

	BlockingWidgets.Add(Widget);
}

void ULCOInteractionPromptSubsystem::UntrackBlockingWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	for (int32 Index = BlockingWidgets.Num() - 1; Index >= 0; --Index)
	{
		if (!BlockingWidgets[Index].IsValid() || BlockingWidgets[Index].Get() == Widget)
		{
			BlockingWidgets.RemoveAtSwap(Index);
		}
	}
}

void ULCOInteractionPromptSubsystem::CompactBlockingWidgets()
{
	for (int32 Index = BlockingWidgets.Num() - 1; Index >= 0; --Index)
	{
		if (!BlockingWidgets[Index].IsValid())
		{
			BlockingWidgets.RemoveAtSwap(Index);
		}
	}
}
