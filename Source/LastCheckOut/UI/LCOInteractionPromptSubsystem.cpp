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
#include "TimerManager.h"
#include "UI/LCOInteractionWidget.h"
#include "UI/LCOUIWidgetLookup.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOSenseUISubsystem.h"
#include "UI/LCOSenseWidget.h"
#include "GameFramework/Pawn.h"

namespace
{
	const FLinearColor LCOStaminaNormalColor(0.78f, 0.68f, 0.48f, 1.f);
	const FLinearColor LCOStaminaExhaustedColor(1.f, 0.05f, 0.03f, 1.f);
}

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
	if (InteractionWidget && InteractionWidget->GetWorld() == World)
	{
		CleanupInteractionPrompt();
	}

	if (StaminaProgressBar && StaminaProgressBar->GetWorld() == World)
	{
		StaminaProgressBar = nullptr;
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
	bStaminaExhausted = StaminaComponent ? StaminaComponent->IsExhausted() : false;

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
	bStaminaExhausted = false;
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

void ULCOInteractionPromptSubsystem::RefreshStaminaBar()
{
	ULCOStaminaComponent* StaminaComponent = BoundStaminaComponent.Get();
	if (!StaminaComponent)
	{
		if (StaminaProgressBar)
		{
			StaminaProgressBar->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	UpdateStaminaBar(
		StaminaComponent->GetCurrentStamina(),
		StaminaComponent->GetMaxStamina(),
		StaminaComponent->GetStaminaPercent());
}

void ULCOInteractionPromptSubsystem::UpdateStaminaBar(int32 CurrentStamina, int32 MaxStamina, float Percent)
{
	if (!StaminaProgressBar)
	{
		StaminaProgressBar = FindExistingStaminaBar(BoundPlayerController.Get());
		if (!StaminaProgressBar)
		{
			return;
		}
	}

	StaminaProgressBar->SetPercent(FMath::Clamp(Percent, 0.f, 1.f));

	if (const ULCOStaminaComponent* StaminaComponent = BoundStaminaComponent.Get())
	{
		bStaminaExhausted = StaminaComponent->IsExhausted();
	}
	else if (CurrentStamina <= 0)
	{
		bStaminaExhausted = true;
	}
	else if (CurrentStamina >= FMath::CeilToInt(MaxStamina * GetDefault<ULCOStaminaComponent>()->GetRecoverThresholdPercent()))
	{
		bStaminaExhausted = false;
	}

	StaminaProgressBar->SetFillColorAndOpacity(bStaminaExhausted ? LCOStaminaExhaustedColor : LCOStaminaNormalColor);

	const bool bIsSprinting = BoundStaminaCharacter.IsValid() && BoundStaminaCharacter->IsSprinting();
	const bool bIsBelowMax = MaxStamina > 0 && CurrentStamina < MaxStamina;
	StaminaProgressBar->SetVisibility((bIsSprinting || bIsBelowMax) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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
	AActor* FocusedActor = FocusedComponent->GetOwner();

	if (const ALCODoor* Door = Cast<ALCODoor>(FocusedActor))
	{
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(Door->IsOpen() ? TEXT("INTERACT_CLOSE_DOOR") : TEXT("INTERACT_OPEN_DOOR"))
			: FocusedComponent->GetInteractPrompt();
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

	if (Cast<ALCOContainer>(FocusedActor))
	{
		return LocalizationSubsystem
			? LocalizationSubsystem->GetUIText(TEXT("INTERACT_EXAMINE"))
			: FocusedComponent->GetInteractPrompt();
	}

	AActor* InteractionTarget = FocusedComponent->GetInteractionTarget();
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

bool ULCOInteractionPromptSubsystem::IsPlayerInDirectControl() const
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
		if (CameraWidget && CameraWidget->IsCameraMode())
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
			const ESlateVisibility SenseWanted = bDirectControl ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden;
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
