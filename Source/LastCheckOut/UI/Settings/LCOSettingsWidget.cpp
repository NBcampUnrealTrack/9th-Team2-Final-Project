#include "UI/Settings/LCOSettingsWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/Settings/LCOControlsSettingsPanel.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Components/Button.h"
#include "Containers/Ticker.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/CheckBox.h"
#include "Components/InputKeySelector.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/SpinBox.h"
#include "Components/WidgetSwitcher.h"
#include "Components/Border.h"
#include "Blueprint/WidgetTree.h"
#include "Layout/WidgetPath.h"
#include "InputCoreTypes.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Localization/LCOLocalizationSubsystem.h"

namespace
{
	bool IsKeyCaptureActive(UWidget* Root)
	{
		if (!Root) return false;
		if (const ULCOControlsSettingsPanel* Controls = Cast<ULCOControlsSettingsPanel>(Root))
		{
			if (Controls->HasPendingGamepadSwap()) return true;
		}
		if (const UInputKeySelector* Selector = Cast<UInputKeySelector>(Root)) return Selector->GetIsSelectingKey();
		if (const UUserWidget* UserWidget = Cast<UUserWidget>(Root))
		{
			if (UserWidget->WidgetTree && IsKeyCaptureActive(UserWidget->WidgetTree->RootWidget)) return true;
		}
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Root))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				if (IsKeyCaptureActive(Panel->GetChildAt(Index))) return true;
			}
		}
		return false;
	}

	// Popup windows are outside the settings widget's normal preview route.
	class FSettingsDropdownInputProcessor final : public IInputProcessor
	{
	public:
		explicit FSettingsDropdownInputProcessor(ULCOSettingsWidget* InSettings) : Settings(InSettings) {}
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			ULCOSettingsWidget* Widget = Settings.Get();
			if (!Widget || !Widget->IsSettingsOpen() || IsKeyCaptureActive(Widget) || !App.AnyMenusVisible()) return false;
			const UGameInstance* GI = Widget->GetGameInstance();
			const UGameViewportClient* Viewport = GI ? GI->GetGameViewportClient() : nullptr;
			if (!Viewport || Viewport->GetWindow() != App.GetActiveTopLevelRegularWindow()) return false;
			if (Event.GetEffectingButton() != EKeys::RightMouseButton
				&& !ULCOGameSettingsSubsystem::IsCancelKeyForWorld(Widget, Event.GetEffectingButton())) return false;
			App.DismissAllMenus();
			return true;
		}
	private:
		TWeakObjectPtr<ULCOSettingsWidget> Settings;
	};

	const TCHAR* GetDisplayNameForLanguage(FName LanguageCode)
	{
		const TConstArrayView<FLCOLanguageOption> LanguageOptions = ULCOLocalizationSubsystem::GetLanguageOptions();
		for (const FLCOLanguageOption& Option : LanguageOptions)
		{
			if (LanguageCode == FName(Option.LanguageCode))
			{
				return Option.DisplayName;
			}
		}

		return LanguageOptions[0].DisplayName;
	}
}

void ULCOSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (FSlateApplication::IsInitialized() && !DropdownInputProcessor.IsValid())
	{
		DropdownInputProcessor = MakeShared<FSettingsDropdownInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(DropdownInputProcessor, 0);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnKeyMappingChanged.AddUniqueDynamic(this, &ThisClass::HandleKeyMappingChanged);
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshLocalizedTexts);
	}
	InitializeLanguageOptions();
	SelectCurrentLanguage();
	RefreshLocalizedTexts();

	if (LanguageComboBox)
	{
		LanguageComboBox->OnSelectionChanged.RemoveDynamic(this, &ULCOSettingsWidget::HandleLanguageSelectionChanged);
		LanguageComboBox->OnSelectionChanged.AddDynamic(this, &ULCOSettingsWidget::HandleLanguageSelectionChanged);
	}

	if (BackButton)
	{
		BackButton->OnClicked.RemoveDynamic(this, &ULCOSettingsWidget::HandleBackClicked);
		BackButton->OnClicked.AddDynamic(this, &ULCOSettingsWidget::HandleBackClicked);
	}

	BindLocalizationEvents();

	// 탭 버튼 ↓ → 지금 탭의 첫 줄
	SetupTabNavigation();

	// 패널 / 언어 줄 위아래 끝에서 탭 줄·하단 버튼으로
	SetupBoundaryNavigation();

	// 키보드 이동이 이 창 밖(뒤에 있는 다른 위젯·게임 화면)으로 나가지 않게 네 방향 모두 막음
	// (Stop 경계: 다음 포커스 후보를 이 위젯 안쪽으로만 찾음. 안쪽에 더 갈 곳이 없으면 제자리)
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);

	// 여는 쪽의 입력 모드 설정이 끝난 다음 프레임에 포커스
	// 월드 타이머는 게임 일시정지 중에 멈춰서 일시정지 메뉴에서 열면 실행되지 않음 → Core 티커 사용
	TWeakObjectPtr<ULCOSettingsWidget> WeakThis(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (ULCOSettingsWidget* Self = WeakThis.Get())
		{
			Self->ApplyInitialFocus();
		}
		return false;
	}));
}

void ULCOSettingsWidget::ApplyInitialFocus()
{
	if (!IsInViewport() && !GetParent())
	{
		return;
	}

	UWidget* FocusTarget = InitialFocusWidgetName.IsNone() ? nullptr : GetWidgetFromName(InitialFocusWidgetName);
	if (!FocusTarget)
	{
		FocusTarget = BackButton;
	}

	if (FocusTarget)
	{
		FocusTarget->SetFocus();
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCOSettingsWidget] Initial focus: %s"), *GetNameSafe(FocusTarget));
}

void ULCOSettingsWidget::NativeDestruct()
{
	if (DropdownInputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(DropdownInputProcessor);
	}
	DropdownInputProcessor.Reset();
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnKeyMappingChanged.RemoveDynamic(this, &ThisClass::HandleKeyMappingChanged);
		Settings->OnControlHintModeChanged.RemoveAll(this);
	}
	UnbindLocalizationEvents();
	RowHighlight.ClearAll();

	Super::NativeDestruct();
}

