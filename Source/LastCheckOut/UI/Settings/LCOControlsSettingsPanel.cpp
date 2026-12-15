#include "UI/Settings/LCOControlsSettingsPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UI/Settings/LCOKeyBindingRowWidget.h"

void ULCOControlsSettingsPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree || !KeyBindingList)
	{
		return;
	}

	DeviceHeader = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBox* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
	DeviceHeader->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	AddHeaderButton(Tabs, KeyboardTabLabel, TEXT("KeyboardTabRow"))->OnClicked.AddDynamic(this, &ThisClass::ShowKeyboardBindings);
	AddHeaderButton(Tabs, GamepadTabLabel, TEXT("GamepadTabRow"))->OnClicked.AddDynamic(this, &ThisClass::ShowGamepadBindings);

	// 패드 버튼 표시 방식: [패드 버튼 표시] [Xbox ▾] → 누르면 아래로 목록이 열림
	GamepadStyleBox = WidgetTree->ConstructWidget<UVerticalBox>();
	DeviceHeader->AddChildToVerticalBox(GamepadStyleBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	UHorizontalBox* StyleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	GamepadStyleBox->AddChildToVerticalBox(StyleRow);
	GamepadStyleCaption = WidgetTree->ConstructWidget<UTextBlock>();
	if (ResetKeysButtonText)
	{
		GamepadStyleCaption->SetFont(ResetKeysButtonText->GetFont());
		GamepadStyleCaption->SetColorAndOpacity(ResetKeysButtonText->GetColorAndOpacity());
	}
	UHorizontalBoxSlot* CaptionSlot = StyleRow->AddChildToHorizontalBox(GamepadStyleCaption);
	CaptionSlot->SetVerticalAlignment(VAlign_Center);
	CaptionSlot->SetPadding(FMargin(8.f, 0.f, 16.f, 0.f));
	AddHeaderButton(StyleRow, GamepadStyleValue, TEXT("GamepadStyleRow"))->OnClicked.AddDynamic(this, &ThisClass::ToggleGamepadStyleList);
	GamepadStyleList = WidgetTree->ConstructWidget<UVerticalBox>();
	GamepadStyleBox->AddChildToVerticalBox(GamepadStyleList)->SetPadding(FMargin(24.f, 4.f, 0.f, 0.f));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UHorizontalBox* OptionRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		GamepadStyleList->AddChildToVerticalBox(OptionRow)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		TObjectPtr<UTextBlock>& OptionLabel = GamepadStyleOptionLabels.AddDefaulted_GetRef();
		UButton* OptionButton = AddHeaderButton(OptionRow, OptionLabel, FName(*FString::Printf(TEXT("GamepadStyleOption%d"), Index)));
		if (Index == 0) OptionButton->OnClicked.AddDynamic(this, &ThisClass::SelectGamepadStyleXbox);
		else if (Index == 1) OptionButton->OnClicked.AddDynamic(this, &ThisClass::SelectGamepadStylePlayStation);
		else OptionButton->OnClicked.AddDynamic(this, &ThisClass::SelectGamepadStyleNintendo);
	}
	GamepadStyleList->SetVisibility(ESlateVisibility::Collapsed);

	SwapBar = WidgetTree->ConstructWidget<UHorizontalBox>();
	DeviceHeader->AddChildToVerticalBox(SwapBar)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	SwapQuestion = WidgetTree->ConstructWidget<UTextBlock>();
	SwapQuestion->SetAutoWrapText(true);
	if (ResetKeysButtonText)
	{
		SwapQuestion->SetFont(ResetKeysButtonText->GetFont());
		SwapQuestion->SetColorAndOpacity(ResetKeysButtonText->GetColorAndOpacity());
	}
	UHorizontalBoxSlot* QuestionSlot = SwapBar->AddChildToHorizontalBox(SwapQuestion);
	QuestionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	QuestionSlot->SetVerticalAlignment(VAlign_Center);
	QuestionSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
	AddHeaderButton(SwapBar, ConfirmLabel)->OnClicked.AddDynamic(this, &ThisClass::ConfirmGamepadSwap);
	DeclineButton = AddHeaderButton(SwapBar, DeclineLabel);
	DeclineButton->OnClicked.AddDynamic(this, &ThisClass::CancelGamepadSwap);
	SwapBar->SetVisibility(ESlateVisibility::Collapsed);

	// Keep the device tabs above a scroll area whenever the blueprint has a vertical layout around it.
	bool bInScroll = KeyBindingList->IsA<UScrollBox>();
	for (UWidget* Child = KeyBindingList; Child && Child->GetParent(); Child = Child->GetParent())
	{
		if (UVerticalBox* Layout = Cast<UVerticalBox>(Child->GetParent()); bInScroll && Layout)
		{
			Layout->InsertChildAt(Layout->GetChildIndex(Child), DeviceHeader);
			return;
		}
		bInScroll |= Child->GetParent()->IsA<UScrollBox>();
	}
	KeyBindingList->InsertChildAt(0, DeviceHeader);
}

