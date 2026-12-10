#include "UI/Settings/LCOGameplaySettingsPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Layout/WidgetPath.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/ButtonSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "UI/LCOModalStyle.h"
#include "UI/LCOSaveSlotsWidget.h"
#include "Components/CheckBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"

namespace
{
	const FButtonStyle& GetDeleteSaveStyle(bool bFocused)
	{
		static const FButtonStyle Idle = FButtonStyle(LCOModalStyle::ButtonStyle(false))
			.SetNormal(LCOModalStyle::Outline(FLinearColor::Transparent, FLinearColor::Transparent));
		return bFocused ? LCOModalStyle::ButtonStyle(true) : Idle;
	}
}

void ULCOGameplaySettingsPanel::BuildGameplayToggleRow(FName RowName, int32 RowOffset,
	TObjectPtr<UTextBlock>& Label, TObjectPtr<UCheckBox>& CheckBox)
{
	if (CheckBox || !WidgetTree || !CameraShakeText || !CameraShakeCheckBox) return;

	const USizeBox* ExistingSize = Cast<USizeBox>(GetWidgetFromName(TEXT("RowSize_CameraShakeRow")));
	const UBorder* ExistingBorder = Cast<UBorder>(GetWidgetFromName(TEXT("CameraShakeRow")));
	const UHorizontalBox* ExistingContents = Cast<UHorizontalBox>(CameraShakeText->GetParent());
	const USizeBox* ExistingControl = Cast<USizeBox>(CameraShakeCheckBox->GetParent());
	const UImage* ExistingDivider = Cast<UImage>(GetWidgetFromName(TEXT("Img_Div_CameraShakeRow")));
	UVerticalBox* Layout = ExistingSize ? Cast<UVerticalBox>(ExistingSize->GetParent()) : nullptr;
	if (!Layout || !ExistingBorder || !ExistingContents || !ExistingControl || !ExistingDivider) return;

	USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>();
	RowSize->SetHeightOverride(ExistingSize->GetHeightOverride());
	UBorder* Row = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), RowName);
	Row->SetBrush(ExistingBorder->Background);
	Row->SetBrushColor(ExistingBorder->GetBrushColor());
	Row->SetPadding(ExistingBorder->GetPadding());
	RowSize->AddChild(Row, ExistingBorder->Slot);

	UHorizontalBox* Contents = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChild(Contents, ExistingContents->Slot);

	Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetFont(CameraShakeText->GetFont());
	Label->SetColorAndOpacity(CameraShakeText->GetColorAndOpacity());
	Contents->AddChild(Label, CameraShakeText->Slot);

	USizeBox* Control = WidgetTree->ConstructWidget<USizeBox>();
	Control->SetWidthOverride(ExistingControl->GetWidthOverride());
	Contents->AddChild(Control, ExistingControl->Slot);
	CheckBox = WidgetTree->ConstructWidget<UCheckBox>();
	CheckBox->SetWidgetStyle(CameraShakeCheckBox->GetWidgetStyle());
	Control->AddChild(CheckBox, CameraShakeCheckBox->Slot);

	UImage* Divider = WidgetTree->ConstructWidget<UImage>();
	Divider->SetBrush(ExistingDivider->GetBrush());
	Divider->SetVisibility(ExistingDivider->GetVisibility());
	const int32 InsertionIndex = Layout->GetChildIndex(ExistingDivider) + 1 + RowOffset;
	Layout->InsertChildAt(InsertionIndex, RowSize, ExistingSize->Slot);
	Layout->InsertChildAt(InsertionIndex + 1, Divider, ExistingDivider->Slot);
}

