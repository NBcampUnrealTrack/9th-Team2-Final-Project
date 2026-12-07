#include "LCOMainMenuWidget.h"
#include "UI/LCOLoadingSubsystem.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"
#include "LastCheckOut/Core/LCOGameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Save/LCOSaveManager.h"
#include "UI/Settings/LCOSettingsWidget.h"
#include "UI/LCOUIDebug.h"

void ULCOMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 버튼 클릭 바인딩 (NativeOnInitialized는 위젯 생성 시 1회만 호출 → 중복 바인딩 없음)
	if (Btn_NewGame)      Btn_NewGame->OnClicked.AddDynamic(this, &ThisClass::HandleNewGameClicked);
	if (Btn_Continue)     Btn_Continue->OnClicked.AddDynamic(this, &ThisClass::HandleContinueClicked);
	if (Btn_Settings)     Btn_Settings->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsClicked);
	if (Btn_Quit)         Btn_Quit->OnClicked.AddDynamic(this, &ThisClass::HandleQuitClicked);
	if (Btn_SettingsBack) Btn_SettingsBack->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsBackClicked);

	// 타이틀 → 메뉴 애니메이션 끝 알림
	if (Anim_TitleOut)
	{
		FWidgetAnimationDynamicEvent TitleOutFinished;
		TitleOutFinished.BindDynamic(this, &ThisClass::HandleTitleOutFinished);
		BindToAnimationFinished(Anim_TitleOut, TitleOutFinished);
	}

	if (Anim_MenuIn)
	{
		FWidgetAnimationDynamicEvent MenuInFinished;
		MenuInFinished.BindDynamic(this, &ThisClass::HandleMenuInFinished);
		BindToAnimationFinished(Anim_MenuIn, MenuInFinished);
	}
}

void ULCOMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bIsTransitioning = false;

	BindLocalizationEvents();
	RefreshLocalizedText();

	// 세이브가 없으면 이어하기 비활성화
	if (Btn_Continue)
	{
		Btn_Continue->SetIsEnabled(CanContinue());
	}

	// 처음엔 설정 패널 닫힌 상태
	CloseSettings();

	// 분리 로고 이미지가 아직 없으면 숨김
	if (Img_Logo)
	{
		const bool bHasLogo = Img_Logo->GetBrush().GetResourceObject() != nullptr;
		Img_Logo->SetVisibility(bHasLogo ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	// 배경 확대는 타이틀 / 메뉴 상태 모두 계속 (UMG 애니메이션이 있으면 그걸 우선)
	bCodeZoom = false;
	ZoomTime = 0.f;
	if (Anim_BackgroundZoom)
	{
		PlayAnimation(Anim_BackgroundZoom, 0.f, 0, EUMGSequencePlayMode::PingPong);
	}
	else if (Img_Background)
	{
		Img_Background->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Img_Background->SetRenderScale(FVector2D(1.f, 1.f));
		bCodeZoom = true;
	}

	// 이번 실행에서 타이틀을 이미 지났으면(게임 → 메인 메뉴) 바로 메뉴
	const ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance());
	const bool bSkipTitle = !TitleContent || (LCOGameInstance && LCOGameInstance->HasShownTitleScreen());
	if (bSkipTitle)
	{
		EnterMenuState();
	}
	else
	{
		EnterTitleState();
	}

	// 바로 지금도 한 번, 레벨 BP SetInputMode 이후 다음 프레임에 한 번 더
	ApplyStateFocus();
	ApplyStateFocusNextTick();
}

void ULCOMainMenuWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
		FocusTickerHandle.Reset();
	}

	if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
	{
		Settings->OnSettingsClosed.RemoveDynamic(this, &ThisClass::HandleSettingsWidgetClosed);
	}

	if (IsSettingsWidgetOpen())
	{
		SettingsWidget->RemoveFromParent();
	}

	Super::NativeDestruct();
}