FReply ULCOSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// Let a key selector cancel/capture its own input before dismissing the settings window.
	if (IsSettingsOpen() && !IsKeyCaptureActive(this)
		&& (InKeyEvent.GetKey() == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey())))
	{
		if (!InKeyEvent.IsRepeat())
		{
			if (FSlateApplication::IsInitialized() && FSlateApplication::Get().AnyMenusVisible()) FSlateApplication::Get().DismissAllMenus();
			else CloseSettings();
		}
		return FReply::Handled();
	}
	// Tab / Shift+Tab: 아무 동작 없이 소비 (Slate 기본 Tab 포커스 이동 막기)
	if (InKeyEvent.GetKey() == EKeys::Tab)
	{
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOSettingsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsSettingsOpen() && !IsKeyCaptureActive(this)
		&& (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton())))
	{
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().AnyMenusVisible()) FSlateApplication::Get().DismissAllMenus();
		else CloseSettings();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void ULCOSettingsWidget::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);

	// 언어 줄 강조 (포커스가 언어 콤보에 있을 때)
	{
		TArray<UWidget*> LanguageFocusables;
		LCOSettingsNav::CollectFocusableWidgets(LanguageSectionName.IsNone() ? nullptr : GetWidgetFromName(LanguageSectionName), LanguageFocusables);
		RowHighlight.SetFocused(FLCOSettingsRowHighlight::ResolveTarget(LCOSettingsNav::FindFocusedWidget(LanguageFocusables, NewWidgetPath), /*bAllowButtons=*/false));
	}

	// 방향키·WASD로 옮겨 온 경우만 (마우스 클릭은 OnClicked가 이미 처리, 처음 포커스는 이미 그 탭)
	if (InFocusEvent.GetCause() != EFocusCause::Navigation)
	{
		return;
	}

	UWidgetSwitcher* Switcher = GetTabSwitcher();

	// 탭 줄 안에서 옮긴 건지 (아래 패널에서 올라온 건지 구분)
	bool bFromTabBar = false;
	for (int32 i = 0; i < TabButtonNames.Num(); ++i)
	{
		const UButton* TabButton = GetTabButton(i);
		const TSharedPtr<SWidget> SlateButton = TabButton ? TabButton->GetCachedWidget() : nullptr;
		if (SlateButton.IsValid() && PreviousFocusPath.ContainsWidget(SlateButton.Get()))
		{
			bFromTabBar = true;
			break;
		}
	}

	for (int32 i = 0; i < TabButtonNames.Num(); ++i)
	{
		UButton* TabButton = GetTabButton(i);
		const TSharedPtr<SWidget> SlateButton = TabButton ? TabButton->GetCachedWidget() : nullptr;
		if (!SlateButton.IsValid() || !NewWidgetPath.ContainsWidget(SlateButton.Get()))
		{
			continue;
		}

		// 이미 그 탭이면 그대로 (포커스 변경 알림이 두 번 와도 한 번만)
		if (!Switcher || Switcher->GetActiveWidgetIndex() == i)
		{
			break;
		}

		if (!bFromTabBar)
		{
			// 패널에서 ↑로 올라왔는데 위치상 다른 탭 버튼에 닿음 → 탭을 바꾸지 않고 지금 탭 버튼으로 (다음 프레임, 포커스 변경 중이라)
			TWeakObjectPtr<ULCOSettingsWidget> WeakThis(this);
			const int32 ActiveIndex = Switcher->GetActiveWidgetIndex();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, ActiveIndex](float)
			{
				if (ULCOSettingsWidget* Self = WeakThis.Get())
				{
					if (UButton* ActiveButton = Self->GetTabButton(ActiveIndex))
					{
						ActiveButton->SetKeyboardFocus();
					}
				}
				return false;
			}));
			break;
		}

		// 탭 줄 안에서 ←→로 옮김 → 바로 그 탭으로 (BP의 탭 전환 OnClicked → SelectTab 그대로 사용)
		TabButton->OnClicked.Broadcast();
		break;
	}
}

void ULCOSettingsWidget::SetupTabNavigation()
{
	for (int32 i = 0; i < TabButtonNames.Num(); ++i)
	{
		if (UButton* TabButton = GetTabButton(i))
		{
			FCustomWidgetNavigationDelegate TabDown;
			TabDown.BindDynamic(this, &ThisClass::HandleNavigateTabDown);
			TabButton->SetNavigationRuleCustom(EUINavigation::Down, TabDown);
		}
	}
}

UWidget* ULCOSettingsWidget::HandleNavigateTabDown(EUINavigation InNavigation)
{
	// 게임 플레이 탭: 언어 줄이 보이면 그 줄이 첫 줄
	if (UWidget* LanguageSection = LanguageSectionName.IsNone() ? nullptr : GetWidgetFromName(LanguageSectionName))
	{
		if (LanguageSection->GetVisibility() != ESlateVisibility::Collapsed && LanguageSection->GetVisibility() != ESlateVisibility::Hidden)
		{
			if (UWidget* Target = FindFirstFocusableWidget(LanguageSection))
			{
				return Target;
			}
		}
	}

	// 지금 탭 패널의 첫 조작 위젯
	if (UWidgetSwitcher* Switcher = GetTabSwitcher())
	{
		if (UWidget* Target = FindFirstFocusableWidget(Switcher->GetActiveWidget()))
		{
			return Target;
		}
	}

	// 못 찾으면 제자리
	return nullptr;
}