UButton* ULCOControlsSettingsPanel::AddHeaderButton(UHorizontalBox* Row, TObjectPtr<UTextBlock>& Label, FName FocusRowName)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>();
	Label = WidgetTree->ConstructWidget<UTextBlock>();
	if (ResetKeysButtonText)
	{
		Label->SetFont(ResetKeysButtonText->GetFont());
		Label->SetColorAndOpacity(ResetKeysButtonText->GetColorAndOpacity());
	}
	if (ResetKeysButton)
	{
		Button->SetStyle(ResetKeysButton->GetStyle());
	}
	Button->AddChild(Label);
	UWidget* HeaderControl = Button;
	if (!FocusRowName.IsNone())
	{
		UBorder* FocusRow = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FocusRowName);
		FocusRow->SetBrushColor(FLinearColor::Transparent);
		FocusRow->SetPadding(FMargin(8.f, 3.f));
		FocusRow->AddChild(Button);
		HeaderControl = FocusRow;
	}
	Row->AddChildToHorizontalBox(HeaderControl)->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
	return Button;
}

void ULCOControlsSettingsPanel::NativeConstruct()
{
	Super::NativeConstruct();

	RegisterKeyBindingMappingContexts();
	SetKeyBindingMessage(FText::GetEmpty());
	RefreshLocalizedTexts();

	if (ResetKeysButton)
	{
		ResetKeysButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetKeysClicked);
		ResetKeysButton->OnClicked.AddDynamic(this, &ThisClass::HandleResetKeysClicked);
	}
}

void ULCOControlsSettingsPanel::NativeDestruct()
{
	if (ResetKeysButton)
	{
		ResetKeysButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetKeysClicked);
	}
	UnbindKeyBindingRows();
	KeyBindingRows.Reset();
	PendingAction = NAME_None;
	PendingOtherAction = NAME_None;
	PendingKey = FKey();

	Super::NativeDestruct();
}

void ULCOControlsSettingsPanel::RefreshLocalizedTexts()
{
	SetUIText(ControlsTitleText, TEXT("SETTINGS_CONTROLS_TITLE"));
	SetUIText(ResetKeysButtonText, TEXT("SETTINGS_RESET_DEFAULTS"));
	SetUIText(KeyboardTabLabel, TEXT("KEYBIND_DEVICE_KEYBOARD"));
	SetUIText(GamepadTabLabel, TEXT("KEYBIND_DEVICE_GAMEPAD"));
	SetUIText(ConfirmLabel, TEXT("KEYBIND_SWAP_CONFIRM"));
	SetUIText(DeclineLabel, TEXT("KEYBIND_SWAP_CANCEL"));
	if (KeyboardTabLabel && GamepadTabLabel)
	{
		KeyboardTabLabel->SetRenderOpacity(bShowGamepad ? 0.65f : 1.f);
		GamepadTabLabel->SetRenderOpacity(bShowGamepad ? 1.f : 0.65f);
	}
	RefreshGamepadSwap();
	RefreshGamepadStyleRow();
	
	RefreshKeyBindings();
}