FReply ULCOMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	LCO_UI_DEBUG_LOG(TEXT("[MainMenu.KeyDown] Key=%s SettingsOpen=%d"), *InKeyEvent.GetKey().ToString(), IsSettingsWidgetOpen() ? 1 : 0);

	// 타이틀: 키보드 / 패드 아무 키 → 메뉴로 (전환 중 입력은 삼킴)
	if (bInTitle || bTitleTransitioning)
	{
		BeginTitleToMenu();
		return FReply::Handled();
	}

	if (InKeyEvent.GetKey() == EKeys::Escape && IsSettingsWidgetOpen())
	{
		CloseSettings();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bInTitle || bTitleTransitioning)
	{
		BeginTitleToMenu();
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

// ======================================================================
// 타이틀 → 메뉴
// ======================================================================

void ULCOMainMenuWidget::EnterTitleState()
{
	bInTitle = true;
	bTitleTransitioning = false;

	if (TitleContent)
	{
		TitleContent->SetRenderOpacity(1.f);
		TitleContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	// 메뉴는 숨겨서 버튼이 포커스·클릭을 가져가지 않게
	if (MenuContent)
	{
		MenuContent->SetVisibility(ESlateVisibility::Collapsed);
	}

	TitleFxPhase = ETitleFxPhase::None;

	bCodePulse = false;
	PulseTime = 0.f;
	if (Anim_PressAnyKeyPulse)
	{
		PlayAnimation(Anim_PressAnyKeyPulse, 0.f, 0, EUMGSequencePlayMode::PingPong);
	}
	else if (Txt_PressAnyKey)
	{
		Txt_PressAnyKey->SetRenderOpacity(PressAnyKeyMaxOpacity);
		bCodePulse = true;
	}
}

void ULCOMainMenuWidget::EnterMenuState()
{
	bInTitle = false;
	bTitleTransitioning = false;

	if (ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance()))
	{
		LCOGameInstance->MarkTitleScreenShown();
	}

	if (Anim_PressAnyKeyPulse)
	{
		StopAnimation(Anim_PressAnyKeyPulse);
	}
	bCodePulse = false;
	TitleFxPhase = ETitleFxPhase::None;

	if (TitleContent)
	{
		TitleContent->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (MenuContent)
	{
		MenuContent->SetRenderOpacity(1.f);
		MenuContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

void ULCOMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// InDeltaTime = Slate 실제 시간 (월드 시간 배율 / 일시정지와 무관)

	// 배경 확대: 0 → BackgroundZoomDuration 동안 1 → Scale, 다시 1로 (부드러운 왕복)
	if (bCodeZoom && Img_Background)
	{
		ZoomTime = FMath::Fmod(ZoomTime + InDeltaTime, BackgroundZoomDuration * 2.f);
		const float Wave = 0.5f - 0.5f * FMath::Cos(PI * ZoomTime / BackgroundZoomDuration);
		const float Scale = FMath::Lerp(1.f, BackgroundZoomScale, Wave);
		Img_Background->SetRenderScale(FVector2D(Scale, Scale));
	}

	// "아무 키나 누르세요" 깜빡임: Max → Min → Max (사인), 타이틀 상태에서만
	if (bCodePulse && bInTitle && Txt_PressAnyKey)
	{
		PulseTime = FMath::Fmod(PulseTime + InDeltaTime, PressAnyKeyPulsePeriod);
		const float Wave = 0.5f + 0.5f * FMath::Cos(2.f * PI * PulseTime / PressAnyKeyPulsePeriod);
		Txt_PressAnyKey->SetRenderOpacity(FMath::Lerp(PressAnyKeyMinOpacity, PressAnyKeyMaxOpacity, Wave));
	}

	switch (TitleFxPhase)
	{
	case ETitleFxPhase::TitleOut:
	{
		TitleFxTime += InDeltaTime;
		const float Alpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(TitleFxTime / TitleOutDuration, 0.f, 1.f));
		if (TitleContent)
		{
			TitleContent->SetRenderOpacity(1.f - Alpha);
		}

		if (TitleFxTime >= TitleOutDuration)
		{
			TitleFxPhase = ETitleFxPhase::None;
			HandleTitleOutFinished();
		}
		break;
	}
	case ETitleFxPhase::MenuIn:
	{
		TitleFxTime += InDeltaTime;
		const float Alpha = FMath::Clamp(TitleFxTime / MenuInDuration, 0.f, 1.f);
		if (MenuContent)
		{
			MenuContent->SetRenderOpacity(Alpha);
		}

		if (TitleFxTime >= MenuInDuration)
		{
			TitleFxPhase = ETitleFxPhase::None;
			HandleMenuInFinished();
		}
		break;
	}
	default:
		break;
	}
}

void ULCOMainMenuWidget::BeginTitleToMenu()
{
	if (!bInTitle || bTitleTransitioning)
	{
		return;
	}

	bInTitle = false;
	bTitleTransitioning = true;

	if (TitleConfirmSound)
	{
		UGameplayStatics::PlaySound2D(this, TitleConfirmSound, TitleConfirmVolume);
	}

	bCodePulse = false;

	if (Anim_TitleOut)
	{
		PlayAnimation(Anim_TitleOut);
	}
	else
	{
		// C++ 연출: TitleOutDuration 동안 타이틀 불투명도 1 → 0 (NativeTick)
		TitleFxPhase = ETitleFxPhase::TitleOut;
		TitleFxTime = 0.f;
	}
}

void ULCOMainMenuWidget::HandleTitleOutFinished()
{
	if (!bTitleTransitioning)
	{
		return;
	}

	if (TitleContent)
	{
		TitleContent->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (MenuContent)
	{
		MenuContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (Anim_MenuIn)
	{
		PlayAnimation(Anim_MenuIn);
	}
	else
	{
		// C++ 연출: MenuInDuration 동안 메뉴 불투명도 0 → 1, 끝나면 Btn_NewGame 포커스 (NativeTick)
		if (MenuContent)
		{
			MenuContent->SetRenderOpacity(0.f);
		}
		TitleFxPhase = ETitleFxPhase::MenuIn;
		TitleFxTime = 0.f;
	}
}

void ULCOMainMenuWidget::HandleMenuInFinished()
{
	if (!bTitleTransitioning)
	{
		return;
	}

	EnterMenuState();
	ApplyStateFocus();
}

void ULCOMainMenuWidget::ApplyStateFocusNextTick()
{
	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
	}

	TWeakObjectPtr<ULCOMainMenuWidget> WeakThis(this);
	FocusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (ULCOMainMenuWidget* Self = WeakThis.Get())
		{
			Self->FocusTickerHandle.Reset();
			Self->ApplyStateFocus();
		}
		return false;
	}));
}