void ULCOSettingsWidget::SetupBoundaryNavigation()
{
	if (UWidgetSwitcher* Switcher = GetTabSwitcher())
	{
		// Custom: 패널 안 ↑↓는 위치(세로 띠) 검사 없이 항상 줄 순서로 (오른쪽 끝 작은 체크박스를 건너뛰고
		// 아래 하단 버튼으로 가던 문제 방지). 슬라이더 값 조절 중·콤보 목록이 열려 있을 때는 그 위젯이 먼저 처리
		FCustomWidgetNavigationDelegate PanelUp;
		PanelUp.BindDynamic(this, &ThisClass::HandleNavigatePanelBoundary);
		Switcher->SetNavigationRuleCustom(EUINavigation::Up, PanelUp);

		FCustomWidgetNavigationDelegate PanelDown;
		PanelDown.BindDynamic(this, &ThisClass::HandleNavigatePanelBoundary);
		Switcher->SetNavigationRuleCustom(EUINavigation::Down, PanelDown);
	}

	if (UWidget* LanguageSection = LanguageSectionName.IsNone() ? nullptr : GetWidgetFromName(LanguageSectionName))
	{
		FCustomWidgetNavigationDelegate LanguageUp;
		LanguageUp.BindDynamic(this, &ThisClass::HandleNavigateLanguageUp);
		LanguageSection->SetNavigationRuleCustomBoundary(EUINavigation::Up, LanguageUp);
	}
}

UButton* ULCOSettingsWidget::GetActiveTabButton() const
{
	const UWidgetSwitcher* Switcher = GetTabSwitcher();
	return Switcher ? GetTabButton(Switcher->GetActiveWidgetIndex()) : nullptr;
}

UWidget* ULCOSettingsWidget::HandleNavigateLanguageUp(EUINavigation InNavigation)
{
	return GetActiveTabButton();
}

UWidget* ULCOSettingsWidget::HandleNavigatePanelBoundary(EUINavigation InNavigation)
{
	UWidgetSwitcher* Switcher = GetTabSwitcher();
	TArray<UWidget*> Items;
	LCOSettingsNav::CollectFocusableWidgets(Switcher ? Switcher->GetActiveWidget() : nullptr, Items);

	// 지금 포커스가 있는 조작 위젯
	UWidget* Current = nullptr;
	for (UWidget* Item : Items)
	{
		if (Item->HasKeyboardFocus() || Item->HasFocusedDescendants())
		{
			Current = Item;
			break;
		}
	}

	if (Current)
	{
		const FGeometry& CurrentGeometry = Current->GetCachedGeometry();
		const FVector2D CurrentPos(CurrentGeometry.GetAbsolutePosition());
		const FVector2D CurrentSize(CurrentGeometry.GetAbsoluteSize());
		const float CurrentTop = CurrentPos.Y;
		const float CurrentBottom = CurrentPos.Y + CurrentSize.Y;
		const float CurrentCenterX = CurrentPos.X + CurrentSize.X * 0.5f;

		// 위(아래)에 있는 줄 중 가장 가까운 줄, 같은 줄이면 가로로 가까운 것
		UWidget* Best = nullptr;
		float BestEdge = 0.f;
		float BestDistX = 0.f;
		for (UWidget* Item : Items)
		{
			if (Item == Current)
			{
				continue;
			}

			const FGeometry& Geometry = Item->GetCachedGeometry();
			const FVector2D Pos(Geometry.GetAbsolutePosition());
			const FVector2D Size(Geometry.GetAbsoluteSize());
			if (Size.IsNearlyZero())
			{
				continue;
			}

			const float DistX = FMath::Abs(Pos.X + Size.X * 0.5f - CurrentCenterX);
			bool bBetter = false;
			if (InNavigation == EUINavigation::Up)
			{
				const float Edge = Pos.Y + Size.Y;
				if (Edge > CurrentTop + 1.f)
				{
					continue;
				}
				bBetter = !Best || Edge > BestEdge + 0.5f || (FMath::Abs(Edge - BestEdge) <= 0.5f && DistX < BestDistX);
				if (bBetter)
				{
					BestEdge = Edge;
				}
			}
			else if (InNavigation == EUINavigation::Down)
			{
				const float Edge = Pos.Y;
				if (Edge < CurrentBottom - 1.f)
				{
					continue;
				}
				bBetter = !Best || Edge < BestEdge - 0.5f || (FMath::Abs(Edge - BestEdge) <= 0.5f && DistX < BestDistX);
				if (bBetter)
				{
					BestEdge = Edge;
				}
			}

			if (bBetter)
			{
				Best = Item;
				BestDistX = DistX;
			}
		}

		if (Best)
		{
			return Best;
		}
	}

	// 맨 위 줄에서 ↑: (게임 플레이 탭) 언어 줄 → 지금 탭 버튼 (다른 탭으로 바뀌지 않게 지금 탭 버튼으로)
	if (InNavigation == EUINavigation::Up)
	{
		if (UWidget* LanguageSection = LanguageSectionName.IsNone() ? nullptr : GetWidgetFromName(LanguageSectionName))
		{
			if (LanguageSection->GetVisibility() != ESlateVisibility::Collapsed && LanguageSection->GetVisibility() != ESlateVisibility::Hidden)
			{
				if (UWidget* LanguageTarget = FindFirstFocusableWidget(LanguageSection))
				{
					return LanguageTarget;
				}
			}
		}
		return GetActiveTabButton();
	}

	// 맨 아래에서 ↓: 제자리
	return nullptr;
}