void ULCOControlsSettingsPanel::RefreshGamepadStyleRow()
{
	if (!GamepadStyleBox) return;
	// 패드 버튼 표시는 게임플레이 탭 '조작 모드'로 통합됨
	GamepadStyleBox->SetVisibility(ESlateVisibility::Collapsed);
	(void)bShowGamepad;
	SetUIText(GamepadStyleCaption, TEXT("KEYBIND_GAMEPAD_STYLE"));
	const ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem();
	const ELCOGamepadStyle Current = Settings ? Settings->GetGamepadStyle() : ELCOGamepadStyle::Xbox;
	if (GamepadStyleValue)
	{
		GamepadStyleValue->SetText(FText::Format(FText::AsCultureInvariant(TEXT("{0}  ▾")), ULCOGameSettingsSubsystem::GetGamepadStyleName(Current)));
	}
	for (int32 Index = 0; Index < GamepadStyleOptionLabels.Num(); ++Index)
	{
		if (UTextBlock* Label = GamepadStyleOptionLabels[Index])
		{
			const ELCOGamepadStyle Style = static_cast<ELCOGamepadStyle>(Index);
			Label->SetText(ULCOGameSettingsSubsystem::GetGamepadStyleName(Style));
			Label->SetRenderOpacity(Style == Current ? 1.f : 0.65f);
		}
	}
}

void ULCOControlsSettingsPanel::ToggleGamepadStyleList()
{
	if (!GamepadStyleList) return;
	const bool bOpen = GamepadStyleList->GetVisibility() == ESlateVisibility::Collapsed;
	GamepadStyleList->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void ULCOControlsSettingsPanel::SelectGamepadStyleXbox() { SelectGamepadStyle(0); }
void ULCOControlsSettingsPanel::SelectGamepadStylePlayStation() { SelectGamepadStyle(1); }
void ULCOControlsSettingsPanel::SelectGamepadStyleNintendo() { SelectGamepadStyle(2); }

void ULCOControlsSettingsPanel::SelectGamepadStyle(uint8 Style)
{
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		Settings->SetGamepadStyle(static_cast<ELCOGamepadStyle>(Style));
	}
	if (GamepadStyleList) GamepadStyleList->SetVisibility(ESlateVisibility::Collapsed);
	PlayKeyRemapConfirmSound();
	// 패드 버튼 이름이 바뀌므로 목록도 다시 그림
	UnbindKeyBindingRows();
	KeyBindingRows.Reset();
	RefreshLocalizedTexts();
}

void ULCOControlsSettingsPanel::ShowKeyboardBindings()
{
	SelectDeviceTab(false);
}

void ULCOControlsSettingsPanel::ShowGamepadBindings()
{
	SelectDeviceTab(true);
}

void ULCOControlsSettingsPanel::SelectDeviceTab(bool bUseGamepad)
{
	if (bUseGamepad == bShowGamepad)
	{
		return;
	}
	CancelGamepadSwap();
	bShowGamepad = bUseGamepad;
	UnbindKeyBindingRows();
	KeyBindingRows.Reset();
	SetKeyBindingMessage(FText::GetEmpty());
	RefreshLocalizedTexts();
}

