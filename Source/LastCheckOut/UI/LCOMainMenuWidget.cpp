#include "LCOMainMenuWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOEndingRouteWidget.h"
#include "UI/LCOSaveSlotsWidget.h"
#include "UI/LCOTeamIntroWidget.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Engine/AssetManager.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Engine/StreamableManager.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOModalStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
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

namespace
{
	bool IsMainMenuWindowActive(const ULCOMainMenuWidget* Widget)
	{
		if (!FSlateApplication::IsInitialized()) return false;
		const UGameInstance* GI = Widget ? Widget->GetGameInstance() : nullptr;
		const UGameViewportClient* Viewport = GI ? GI->GetGameViewportClient() : nullptr;
		return Viewport && Viewport->GetWindow().IsValid()
			&& Viewport->GetWindow() == FSlateApplication::Get().GetActiveTopLevelRegularWindow();
	}
}

// During the post-intro title, route input before a remaining loading cover or stale focus.
// This never forwards input to gameplay and is removed when the menu state begins.
class FLCOMainMenuInputProcessor final : public IInputProcessor
{
public:
	explicit FLCOMainMenuInputProcessor(ULCOMainMenuWidget* InMenu) : Menu(InMenu) {}
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
	{
		ULCOMainMenuWidget* Widget = GetTitleMenu();
		return Widget && Widget->NativeOnKeyDown(Widget->GetCachedGeometry(), Event).IsEventHandled();
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
	{
		ULCOMainMenuWidget* Widget = GetTitleMenu();
		return Widget && Widget->NativeOnMouseButtonDown(Widget->GetCachedGeometry(), Event).IsEventHandled();
	}
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override
	{
		return HandleMouseButtonDownEvent(App, Event);
	}
private:
	ULCOMainMenuWidget* GetTitleMenu() const
	{
		ULCOMainMenuWidget* Widget = Menu.Get();
		return IsInGameThread() && Widget && Widget->IsInViewport() && Widget->bRestoreMenuInputAfterIntro
			&& (Widget->bInTitle || Widget->bTitleTransitioning) && !Widget->IsSettingsWidgetOpen() && !Widget->FirstLanguageOverlay.IsValid()
			&& IsMainMenuWindowActive(Widget) ? Widget : nullptr;
	}
	TWeakObjectPtr<ULCOMainMenuWidget> Menu;
};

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
	SetIsFocusable(true);
	bTeamIntroActive = false;
	bRestoreMenuInputAfterIntro = false;
	NextTitleInputRejectionLogTime = 0.0;
	TitleInputBlockedUntil = 0.0;
	MenuBGMNotBefore = 0.0;
	bMenuBGMPending = false;

	BindLocalizationEvents();
	RefreshLocalizedText();

	if (ShowPendingEndingPresentation())
	{
		return;
	}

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
	ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance());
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

	const bool bAllowIntro = GetWorld() && (!GetWorld()->IsPlayInEditor() || bPlayTeamIntroInEditor);
	if (TeamIntroWidgetClass && LCOGameInstance && !LCOGameInstance->bTeamIntroShown && bAllowIntro)
	{
		LCOGameInstance->bTeamIntroShown = true;
		TeamIntroWidget = CreateWidget<ULCOTeamIntroWidget>(GetOwningPlayer(), TeamIntroWidgetClass);
		if (TeamIntroWidget)
		{
			TeamIntroWidget->OnIntroFinished.AddDynamic(this, &ThisClass::OnTeamIntroFinished);
			bTeamIntroActive = true;
			TeamIntroWidget->AddToViewport(1000);
			ApplyStateFocus();
			return;
		}
		UE_LOG(LogTemp, Warning, TEXT("[LCOTeamIntro] Could not create intro widget"));
	}
	if (!ShowFirstLanguageSelection())
	{
		StartMenuBGM();
	}
}