FReply ULCOSettingsWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	UWidget* HoveredRow = nullptr;
	if (UWidget* LanguageSection = LanguageSectionName.IsNone() ? nullptr : GetWidgetFromName(LanguageSectionName))
	{
		TArray<UBorder*> Rows;
		LCOSettingsNav::CollectRowBorders(LanguageSection, /*bIntoUserWidgets=*/false, Rows);
		for (UBorder* Row : Rows)
		{
			if (Row->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
			{
				HoveredRow = Row;
				break;
			}
		}
	}
	RowHighlight.SetHovered(HoveredRow);

	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void ULCOSettingsWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	RowHighlight.SetHovered(nullptr);
}

UButton* ULCOSettingsWidget::GetTabButton(int32 Index) const
{
	return TabButtonNames.IsValidIndex(Index) ? Cast<UButton>(GetWidgetFromName(TabButtonNames[Index])) : nullptr;
}

UWidgetSwitcher* ULCOSettingsWidget::GetTabSwitcher() const
{
	return TabSwitcherName.IsNone() ? nullptr : Cast<UWidgetSwitcher>(GetWidgetFromName(TabSwitcherName));
}

UWidget* ULCOSettingsWidget::FindFirstFocusableWidget(UWidget* Root)
{
	if (!Root)
	{
		return nullptr;
	}

	const ESlateVisibility Visibility = Root->GetVisibility();
	if (Visibility == ESlateVisibility::Collapsed || Visibility == ESlateVisibility::Hidden || !Root->GetIsEnabled())
	{
		return nullptr;
	}

	// 조작 위젯 (버튼은 포커스를 받는 것만)
	if (const UButton* Button = Cast<UButton>(Root))
	{
		if (Button->GetIsFocusable())
		{
			return Root;
		}
	}
	else if (Root->IsA<USlider>() || Root->IsA<UCheckBox>() || Root->IsA<UComboBoxString>() || Root->IsA<UInputKeySelector>() || Root->IsA<USpinBox>())
	{
		return Root;
	}

	// 안쪽 UserWidget(키 설정 줄 등)
	if (const UUserWidget* UserWidget = Cast<UUserWidget>(Root))
	{
		return UserWidget->WidgetTree ? FindFirstFocusableWidget(UserWidget->WidgetTree->RootWidget) : nullptr;
	}

	// 패널 자식 순서대로
	if (const UPanelWidget* Panel = Cast<UPanelWidget>(Root))
	{
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			if (UWidget* Found = FindFirstFocusableWidget(Panel->GetChildAt(i)))
			{
				return Found;
			}
		}
	}

	return nullptr;
}

