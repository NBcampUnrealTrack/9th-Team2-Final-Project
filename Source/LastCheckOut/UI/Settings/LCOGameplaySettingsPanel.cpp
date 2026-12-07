#include "UI/Settings/LCOGameplaySettingsPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Layout/WidgetPath.h"
#include "Components/Button.h"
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

TSharedRef<SWidget> ULCOGameplaySettingsPanel::RebuildWidget()
{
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
	if (DeleteSaveButton)
	{
		DeleteSaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSaveDeletion);
		if (ResetDefaultsButton)
		{
			ResetDefaultsButton->SetNavigationRuleExplicit(EUINavigation::Right, DeleteSaveButton);
			DeleteSaveButton->SetNavigationRuleExplicit(EUINavigation::Left, ResetDefaultsButton);
		}
		if (CameraShakeCheckBox)
		{
			CameraShakeCheckBox->SetNavigationRuleExplicit(EUINavigation::Down, DeleteSaveButton);
			DeleteSaveButton->SetNavigationRuleExplicit(EUINavigation::Up, CameraShakeCheckBox);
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
