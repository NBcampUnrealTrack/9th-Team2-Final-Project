#include "UI/LCOQuickSlotEntryWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"

void ULCOQuickSlotEntryWidget::SetSlotData(int32 InSlotIndex, FName InItemID, UTexture2D* InIcon, const FText& InItemName, int32 InCount)
{
	SlotIndex = InSlotIndex;
	ItemID = InItemID;
	ItemName = InItemName;

	const bool bHasItem = !ItemID.IsNone();
	const bool bUsable = bHasItem && InCount > 0;

	if (Img_Icon)
	{
		if (bHasItem && InIcon)
		{
			Img_Icon->SetBrushFromTexture(InIcon);
			Img_Icon->SetRenderOpacity(bUsable ? 1.f : UnusableOpacity);
			Img_Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Img_Icon->SetVisibility(ESlateVisibility::Hidden);
		}
	}

	if (Txt_Count)
	{
		// 소비 칸은 1개여도 "x1" (카메라 / 손전등 칸은 SlotIndex가 없어서 표시 안 함)
		if (bHasItem && SlotIndex != INDEX_NONE && InCount > 0)
		{
			Txt_Count->SetText(FText::Format(FText::FromString(TEXT("x{0}")), FText::AsNumber(InCount)));
			Txt_Count->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			// 접어서 아이콘이 칸 가운데 오도록
			Txt_Count->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	OnSlotDataChanged(bHasItem, bUsable);
}

void ULCOQuickSlotEntryWidget::SetHighlighted(bool bInHighlighted)
{
	bHighlighted = bInHighlighted;
	OnHighlightChanged(bHighlighted);
}

void ULCOQuickSlotEntryWidget::SetLabel(const FText& InLabel)
{
	const bool bShow = !InLabel.IsEmpty();

	if (Txt_Label)
	{
		Txt_Label->SetText(InLabel);
		Txt_Label->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	// 글자를 보일 때는 아이콘 숨김
	if (Img_Icon && bShow && Txt_Label)
	{
		Img_Icon->SetVisibility(ESlateVisibility::Hidden);
	}
}

void ULCOQuickSlotEntryWidget::SetLightMode(bool bShow, bool bUV, const FText& NormalText, const FText& UVText)
{
	bShowLightMode = bShow && LightModeBox != nullptr;

	if (LightModeBox)
	{
		LightModeBox->SetVisibility(bShowLightMode ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (Txt_ModeNormal)
	{
		Txt_ModeNormal->SetText(NormalText);
		Txt_ModeNormal->SetColorAndOpacity(FSlateColor(bUV ? ModeInactiveColor : ModeActiveColor));
	}

	if (Txt_ModeUV)
	{
		Txt_ModeUV->SetText(UVText);
		Txt_ModeUV->SetColorAndOpacity(FSlateColor(bUV ? ModeActiveColor : ModeInactiveColor));
	}

	// 모드 글자를 보일 때는 아이콘 숨김
	if (Img_Icon && bShowLightMode)
	{
		Img_Icon->SetVisibility(ESlateVisibility::Hidden);
	}
}
