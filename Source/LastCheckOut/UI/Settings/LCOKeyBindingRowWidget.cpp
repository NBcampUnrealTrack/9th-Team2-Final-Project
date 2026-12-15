#include "UI/Settings/LCOKeyBindingRowWidget.h"

#include "Components/InputKeySelector.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "UI/LCOGamepadGlyph.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"

void ULCOKeyBindingRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 키 선택 칸 위에 패드 버튼 그림을 겹칠 자리 (화면에 올라가기 전에 감쌈)
	if (KeySelector && WidgetTree && !PadGlyph)
	{
		if (UPanelWidget* Parent = KeySelector->GetParent())
		{
			const int32 Index = Parent->GetChildIndex(KeySelector);
			UOverlay* Wrap = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("KeySelectorGlyphWrap"));
			if (Index != INDEX_NONE && Parent->ReplaceChildAt(Index, Wrap))
			{
				if (UOverlaySlot* SelectorSlot = Wrap->AddChildToOverlay(KeySelector))
				{
					SelectorSlot->SetHorizontalAlignment(HAlign_Fill);
					SelectorSlot->SetVerticalAlignment(VAlign_Fill);
				}
				ULCOGamepadGlyph* Glyph = nullptr;
				UWidget* GlyphBox = ULCOGamepadGlyph::Create(WidgetTree, FKey(), 30.f, FLinearColor(0.9f, 0.87f, 0.8f, 1.f), &Glyph);
				if (UOverlaySlot* GlyphSlot = Wrap->AddChildToOverlay(GlyphBox))
				{
					GlyphSlot->SetHorizontalAlignment(HAlign_Center);
					GlyphSlot->SetVerticalAlignment(VAlign_Center);
				}
				GlyphBox->SetVisibility(ESlateVisibility::HitTestInvisible);
				PadGlyph = Glyph;
				PadGlyph->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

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
	CurrentKey = InKey;
	bGamepadRow = bGamepad;
	bGlyphShown = false;
	RefreshPadGlyph();
}

void ULCOKeyBindingRowWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshPadGlyph();
}

void ULCOKeyBindingRowWidget::RefreshPadGlyph()
{
	if (!PadGlyph || !KeySelector) return;
	const bool bShow = bGamepadRow && !KeySelector->GetIsSelectingKey() && ULCOGamepadGlyph::HasGlyph(CurrentKey);
	if (bShow == bGlyphShown && (!bShow || PadGlyph->GetKey() == CurrentKey)) return;
	bGlyphShown = bShow;
	if (!bHasOriginalTextStyle)
	{
		OriginalTextStyle = KeySelector->GetTextStyle();
		bHasOriginalTextStyle = true;
	}
	FTextBlockStyle Style = OriginalTextStyle;
	if (bShow)
	{
		// 글자는 투명하게 (칸 크기 유지), 그림을 위에
		Style.ColorAndOpacity = FSlateColor(FLinearColor::Transparent);
		Style.ShadowColorAndOpacity = FLinearColor::Transparent;
	}
	KeySelector->SetTextStyle(Style);
	PadGlyph->SetKey(CurrentKey);
	PadGlyph->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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