bool ULCOMainMenuWidget::ShowPendingEndingPresentation()
{
	UGameInstance* Instance = GetGameInstance();
	ULCOSaveManager* Saves = Instance ? Instance->GetSubsystem<ULCOSaveManager>() : nullptr;
	if (!Saves)
	{
		return false;
	}

	const FName EndingID = Saves->TakeEndingPresentation();
	if (EndingID.IsNone())
	{
		return false;
	}

	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		PC = UGameplayStatics::GetPlayerController(this, 0);
	}
	EndingRouteWidget = PC ? CreateWidget<ULCOEndingRouteWidget>(PC) : nullptr;
	if (!EndingRouteWidget)
	{
		Saves->DiscardEndingCheckpoint();
		return false;
	}

	EndingRouteWidget->OnMainMenu = FSimpleDelegate::CreateUObject(this, &ThisClass::CloseEndingPresentation);
	if (Saves->HasEndingCheckpoint())
	{
		EndingRouteWidget->OnRetry = TDelegate<bool()>::CreateUObject(Saves, &ULCOSaveManager::RestoreEndingCheckpoint);
	}
	SetVisibility(ESlateVisibility::Collapsed);
	EndingRouteWidget->Open(EndingID);
	return true;
}

void ULCOMainMenuWidget::CloseEndingPresentation()
{
	if (EndingRouteWidget)
	{
		EndingRouteWidget->RemoveFromParent();
		EndingRouteWidget = nullptr;
	}
	if (ULCOSaveManager* Saves = GetGameInstance()->GetSubsystem<ULCOSaveManager>())
	{
		Saves->DiscardEndingCheckpoint();
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	EnterMenuState();
	if (Btn_Continue)
	{
		Btn_Continue->SetIsEnabled(CanContinue());
	}
	ApplyStateFocus();
	ApplyStateFocusNextTick();
	StartMenuBGM();
}

void ULCOMainMenuWidget::OnTeamIntroFinished()
{
	if (!bTeamIntroActive) return;
	bTeamIntroActive = false;
	if (TeamIntroWidget)
	{
		MenuBGMNotBefore = TeamIntroWidget->GetLogoSoundEndTime();
		TeamIntroWidget->OnIntroFinished.RemoveDynamic(this, &ThisClass::OnTeamIntroFinished);
		// Keep the overlay available for NativeDestruct while it reveals the menu.
	}
	if (!ShowFirstLanguageSelection())
	{
		FinishStartupMenu();
	}
}

bool ULCOMainMenuWidget::ShowFirstLanguageSelection()
{
	UGameInstance* Instance = GetGameInstance();
	ULCOLocalizationSubsystem* Localization = Instance ? Instance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	UGameViewportClient* Viewport = Instance ? Instance->GetGameViewportClient() : nullptr;
	if (!Viewport || !Localization || Localization->HasSavedLanguage())
	{
		return false;
	}

	const UFont* MenuFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FSlateFontInfo ButtonFont = MenuFont ? FSlateFontInfo(MenuFont, 19) : FCoreStyle::GetDefaultFontStyle("Regular", 19);
	FSlateFontInfo HeadingFont = ButtonFont;
	HeadingFont.Size = 32;

	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.f).FillColumn(1, 1.f);
	int32 Index = 0;
	for (const FLCOLanguageOption& Option : ULCOLocalizationSubsystem::GetLanguageOptions())
	{
		const FName LanguageCode(Option.LanguageCode);
		const TWeakObjectPtr<ULCOMainMenuWidget> WeakThis(this);
		const TSharedRef<SLCOModalButton> Button = SNew(SLCOModalButton)
			.HAlign(HAlign_Left).VAlign(VAlign_Center).ContentPadding(FMargin(13.f, 0.f))
			.OnClicked_Lambda([WeakThis, LanguageCode]
			{
				if (ULCOMainMenuWidget* Menu = WeakThis.Get())
				{
					if (UGameInstance* GI = Menu->GetGameInstance())
					{
						if (ULCOLocalizationSubsystem* Subsystem = GI->GetSubsystem<ULCOLocalizationSubsystem>())
						{
							Subsystem->SetLanguage(LanguageCode);
						}
					}
					Menu->RemoveFirstLanguageSelection();
					Menu->FinishStartupMenu();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::AsCultureInvariant(Option.DisplayName))
				.Font(ButtonFont).ColorAndOpacity(LCOModalStyle::Text)
			];
		Button->UseUnboxedIdle();
		const int32 Column = Index % 2;
		const int32 Row = Index / 2;
		if (Column == 0)
		{
			Grid->AddSlot(0, Row * 2).ColumnSpan(2)
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SBorder).BorderImage(LCOModalStyle::Solid())
					.BorderBackgroundColor(LCOModalStyle::Line).Padding(0.f)
				]
			];
		}
		Grid->AddSlot(Column, Row * 2 + 1).Padding(FMargin(Column == 1 ? 10.f : 0.f, 3.f, Column == 0 ? 10.f : 0.f, 3.f))
		[
			SNew(SBox).MinDesiredHeight(44.f)[Button]
		];
		if (Index == 0)
		{
			FirstLanguageFocus = Button;
		}
		++Index;
	}

	static const FSlateRoundedBoxBrush LanguagePanel = LCOModalStyle::Outline(FLinearColor(0.015f, 0.012f, 0.010f, 1.f), LCOModalStyle::Line);
	FirstLanguageOverlay = SNew(SBorder).BorderImage(LCOModalStyle::Solid())
		.BorderBackgroundColor(FLinearColor(0.006f, 0.005f, 0.004f, 1.f))
		.Padding(FMargin(32.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBox).WidthOverride(640.f)
				[
					SNew(SBorder).BorderImage(&LanguagePanel).Padding(FMargin(30.f, 24.f, 30.f, 20.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 18.f)
						[
							SNew(STextBlock).Text(FText::AsCultureInvariant(TEXT("Language")))
							.Font(HeadingFont).ColorAndOpacity(LCOModalStyle::Text)
						]
						+ SVerticalBox::Slot().AutoHeight()[Grid]
					]
				]
			]
		];
	Viewport->AddViewportWidgetContent(FirstLanguageOverlay.ToSharedRef(), 900);
	ApplyStateFocus();
	ApplyStateFocusNextTick();
	return true;
}