void ULCOSettingsWidget::HandleBackClicked()
{
	CloseSettings();
}

bool ULCOSettingsWidget::IsSettingsOpen() const
{
	return IsInViewport() || GetParent() != nullptr;
}

void ULCOSettingsWidget::CloseSettings()
{
	if (!IsSettingsOpen())
	{
		return;
	}

	RemoveFromParent();
	OnSettingsClosed.Broadcast();
}

void ULCOSettingsWidget::HandleLanguageChanged(FName NewLanguage)
{
	SelectCurrentLanguage();
	RefreshLocalizedTexts();
}

void ULCOSettingsWidget::BindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOSettingsWidget::UnbindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOSettingsWidget::HandleLanguageSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (SelectionType == ESelectInfo::Direct)
	{
		return;
	}
	ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		return;
	}

	for (const FLCOLanguageOption& Option : ULCOLocalizationSubsystem::GetLanguageOptions())
	{
		if (SelectedItem == Option.DisplayName)
		{
			const FName LanguageCode(Option.LanguageCode);
			const TWeakObjectPtr<ULCOLocalizationSubsystem> WeakLocalization(LocalizationSubsystem);
			// Let Slate finish handling the combo box input before rebuilding localized layouts.
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakLocalization, LanguageCode](float)
			{
				if (ULCOLocalizationSubsystem* Localization = WeakLocalization.Get())
				{
					Localization->SetLanguage(LanguageCode);
				}
				return false;
			}));
			break;
		}
	}

}

void ULCOSettingsWidget::InitializeLanguageOptions()
{
	if (!LanguageComboBox)
	{
		return;
	}

	LanguageComboBox->ClearOptions();
	for (const FLCOLanguageOption& Option : ULCOLocalizationSubsystem::GetLanguageOptions())
	{
		LanguageComboBox->AddOption(FString(Option.DisplayName));
	}
}

void ULCOSettingsWidget::SelectCurrentLanguage()
{
	if (!LanguageComboBox)
	{
		return;
	}

	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		LanguageComboBox->SetSelectedOption(FString(ULCOLocalizationSubsystem::GetLanguageOptions()[0].DisplayName));
		return;
	}

	LanguageComboBox->SetSelectedOption(FString(GetDisplayNameForLanguage(LocalizationSubsystem->GetLanguage())));
}

void ULCOSettingsWidget::HandleKeyMappingChanged(FName /*MappingName*/, FName /*SwappedMappingName*/)
{
	RefreshLocalizedTexts();
}

void ULCOSettingsWidget::RefreshLocalizedTexts()
{
	LCOControlHints::RefreshBackKeycaps(this, Txt_Keycap_Cancel);
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		return;
	}

	if (SettingsTitleText)
	{
		SettingsTitleText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_TITLE")));
	}

	if (LanguageText)
	{
		LanguageText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_LANGUAGE")));
	}

	if (GameplayText)
	{
		GameplayText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_GAMEPLAY")));
	}

	if (GraphicsText)
	{
		GraphicsText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_GRAPHICS")));
	}

	if (AudioText)
	{
		AudioText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_AUDIO")));
	}

	if (ControlsText)
	{
		ControlsText->SetText(LocalizationSubsystem->GetUIText(TEXT("SETTINGS_CONTROLS")));
	}

	if (BackButtonText)
	{
		BackButtonText->SetText(LocalizationSubsystem->GetUIText(TEXT("KEYHINT_BACK")));
	}
}