TSharedRef<SWidget> ULCOGameplaySettingsPanel::RebuildWidget()
{
	if (UImage* Divider = Cast<UImage>(GetWidgetFromName(TEXT("Img_Div_LookSensitivityRow"))))
	{
		// Keep this divider visible when the options menu is scaled below its design size.
		FSlateBrush Brush = Divider->GetBrush();
		Brush.SetImageSize(FVector2D(1.f, 2.f));
		Divider->SetBrush(Brush);
	}
	BuildGameplayToggleRow(TEXT("HideGameplayUIRow"), 0, HideGameplayUIText, HideGameplayUICheckBox);
	BuildGameplayToggleRow(TEXT("GamepadControlHintsRow"), 2, GamepadControlHintsText, GamepadControlHintsCheckBox);
	if (HideGameplayUICheckBox) HideGameplayUICheckBox->SetToolTipText(FText::AsCultureInvariant(TEXT("F10")));
	if (WidgetTree && WidgetTree->RootWidget && !DeleteSaveButton)
	{
		UWidget* ExistingRoot = WidgetTree->RootWidget;
		UOverlay* Layout = WidgetTree->ConstructWidget<UOverlay>();
		WidgetTree->RootWidget = Layout;
		UOverlaySlot* Content = Layout->AddChildToOverlay(ExistingRoot);
		Content->SetHorizontalAlignment(HAlign_Fill);
		Content->SetVerticalAlignment(VAlign_Fill);
		DeleteSaveButton = WidgetTree->ConstructWidget<UButton>();
		DeleteSaveButton->SetStyle(GetDeleteSaveStyle(false));
		DeleteSaveText = WidgetTree->ConstructWidget<UTextBlock>();
		if (ResetDefaultsButtonText) DeleteSaveText->SetFont(ResetDefaultsButtonText->GetFont());
		DeleteSaveText->SetColorAndOpacity(LCOModalStyle::Text);
		CastChecked<UButtonSlot>(DeleteSaveButton->AddChild(DeleteSaveText))->SetPadding(FMargin(14.f, 6.f));
		UOverlaySlot* Footer = Layout->AddChildToOverlay(DeleteSaveButton);
		Footer->SetHorizontalAlignment(HAlign_Right);
		Footer->SetVerticalAlignment(VAlign_Bottom);
		Footer->SetPadding(FMargin(0.f, 0.f, 14.f, 16.f));
	}
	return Super::RebuildWidget();
}

void ULCOGameplaySettingsPanel::NativeConstruct()
{
	Super::NativeConstruct();

	InitializeControls();
	BindControls();
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		Settings->OnSettingsChanged.AddUniqueDynamic(this, &ThisClass::RefreshGameplayToggles);
	}
	UWidget* LastGameplayControl = CameraShakeCheckBox;
	for (UCheckBox* CheckBox : { HideGameplayUICheckBox.Get(), GamepadControlHintsCheckBox.Get() })
	{
		if (!CheckBox) continue;
		if (LastGameplayControl)
		{
			LastGameplayControl->SetNavigationRuleExplicit(EUINavigation::Down, CheckBox);
			CheckBox->SetNavigationRuleExplicit(EUINavigation::Up, LastGameplayControl);
		}
		LastGameplayControl = CheckBox;
	}
	if (DeleteSaveButton)
	{
		DeleteSaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSaveDeletion);
		if (ResetDefaultsButton)
		{
			ResetDefaultsButton->SetNavigationRuleExplicit(EUINavigation::Right, DeleteSaveButton);
			DeleteSaveButton->SetNavigationRuleExplicit(EUINavigation::Left, ResetDefaultsButton);
		}
		if (LastGameplayControl)
		{
			LastGameplayControl->SetNavigationRuleExplicit(EUINavigation::Down, DeleteSaveButton);
			DeleteSaveButton->SetNavigationRuleExplicit(EUINavigation::Up, LastGameplayControl);
		}
	}
	RefreshLocalizedTexts();

	UE_LOG(LogTemp, Warning, TEXT("[LCOGameplaySettingsPanel] Bound: Sensitivity=%s InvertY=%s ResetDefaults=%s"),
		LookSensitivitySlider ? TEXT("O") : TEXT("X"), InvertLookYCheckBox ? TEXT("O") : TEXT("X"),
		ResetDefaultsButton ? TEXT("O") : TEXT("X"));
}

void ULCOGameplaySettingsPanel::NativeDestruct()
{
	if (DeleteSaveButton) DeleteSaveButton->OnClicked.RemoveDynamic(this, &ThisClass::OpenSaveDeletion);
	if (SaveDeletionWidget) SaveDeletionWidget->RemoveFromParent();
	SaveDeletionWidget = nullptr;
	UnbindControls();
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		Settings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::RefreshGameplayToggles);
	}
	Super::NativeDestruct();
}