void ULCOMainMenuWidget::ApplyStateFocus()
{
	if (IsSettingsWidgetOpen())
	{
		return;
	}

	if (bInTitle || bTitleTransitioning)
	{
		// 위젯 자체가 키를 받음 (WBP bIsFocusable = true)
		SetKeyboardFocus();
	}
	else if (Btn_NewGame)
	{
		Btn_NewGame->SetKeyboardFocus();
	}

	LCO_UI_DEBUG_FOCUS(TEXT("MainMenu.ApplyStateFocus"));
}

bool ULCOMainMenuWidget::IsSettingsWidgetOpen() const
{
	return SettingsWidget && (SettingsWidget->IsInViewport() || SettingsWidget->GetParent() != nullptr);
}

void ULCOMainMenuWidget::HandleSettingsWidgetClosed()
{
	BP_OnSettingsClosed();

	// 설정창을 닫으면 키보드 / 패드 포커스를 설정 버튼에 (BP_OnSettingsClosed에서 버튼을 다시 보이게 한 뒤)
	if (Btn_Settings)
	{
		Btn_Settings->SetKeyboardFocus();
	}
	LCO_UI_DEBUG_FOCUS(TEXT("MainMenu.SettingsClosed"));
}

bool ULCOMainMenuWidget::CanContinue() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOSaveManager* SaveManager = GameInstance
		? GameInstance->GetSubsystem<ULCOSaveManager>()
		: nullptr;

	return SaveManager && SaveManager->HasSaveFile();
}

void ULCOMainMenuWidget::OpenSettings()
{
	if (SettingsWidgetClass)
	{
		if (IsSettingsWidgetOpen())
		{
			return;
		}

		SettingsWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), SettingsWidgetClass);
		if (!SettingsWidget)
		{
			return;
		}

		// 닫힘 알림 (돌아가기 버튼 / Esc 모두 ULCOSettingsWidget::CloseSettings를 거침)
		if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
		{
			Settings->OnSettingsClosed.AddUniqueDynamic(this, &ThisClass::HandleSettingsWidgetClosed);
		}

		// SettingsHost가 있으면 메인 메뉴 안에 붙임 → 설정창의 키 입력이 NativeOnKeyDown까지 올라옴
		if (SettingsHost)
		{
			UPanelSlot* HostSlot = SettingsHost->AddChild(SettingsWidget);
			if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(HostSlot))
			{
				OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
				OverlaySlot->SetVerticalAlignment(VAlign_Fill);
			}
			else if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(HostSlot))
			{
				CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				CanvasSlot->SetOffsets(FMargin(0.f));
			}
		}
		else
		{
			SettingsWidget->AddToViewport(10);
		}

		BP_OnSettingsOpened();
		return;
	}

	if (!SettingsPanel)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] OpenSettings: SettingsWidgetClass is not set"));
		return;
	}

	if (MenuPanel)     MenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (SettingsPanel) SettingsPanel->SetVisibility(ESlateVisibility::Visible);

	if (Btn_SettingsBack)
	{
		Btn_SettingsBack->SetKeyboardFocus();
	}

	BP_OnSettingsOpened();
}