void ULCOMainMenuWidget::RemoveFirstLanguageSelection()
{
	if (FirstLanguageOverlay.IsValid())
	{
		if (UGameInstance* Instance = GetGameInstance())
		{
			if (UGameViewportClient* Viewport = Instance->GetGameViewportClient())
			{
				Viewport->RemoveViewportWidgetContent(FirstLanguageOverlay.ToSharedRef());
			}
		}
	}
	FirstLanguageOverlay.Reset();
	FirstLanguageFocus.Reset();
}

void ULCOMainMenuWidget::FinishStartupMenu()
{
	bRestoreMenuInputAfterIntro = true;
	SetIsEnabled(true);
	TitleInputBlockedUntil = FPlatformTime::Seconds() + 0.2;
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().ReleaseAllPointerCapture();
	ApplyStateFocus();
	ApplyStateFocusNextTick();
	if (bInTitle && FSlateApplication::IsInitialized() && !TitleInputProcessor.IsValid())
	{
		TitleInputProcessor = MakeShared<FLCOMainMenuInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(TitleInputProcessor, 0);
	}
	UE_LOG(LogTemp, Log, TEXT("[LCOMainMenu] Intro handoff: t=%.3f, inputReady=%.3f, bgmReady=%.3f"),
		FPlatformTime::Seconds(), TitleInputBlockedUntil, MenuBGMNotBefore);
	// Restore input before audio preparation; cold audio loads must never block title input.
	StartMenuBGM();
}

void ULCOMainMenuWidget::UnregisterTitleInput()
{
	if (TitleInputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(TitleInputProcessor);
	}
	TitleInputProcessor.Reset();
}