void ULCOGameplaySettingsPanel::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& Event)
{
	Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, Event);
	if (!DeleteSaveButton) return;
	const TSharedPtr<SWidget> Button = DeleteSaveButton->GetCachedWidget();
	if (!Button) return;
	const bool bWasFocused = PreviousFocusPath.ContainsWidget(Button.Get());
	const bool bIsFocused = NewWidgetPath.ContainsWidget(Button.Get());
	if (bWasFocused != bIsFocused) DeleteSaveButton->SetStyle(GetDeleteSaveStyle(bIsFocused));
}

void ULCOGameplaySettingsPanel::RefreshLocalizedTexts()
{
	SetUIText(GameplayTitleText, TEXT("SETTINGS_GAMEPLAY_TITLE"));
	SetUIText(LookSensitivityText, TEXT("SETTINGS_LOOK_SENSITIVITY"));
	SetUIText(InvertLookYText, TEXT("SETTINGS_INVERT_LOOK_Y"));
	SetUIText(CameraShakeText, TEXT("SETTINGS_CAMERA_SHAKE"));
	SetUIText(HideGameplayUIText, TEXT("SETTINGS_HIDE_GAMEPLAY_UI"));
	SetUIText(GamepadControlHintsText, TEXT("SETTINGS_GAMEPAD_CONTROL_MODE"));
	SetUIText(ResetDefaultsButtonText, TEXT("SETTINGS_RESET_DEFAULTS"));
	SetUIText(DeleteSaveText, TEXT("SAVE_SLOTS_DELETE"));
}

void ULCOGameplaySettingsPanel::OpenSaveDeletion()
{
	if (SaveDeletionWidget || !GetOwningPlayer()) return;
	SaveDeletionWidget = CreateWidget<ULCOSaveSlotsWidget>(GetOwningPlayer(), ULCOSaveSlotsWidget::StaticClass());
	if (!SaveDeletionWidget) return;
	SaveDeletionWidget->OnClosed.BindUObject(this, &ThisClass::CloseSaveDeletion);
	SaveDeletionWidget->OpenForDeletion(100);
}

void ULCOGameplaySettingsPanel::CloseSaveDeletion()
{
	SaveDeletionWidget = nullptr;
	if (DeleteSaveButton && GetOwningPlayer()) DeleteSaveButton->SetUserFocus(GetOwningPlayer());
}

void ULCOGameplaySettingsPanel::HandleLookSensitivityChanged(float Value)
{
	if (bUpdatingControls)
	{
		return;
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetLookSensitivity(Value);
	}
	RefreshSensitivityValueText();
}

void ULCOGameplaySettingsPanel::HandleInvertLookYChanged(bool bIsChecked)
{
	if (bUpdatingControls)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGameplaySettingsPanel] Invert look Y changed: %s"), bIsChecked ? TEXT("true") : TEXT("false"));
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetInvertLookY(bIsChecked);
	}
}

void ULCOGameplaySettingsPanel::HandleCameraShakeChanged(bool bIsChecked)
{
	if (bUpdatingControls)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGameplaySettingsPanel] Camera shake changed: %s"), bIsChecked ? TEXT("true") : TEXT("false"));
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetCameraShakeEnabled(bIsChecked);
	}
}

void ULCOGameplaySettingsPanel::HandleHideGameplayUIChanged(bool bIsChecked)
{
	if (bUpdatingControls) return;
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		Settings->SetGameplayUIHidden(bIsChecked);
	}
}

void ULCOGameplaySettingsPanel::HandleGamepadControlHintsChanged(bool bIsChecked)
{
	if (bUpdatingControls) return;
	if (ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem())
	{
		Settings->SetUseGamepadControlHints(bIsChecked);
	}
}