FReply ULCOControlsSettingsPanel::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (HasPendingGamepadSwap() && (InKeyEvent.GetKey() == EKeys::Escape
		|| ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey())))
	{
		if (!InKeyEvent.IsRepeat())
		{
			CancelGamepadSwap();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void ULCOControlsSettingsPanel::HandleGamepadKeySelected(FName Action, const FKey& Key)
{
	ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem();
	if (!Settings || HasPendingGamepadSwap())
	{
		return;
	}
	if (!ULCOGameSettingsSubsystem::CanBindGamepadKey(Key))
	{
		SetKeyBindingMessage(GetUIText(TEXT("KEYBIND_PAD_BUTTON_ONLY")));
		RefreshKeyBindings();
		return;
	}
	const FName OtherAction = Settings->FindGamepadActionForKey(Key);
	if (OtherAction.IsNone() || OtherAction == Action)
	{
		ApplyGamepadKey(Action, Key, false);
		return;
	}
	PendingAction = Action;
	PendingOtherAction = OtherAction;
	PendingKey = Key;
	SetKeyBindingMessage(FText::GetEmpty());
	RefreshKeyBindings();
	RefreshGamepadSwap();
	if (DeclineButton)
	{
		DeclineButton->SetUserFocus(GetOwningPlayer());
	}
}

void ULCOControlsSettingsPanel::RefreshGamepadSwap()
{
	if (SwapBar && SwapQuestion)
	{
		SwapBar->SetVisibility(HasPendingGamepadSwap() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (HasPendingGamepadSwap())
		{
			SwapQuestion->SetText(FText::Format(GetUIText(TEXT("KEYBIND_PAD_SWAP_PROMPT")),
				GetKeyBindingDisplayName(PendingAction, FText::FromName(PendingAction)),
				GetKeyBindingDisplayName(PendingOtherAction, FText::FromName(PendingOtherAction))));
		}
	}
}

void ULCOControlsSettingsPanel::ResolveGamepadSwap(bool bApply)
{
	if (!HasPendingGamepadSwap())
	{
		return;
	}
	const FName Action = PendingAction;
	const FKey Key = PendingKey;
	PendingAction = NAME_None;
	PendingOtherAction = NAME_None;
	PendingKey = FKey();
	if (bApply)
	{
		ApplyGamepadKey(Action, Key, true);
	}
	else
	{
		RefreshKeyBindings();
	}
	RefreshGamepadSwap();
	for (ULCOKeyBindingRowWidget* Binding : KeyBindingRows)
	{
		if (Binding && Binding->GetMappingName() == Action)
		{
			Binding->FocusKeySelector();
			return;
		}
	}
}

void ULCOControlsSettingsPanel::ConfirmGamepadSwap()
{
	ResolveGamepadSwap(true);
}

void ULCOControlsSettingsPanel::CancelGamepadSwap()
{
	ResolveGamepadSwap(false);
}

void ULCOControlsSettingsPanel::ApplyGamepadKey(FName Action, const FKey& Key, bool bAllowSwap)
{
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		const ELCOKeyRemapResult Result = Settings->RemapGamepadKey(Action, Key, bAllowSwap);
		if (Result == ELCOKeyRemapResult::Success || Result == ELCOKeyRemapResult::Swapped)
		{
			PlayKeyRemapConfirmSound();
		}
		const bool bFailed = Result == ELCOKeyRemapResult::Failed || Result == ELCOKeyRemapResult::Blocked;
		SetKeyBindingMessage(bFailed ? GetUIText(TEXT("KEYBIND_FAILED")) : FText::GetEmpty());
	}
	RefreshKeyBindings();
}

void ULCOControlsSettingsPanel::HandleKeyBindingRowKeySelected(FName MappingName, FKey NewKey)
{
	if (bShowGamepad)
	{
		HandleGamepadKeySelected(MappingName, NewKey);
		return;
	}

	ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings)
	{
		return;
	}

	FName SwappedMappingName;
	const ELCOKeyRemapResult Result = GameSettings->RemapKey(MappingName, NewKey, SwappedMappingName);
	UE_LOG(LogTemp, Warning, TEXT("[LCOControlsSettingsPanel] Key remap: %s -> %s (Result = %d, Swapped = %s)"),
		*MappingName.ToString(), *NewKey.ToString(), static_cast<int32>(Result), *SwappedMappingName.ToString());

	// 변경 성공(변경 / 교체)일 때만 확인 소리
	if (Result == ELCOKeyRemapResult::Success || Result == ELCOKeyRemapResult::Swapped)
	{
		PlayKeyRemapConfirmSound();
	}

	switch (Result)
	{
	case ELCOKeyRemapResult::Swapped:
		SetKeyBindingMessage(FText::Format(FTextFormat(GetUIText(TEXT("KEYBIND_SWAPPED"))),
			GetKeyBindingDisplayName(SwappedMappingName, FText::FromName(SwappedMappingName))));
		break;

	case ELCOKeyRemapResult::Blocked:
		SetKeyBindingMessage(GetUIText(TEXT("KEYBIND_BLOCKED")));
		break;

	case ELCOKeyRemapResult::Failed:
		SetKeyBindingMessage(GetUIText(TEXT("KEYBIND_FAILED")));
		break;

	default:
		SetKeyBindingMessage(FText::GetEmpty());
		break;
	}
	
	RefreshKeyBindings();
}

void ULCOControlsSettingsPanel::PlayKeyRemapConfirmSound()
{
	if (KeyRemapConfirmSound.IsNull())
	{
		return;
	}

	if (USoundBase* Sound = KeyRemapConfirmSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, Sound, KeyRemapConfirmVolume, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}

void ULCOControlsSettingsPanel::HandleResetKeysClicked()
{
	CancelGamepadSwap();
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		if (bShowGamepad)
		{
			GameSettings->ResetGamepadKeys();
		}
		else
		{
			GameSettings->ResetKeysToDefault();
		}
	}

	SetKeyBindingMessage(FText::GetEmpty());
	RefreshKeyBindings();
}

void ULCOControlsSettingsPanel::RegisterKeyBindingMappingContexts()
{
	ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings)
	{
		return;
	}

	for (UInputMappingContext* MappingContext : KeyBindingMappingContexts)
	{
		GameSettings->RegisterKeyMappingContext(MappingContext);
	}
}