void ULCOMainMenuWidget::NativeDestruct()
{
	RemoveFirstLanguageSelection();
	if (EndingRouteWidget) EndingRouteWidget->RemoveFromParent();
	EndingRouteWidget = nullptr;
	if (SaveSlotsWidget) SaveSlotsWidget->RemoveFromParent();
	SaveSlotsWidget = nullptr;
	UnregisterTitleInput();
	bTeamIntroActive = false;
	bRestoreMenuInputAfterIntro = false;
	if (MenuBGMLoadHandle.IsValid()) MenuBGMLoadHandle->CancelHandle();
	MenuBGMLoadHandle.Reset();
	if (IsValid(TeamIntroWidget))
	{
		TeamIntroWidget->OnIntroFinished.RemoveDynamic(this, &ThisClass::OnTeamIntroFinished);
		TeamIntroWidget->RemoveFromParent();
		SetIsEnabled(true);
	}
	TeamIntroWidget = nullptr;
	bMenuBGMPending = false;
	if (IsValid(MenuBGMComponent))
	{
		if (MenuBGMComponent->IsPlaying()) MenuBGMComponent->FadeOut(0.3f, 0.f);
		else MenuBGMComponent->DestroyComponent();
	}
	MenuBGMComponent = nullptr;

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

FReply ULCOMainMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bTeamIntroActive || bInTitle || bTitleTransitioning) return NativeOnKeyDown(InGeometry, InKeyEvent);
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOMainMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bTeamIntroActive || bInTitle || bTitleTransitioning) return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOMainMenuWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bTeamIntroActive || bInTitle || bTitleTransitioning) return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
}