void ULCOGameplaySettingsPanel::RefreshGameplayToggles()
{
	const ULCOGameSettingsSubsystem* Settings = GetGameSettingsSubsystem();
	if (!Settings) return;
	TGuardValue<bool> Updating(bUpdatingControls, true);
	if (HideGameplayUICheckBox) HideGameplayUICheckBox->SetIsChecked(Settings->IsGameplayUIHidden());
	if (GamepadControlHintsCheckBox) GamepadControlHintsCheckBox->SetIsChecked(Settings->UsesGamepadControlHints());
}

void ULCOGameplaySettingsPanel::HandleResetDefaultsClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[LCOGameplaySettingsPanel] Reset defaults clicked"));

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->ResetGameplayToDefaults();
	}

	InitializeControls();
}

void ULCOGameplaySettingsPanel::BindControls()
{
	if (GamepadControlHintsCheckBox)
	{
		GamepadControlHintsCheckBox->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::HandleGamepadControlHintsChanged);
	}

	if (HideGameplayUICheckBox)
	{
		HideGameplayUICheckBox->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::HandleHideGameplayUIChanged);
	}

	if (LookSensitivitySlider)
	{
		LookSensitivitySlider->OnValueChanged.RemoveDynamic(this, &ThisClass::HandleLookSensitivityChanged);
		LookSensitivitySlider->OnValueChanged.AddDynamic(this, &ThisClass::HandleLookSensitivityChanged);
	}

	if (InvertLookYCheckBox)
	{
		InvertLookYCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleInvertLookYChanged);
		InvertLookYCheckBox->OnCheckStateChanged.AddDynamic(this, &ThisClass::HandleInvertLookYChanged);
	}

	if (CameraShakeCheckBox)
	{
		CameraShakeCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleCameraShakeChanged);
		CameraShakeCheckBox->OnCheckStateChanged.AddDynamic(this, &ThisClass::HandleCameraShakeChanged);
	}

	if (ResetDefaultsButton)
	{
		ResetDefaultsButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetDefaultsClicked);
		ResetDefaultsButton->OnClicked.AddDynamic(this, &ThisClass::HandleResetDefaultsClicked);
	}
}

void ULCOGameplaySettingsPanel::UnbindControls()
{
	if (GamepadControlHintsCheckBox)
	{
		GamepadControlHintsCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleGamepadControlHintsChanged);
	}

	if (HideGameplayUICheckBox)
	{
		HideGameplayUICheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleHideGameplayUIChanged);
	}

	if (LookSensitivitySlider)
	{
		LookSensitivitySlider->OnValueChanged.RemoveDynamic(this, &ThisClass::HandleLookSensitivityChanged);
	}

	if (InvertLookYCheckBox)
	{
		InvertLookYCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleInvertLookYChanged);
	}

	if (CameraShakeCheckBox)
	{
		CameraShakeCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleCameraShakeChanged);
	}

	if (ResetDefaultsButton)
	{
		ResetDefaultsButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetDefaultsClicked);
	}
}

void ULCOGameplaySettingsPanel::InitializeControls()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOGameplaySettingsPanel] Missing game settings subsystem"));
		return;
	}

	bUpdatingControls = true;
	if (LookSensitivitySlider)
	{
		LookSensitivitySlider->SetMinValue(ULCOGameSettingsSubsystem::MinLookSensitivity);
		LookSensitivitySlider->SetMaxValue(ULCOGameSettingsSubsystem::MaxLookSensitivity);
		LookSensitivitySlider->SetStepSize(0.1f);
		LookSensitivitySlider->SetValue(GameSettings->GetLookSensitivity());
	}
	if (InvertLookYCheckBox)
	{
		InvertLookYCheckBox->SetIsChecked(GameSettings->IsInvertLookY());
	}
	if (CameraShakeCheckBox)
	{
		CameraShakeCheckBox->SetIsChecked(GameSettings->IsCameraShakeEnabled());
	}
	bUpdatingControls = false;

	RefreshGameplayToggles();
	RefreshSensitivityValueText();
}

void ULCOGameplaySettingsPanel::RefreshSensitivityValueText()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (GameSettings && LookSensitivityValueText)
	{
		LookSensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), GameSettings->GetLookSensitivity())));
	}
}