void ULCOControlsSettingsPanel::RefreshKeyBindings()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!KeyBindingList || !GameSettings)
	{
		return;
	}

	if (!KeyBindingRowClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOControlsSettingsPanel] KeyBindingRowClass is not set"));
		return;
	}

	const TArray<FLCOKeyMappingInfo> Mappings = bShowGamepad ? GameSettings->GetGamepadMappings() : GameSettings->GetKeyMappings();
	const FText KeySelectionText = GetUIText(bShowGamepad ? TEXT("KEYBIND_PAD_PRESS") : TEXT("KEYBIND_PRESS_KEY"));
	
	if (KeyBindingRows.Num() != Mappings.Num())
	{
		UnbindKeyBindingRows();
		KeyBindingRows.Reset();
		for (UWidget* Child : KeyBindingList->GetAllChildren())
		{
			if (Child != DeviceHeader)
			{
				KeyBindingList->RemoveChild(Child);
			}
		}

		for (int32 Index = 0; Index < Mappings.Num(); ++Index)
		{
			ULCOKeyBindingRowWidget* Row = CreateWidget<ULCOKeyBindingRowWidget>(this, KeyBindingRowClass);
			if (!Row)
			{
				continue;
			}

			Row->OnKeySelected.AddDynamic(this, &ThisClass::HandleKeyBindingRowKeySelected);
			KeyBindingList->AddChild(Row);
			KeyBindingRows.Add(Row);
		}
	}

	for (int32 Index = 0; Index < Mappings.Num() && Index < KeyBindingRows.Num(); ++Index)
	{
		const FLCOKeyMappingInfo& Mapping = Mappings[Index];
		if (ULCOKeyBindingRowWidget* Row = KeyBindingRows[Index])
		{
			Row->SetKeyBinding(Mapping.MappingName, GetKeyBindingDisplayName(Mapping.MappingName, Mapping.DisplayName),
				Mapping.CurrentKey, KeySelectionText, bShowGamepad, Mapping.bEditable && !HasPendingGamepadSwap());
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOControlsSettingsPanel] Key bindings refreshed: Rows=%d"), KeyBindingRows.Num());
}

void ULCOControlsSettingsPanel::UnbindKeyBindingRows()
{
	for (ULCOKeyBindingRowWidget* Row : KeyBindingRows)
	{
		if (Row)
		{
			Row->OnKeySelected.RemoveDynamic(this, &ThisClass::HandleKeyBindingRowKeySelected);
		}
	}
}

FText ULCOControlsSettingsPanel::GetKeyBindingDisplayName(FName MappingName, const FText& Fallback) const
{
	const FString TextKey = FString(TEXT("KEYBIND_")) + MappingName.ToString().ToUpper();
	const FText Text = GetUIText(FName(*TextKey));
	return Text.ToString() == TextKey ? Fallback : Text;
}

void ULCOControlsSettingsPanel::SetKeyBindingMessage(const FText& Message)
{
	if (KeyBindingMessageText)
	{
		KeyBindingMessageText->SetText(Message);
	}
}