FReply ULCOMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	LCO_UI_DEBUG_LOG(TEXT("[MainMenu.KeyDown] Key=%s SettingsOpen=%d"), *InKeyEvent.GetKey().ToString(), IsSettingsWidgetOpen() ? 1 : 0);
	if (bTeamIntroActive)
	{
		LogTitleInputRejected(TEXT("IntroIncomplete: forwarded input to skip"));
		return FReply::Handled();
	}

	// 타이틀: 키보드 / 패드 아무 키 → 메뉴로 (전환 중 입력은 삼킴)
	if (bInTitle || bTitleTransitioning)
	{
		if (!InKeyEvent.IsRepeat()) BeginTitleToMenu();
		else LogTitleInputRejected(TEXT("StateFlags: repeated key input"));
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
	if (bTeamIntroActive)
	{
		LogTitleInputRejected(TEXT("IntroIncomplete: forwarded input to skip"));
		return FReply::Handled();
	}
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
	UnregisterTitleInput();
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

	if (bTeamIntroActive && (!IsValid(TeamIntroWidget) || !TeamIntroWidget->IsInViewport() || TeamIntroWidget->HasFinishedIntro()))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] Recovering intro handoff after overlay completion/removal: t=%.3f"), FPlatformTime::Seconds());
		OnTeamIntroFinished();
	}
	// Focus can be overwritten by the level BP or deferred Slate work after enabling a widget.
	if (bRestoreMenuInputAfterIntro && !FirstLanguageOverlay.IsValid() && bInTitle && !IsSettingsWidgetOpen() && IsMainMenuWindowActive(this)
		&& !HasKeyboardFocus() && (!GetOwningPlayer() || !HasUserFocus(GetOwningPlayer())))
	{
		LogTitleInputRejected(TEXT("NoFocus: restoring title input"));
		ApplyStateFocus();
	}

	if (bMenuBGMPending && FPlatformTime::Seconds() >= MenuBGMNotBefore)
	{
		StartMenuBGM();
	}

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
	if (bTeamIntroActive || FirstLanguageOverlay.IsValid())
	{
		LogTitleInputRejected(TEXT("IntroIncomplete"));
		return;
	}
	if (FPlatformTime::Seconds() < TitleInputBlockedUntil)
	{
		LogTitleInputRejected(TEXT("InputCooldown"));
		return;
	}
	if (!bInTitle || bTitleTransitioning || bIsTransitioning)
	{
		LogTitleInputRejected(TEXT("StateFlags"));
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

void ULCOMainMenuWidget::LogTitleInputRejected(const TCHAR* Reason)
{
	const double Now = FPlatformTime::Seconds();
	if (Now < NextTitleInputRejectionLogTime) return;
	NextTitleInputRejectionLogTime = Now + 1.0;
	UE_LOG(LogTemp, Log, TEXT("[LCOMainMenu] Title input rejected: reason=%s t=%.3f intro=%d title=%d titleTransition=%d travel=%d focus=%d enabled=%d cooldown=%.3f bgmWait=%.3f"),
		Reason, Now, bTeamIntroActive ? 1 : 0, bInTitle ? 1 : 0, bTitleTransitioning ? 1 : 0, bIsTransitioning ? 1 : 0,
		(HasKeyboardFocus() || (GetOwningPlayer() && HasUserFocus(GetOwningPlayer()))) ? 1 : 0, GetIsEnabled() ? 1 : 0,
		FMath::Max(0.0, TitleInputBlockedUntil - Now), FMath::Max(0.0, MenuBGMNotBefore - Now));
}

void ULCOMainMenuWidget::ApplyStateFocus()
{
	if (FirstLanguageFocus.IsValid())
	{
		if (APlayerController* PC = GetOwningPlayer())
		{
			FInputModeUIOnly InputMode;
			InputMode.SetWidgetToFocus(FirstLanguageFocus);
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(InputMode);
			PC->bShowMouseCursor = true;
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetKeyboardFocus(FirstLanguageFocus, EFocusCause::SetDirectly);
		}
		return;
	}
	if (bTeamIntroActive && IsValid(TeamIntroWidget))
	{
		if (GetOwningPlayer()) TeamIntroWidget->SetUserFocus(GetOwningPlayer());
		TeamIntroWidget->SetKeyboardFocus();
		return;
	}
	if (IsSettingsWidgetOpen())
	{
		return;
	}

	UWidget* FocusTarget = (bInTitle || bTitleTransitioning) ? static_cast<UWidget*>(this) : Btn_NewGame.Get();
	if (FocusTarget)
	{
		if (FocusTarget == this) SetIsFocusable(true);
		if (APlayerController* PC = GetOwningPlayer())
		{
			if (bRestoreMenuInputAfterIntro)
			{
				FInputModeUIOnly InputMode;
				InputMode.SetWidgetToFocus(FocusTarget->TakeWidget());
				InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				PC->SetInputMode(InputMode);
				PC->bShowMouseCursor = true;
			}
			FocusTarget->SetUserFocus(PC);
		}
		FocusTarget->SetKeyboardFocus();
	}

	LCO_UI_DEBUG_FOCUS(TEXT("MainMenu.ApplyStateFocus"));
}

bool ULCOMainMenuWidget::IsSettingsWidgetOpen() const
{
	return SettingsWidget && (SettingsWidget->IsInViewport() || SettingsWidget->GetParent() != nullptr);
}

void ULCOMainMenuWidget::HandleSettingsWidgetClosed()
{
	if (Btn_Continue) Btn_Continue->SetIsEnabled(CanContinue());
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
	if (bIsTransitioning || SaveSlotsWidget || !CanContinue() || !GetOwningPlayer()) return;
	SaveSlotsWidget = CreateWidget<ULCOSaveSlotsWidget>(GetOwningPlayer(), ULCOSaveSlotsWidget::StaticClass());
	if (!SaveSlotsWidget) return;
	SaveSlotsWidget->OnSlotChosen.BindUObject(this, &ThisClass::ContinueFromSlot);
	SaveSlotsWidget->OnClosed.BindWeakLambda(this, [this]()
	{
		SaveSlotsWidget = nullptr;
		SetIsEnabled(true);
		if (Btn_Continue) Btn_Continue->SetKeyboardFocus();
	});
	SetIsEnabled(false);
	SaveSlotsWidget->Open(false, 90);
}

bool ULCOMainMenuWidget::ContinueFromSlot(int32 SlotIndex)
{
	if (bIsTransitioning || !GetWorld()) return false;
	UGameInstance* GameInstance = GetGameInstance();
	ULCOSaveManager* SaveManager = GameInstance
		? GameInstance->GetSubsystem<ULCOSaveManager>()
		: nullptr;
	if (!SaveManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] SaveManager not found"));
		return false;
	}
	if (SaveManager->IsSaving()) return false;
	if (SaveSlotsWidget) SaveSlotsWidget->RemoveFromParent();
	SaveSlotsWidget = nullptr;
	SetIsEnabled(true);
	bIsTransitioning = true;
	FadeOutMenuBGM();
	BP_OnStartTransition();
	PlayPersistentStartGameSound();

	// 저장된 맵 선택과 이어하기 모드 설정은 SaveManager에서 처리한다.
	const TWeakObjectPtr<ULCOSaveManager> WeakSaveManager = SaveManager;
	GetWorld()->GetTimerManager().SetTimer(StartGameTravelTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakSaveManager, SlotIndex]()
	{
		ULCOSaveManager* DelayedSaveManager = WeakSaveManager.Get();
		if (!DelayedSaveManager || !DelayedSaveManager->StartContinueFromSlot(SlotIndex))
		{
			bIsTransitioning = false;
			StartMenuBGM();
			UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] StartContinue failed"));
			HandleContinueClicked();
		}
	}), FMath::Max(0.01f, StartGameTravelDelay), false);
	return true;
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

	if (ULCOGameSettingsSubsystem* Settings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshLocalizedText);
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

	if (ULCOGameSettingsSubsystem* Settings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnControlHintModeChanged.RemoveAll(this);
	}
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMainMenuWidget::RefreshLocalizedText()
{
	LCOControlHints::RefreshMenuSelectKeycap(this);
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
	FadeOutMenuBGM();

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

void ULCOMainMenuWidget::StartMenuBGM()
{
	if (bTeamIntroActive || FPlatformTime::Seconds() < MenuBGMNotBefore)
	{
		bMenuBGMPending = true;
		return;
	}
	bMenuBGMPending = false;
	if (IsValid(MenuBGMComponent) && MenuBGMComponent->IsPlaying()) return;
	if (IsValid(MenuBGMComponent)) MenuBGMComponent->DestroyComponent();
	MenuBGMComponent = nullptr;
	if (MenuBGM.IsNull() || !GetWorld()) return;

	USoundBase* Sound = MenuBGM.Get();
	if (!Sound)
	{
		bMenuBGMPending = true;
		if (MenuBGMLoadHandle.IsValid()) return;
		MenuBGMLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MenuBGM.ToSoftObjectPath(),
			FStreamableDelegate::CreateWeakLambda(this, [this]()
			{
				MenuBGMLoadHandle.Reset();
				if (!bMenuBGMPending || bIsTransitioning || !IsInViewport()) return;
				if (!MenuBGM.Get())
				{
					bMenuBGMPending = false;
					UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] Menu BGM not found: %s"), *MenuBGM.ToString());
					return;
				}
				StartMenuBGM();
			}));
		if (!MenuBGMLoadHandle.IsValid()) bMenuBGMPending = false;
		return;
	}

	MenuBGMComponent = UGameplayStatics::CreateSound2D(this, Sound, MenuBGMVolume, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ true);
	if (!MenuBGMComponent) return;
	MenuBGMComponent->bIsUISound = true;
	MenuBGMComponent->bIgnoreForFlushing = true;
	MenuBGMComponent->bStopWhenOwnerDestroyed = false;
	MenuBGMComponent->FadeIn(MenuBGMFadeInSeconds, 1.f);
}

void ULCOMainMenuWidget::FadeOutMenuBGM()
{
	bMenuBGMPending = false;
	if (MenuBGMLoadHandle.IsValid()) MenuBGMLoadHandle->CancelHandle();
	MenuBGMLoadHandle.Reset();
	if (IsValid(MenuBGMComponent))
	{
		if (MenuBGMComponent->IsPlaying()) MenuBGMComponent->FadeOut(MenuBGMFadeOutSeconds, 0.f);
		else MenuBGMComponent->DestroyComponent();
	}
	// Auto-destroy keeps the fading voice alive until its fade completes, even after travel.
	MenuBGMComponent = nullptr;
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