void ULCOMainMenuWidget::CloseSettings()
{
	// 설정창(SettingsWidgetClass)이 떠 있으면 설정창의 닫기 처리로 → HandleSettingsWidgetClosed에서 BP_OnSettingsClosed
	if (IsSettingsWidgetOpen())
	{
		if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
		{
			Settings->CloseSettings();
		}
		else
		{
			SettingsWidget->RemoveFromParent();
			HandleSettingsWidgetClosed();
		}
		return;
	}

	if (SettingsPanel) SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (MenuPanel)     MenuPanel->SetVisibility(ESlateVisibility::Visible);

	BP_OnSettingsClosed();
}

void ULCOMainMenuWidget::HandleNewGameClicked()
{
	StartGameWithMode(ELCOGameStartMode::NewGame);
}

void ULCOMainMenuWidget::HandleContinueClicked()
{
	if (bIsTransitioning || !CanContinue())
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	ULCOSaveManager* SaveManager = GameInstance
		? GameInstance->GetSubsystem<ULCOSaveManager>()
		: nullptr;
	if (!SaveManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] SaveManager not found"));
		return;
	}

	bIsTransitioning = true;
	BP_OnStartTransition();
	PlayPersistentStartGameSound();

	// 저장된 맵 선택과 이어하기 모드 설정은 SaveManager에서 처리한다.
	const TWeakObjectPtr<ULCOSaveManager> WeakSaveManager = SaveManager;
	GetWorld()->GetTimerManager().SetTimer(StartGameTravelTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakSaveManager]()
	{
		ULCOSaveManager* DelayedSaveManager = WeakSaveManager.Get();
		if (!DelayedSaveManager || !DelayedSaveManager->StartContinue())
		{
			bIsTransitioning = false;
			UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] StartContinue failed"));
		}
	}), StartGameTravelDelay, false);
}

void ULCOMainMenuWidget::HandleSettingsClicked()
{
	OpenSettings();
}

void ULCOMainMenuWidget::HandleSettingsBackClicked()
{
	CloseSettings();
}

void ULCOMainMenuWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshLocalizedText();
}

void ULCOMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void ULCOMainMenuWidget::BindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMainMenuWidget::UnbindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMainMenuWidget::RefreshLocalizedText()
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;

	if (!LocalizationSubsystem)
	{
		return;
	}

	if (Txt_Start)    Txt_Start->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_NEW_GAME"))));
	if (Txt_Continue) Txt_Continue->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_CONTINUE"))));
	if (Txt_Settings) Txt_Settings->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_SETTINGS"))));
	if (Txt_Quit)     Txt_Quit->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_QUIT"))));
	if (Txt_PressAnyKey)    Txt_PressAnyKey->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("TITLE_PRESS_ANY_KEY"))));
	if (Txt_KeyHint_Select) Txt_KeyHint_Select->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("KEYHINT_SELECT"))));
}

void ULCOMainMenuWidget::StartGameWithMode(ELCOGameStartMode InStartMode)
{
	if (bIsTransitioning)
	{
		return;
	}

	const bool bUseNewGameLevel = InStartMode == ELCOGameStartMode::NewGame && !NewGameLevel.IsNull();
	const TSoftObjectPtr<UWorld> TargetLevel = bUseNewGameLevel ? NewGameLevel : GameLevel;

	if (TargetLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] GameLevel이 비어 있음 - WBP 클래스 디폴트에서 지정 필요"));
		return;
	}

	ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance());
	if (!LCOGameInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] LCOGameInstance not found"));
		return;
	}

	bIsTransitioning = true;

	// GameMode::StartGame에서 이 값을 읽어 새 게임/이어하기 분기
	LCOGameInstance->SetStartMode(InStartMode);

	BP_OnStartTransition();
	PlayPersistentStartGameSound();

	GetWorld()->GetTimerManager().SetTimer(StartGameTravelTimer, FTimerDelegate::CreateWeakLambda(this, [this, TargetLevel]()
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] StartGame: Open %s"), *TargetLevel.ToString());
		GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>()->BeginTravel(TargetLevel, FString());
	}), StartGameTravelDelay, false);
}

void ULCOMainMenuWidget::PlayPersistentStartGameSound()
{
	USoundBase* Sound = StartGameConfirmSound ? StartGameConfirmSound : TitleConfirmSound;
	if (!Sound)
	{
		return;
	}

	// 레벨 전환으로 현재 위젯/월드가 정리되어도 짧은 선택음은 끝까지 재생한다.
	UGameplayStatics::SpawnSound2D(this, Sound, StartGameConfirmVolume, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ true);
}
