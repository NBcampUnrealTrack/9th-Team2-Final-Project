#include "UI/Settings/LCOKeyBindingRowWidget.h"

#include "Components/InputKeySelector.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"

void ULCOKeyBindingRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (KeySelector)
	{
		KeySelector->SetAllowModifierKeys(false);
		KeySelector->SetAllowGamepadKeys(false);
		KeySelector->SetEscapeKeys({ EKeys::Escape });

		KeySelector->OnKeySelected.RemoveDynamic(this, &ThisClass::HandleKeySelected);
		KeySelector->OnKeySelected.AddDynamic(this, &ThisClass::HandleKeySelected);
	}
}

void ULCOKeyBindingRowWidget::SetKeyBinding(FName InMappingName, const FText& InDisplayName, const FKey& InKey, const FText& KeySelectionText, bool bGamepad, bool bEditable)
{
	MappingName = InMappingName;

	if (ActionNameText)
	{
		ActionNameText->SetText(InDisplayName);
	}

	if (KeySelector)
	{
		bUpdatingKey = true;
		KeySelector->SetAllowGamepadKeys(bGamepad);
		KeySelector->SetEscapeKeys(bGamepad ? TArray<FKey>{ EKeys::Escape, EKeys::Gamepad_FaceButton_Right } : TArray<FKey>{ EKeys::Escape });
		KeySelector->SetIsEnabled(bEditable);
		KeySelector->SetToolTipText(bGamepad ? ULCOGameSettingsSubsystem::GetGamepadButtonLabel(InKey) : FText::GetEmpty());
		KeySelector->SetKeySelectionText(KeySelectionText);
		KeySelector->SetSelectedKey(FInputChord(InKey));
		bUpdatingKey = false;
	}
}

void ULCOKeyBindingRowWidget::FocusKeySelector()
{
	if (KeySelector && KeySelector->GetIsEnabled())
	{
		KeySelector->SetUserFocus(GetOwningPlayer());
	}
}

void ULCOKeyBindingRowWidget::HandleKeySelected(FInputChord SelectedKey)
{
	if (bUpdatingKey)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOKeyBindingRow] %s key selected: %s"), *MappingName.ToString(), *SelectedKey.Key.ToString());
	OnKeySelected.Broadcast(MappingName, SelectedKey.Key);
}
