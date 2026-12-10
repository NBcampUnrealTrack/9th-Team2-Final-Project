#include "UI/LCOInventoryItemWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Inventory/InventoryComponent.h"
#include "Item/ItemData.h"
#include "Localization/LCOLocalizationSubsystem.h"

void ULCOInventoryItemWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ItemButton)
	{
		ItemButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleItemButtonClicked);
		ItemButton->OnClicked.AddDynamic(this, &ThisClass::HandleItemButtonClicked);
	}
}

void ULCOInventoryItemWidget::HandleItemButtonClicked()
{
	if (!ItemID.IsNone())
	{
		OnItemSelected.Broadcast(ItemID);
	}
}

void ULCOInventoryItemWidget::SetItem(FName InItemID, int32 InQuantity, const FText& InDisplayName, UTexture2D* InIcon)
{
	ItemID = InItemID;
	Quantity = InQuantity;
	DisplayName = InDisplayName;
	Icon = InIcon;

	if (ItemNameText)
	{
		ItemNameText->SetText(InDisplayName);
	}

	// 빈 칸이면 채움 표시 숨김
	if (Img_SlotFilled)
	{
		Img_SlotFilled->SetVisibility(ItemID.IsNone() ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}

	if (QuantityText)
	{
		// 수량은 2개 이상일 때만 표시
		QuantityText->SetText(FText::AsNumber(Quantity));
		QuantityText->SetVisibility(Quantity >= 2 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (ItemIconImage)
	{
		if (InIcon)
		{
			ItemIconImage->SetBrushFromTexture(InIcon);
			ItemIconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			ItemIconImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	RefreshTooltip();
}

void ULCOInventoryItemWidget::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	ApplySelectionVisual();
	OnSelectedChanged(bSelected);
}

void ULCOInventoryItemWidget::ApplySelectionVisual()
{
	if (Img_Selected)
	{
		Img_Selected->SetVisibility((bSelected || bHovered) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	if (Img_Focus)
	{
		Img_Focus->SetVisibility((bFocused && !bHovered) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

UWidget* ULCOInventoryItemWidget::GetFocusTarget()
{
	if (ItemButton)
	{
		return ItemButton;
	}
	return this;
}

void ULCOInventoryItemWidget::FocusSlot()
{
	if (ItemButton)
	{
		ItemButton->SetKeyboardFocus();
	}
	else
	{
		SetKeyboardFocus();
	}
}

void ULCOInventoryItemWidget::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnAddedToFocusPath(InFocusEvent);
	bFocused = true;
	ApplySelectionVisual();
}

void ULCOInventoryItemWidget::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnRemovedFromFocusPath(InFocusEvent);
	bFocused = false;
	ApplySelectionVisual();
}

// (삭제) 퀵슬롯 드래그: GetQuickSlotComponent / CanDragToQuickSlot / NativeOnPreviewMouseButtonDown / NativeOnDragDetected
//        모든 아이템의 클릭은 ItemButton OnClicked → HandleItemButtonClicked 하나로 처리

// ======================================================================
// 마우스 올리기 → 테두리
// ======================================================================

void ULCOInventoryItemWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bHovered = true;
	ApplySelectionVisual();
}

void ULCOInventoryItemWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bHovered = false;
	ApplySelectionVisual();
}

// ======================================================================
// 툴팁 (마우스를 올리면 설명 창)
// ======================================================================

void ULCOInventoryItemWidget::RefreshTooltip()
{
	if (!TooltipWidgetClass || ItemID.IsNone())
	{
		SetToolTip(nullptr);
		return;
	}

	// 툴팁 위젯은 한 번만 만들고 내용만 바꿔서 재사용
	if (!ItemTooltipWidget)
	{
		ItemTooltipWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), TooltipWidgetClass);
	}

	if (!ItemTooltipWidget)
	{
		return;
	}

	if (UImage* TooltipIcon = Cast<UImage>(ItemTooltipWidget->GetWidgetFromName(TEXT("Img_TooltipIcon"))))
	{
		if (Icon)
		{
			TooltipIcon->SetBrushFromTexture(Icon);
			TooltipIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			TooltipIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (UTextBlock* TooltipName = Cast<UTextBlock>(ItemTooltipWidget->GetWidgetFromName(TEXT("Txt_TooltipName"))))
	{
		TooltipName->SetText(DisplayName);
	}

	if (UTextBlock* TooltipDescription = Cast<UTextBlock>(ItemTooltipWidget->GetWidgetFromName(TEXT("Txt_TooltipDescription"))))
	{
		TooltipDescription->SetText(ResolveDescription());
	}

	// 엔진 내장 툴팁: 마우스를 올리면 커서 옆에 표시, 드래그 중에는 자동으로 숨김
	SetToolTip(ItemTooltipWidget);
}

FText ULCOInventoryItemWidget::ResolveDescription() const
{
	// Items.csv에 "아이템ID_DESC" 키가 있으면 번역 문구 우선
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			const FName DescKey(*FString::Printf(TEXT("%s_DESC"), *ItemID.ToString()));
			const FText LocalizedDesc = Localization->GetItemText(DescKey);
			if (!LocalizedDesc.IsEmpty())
			{
				return LocalizedDesc;
			}
		}
	}

	// 없으면 DT_ItemData의 Description
	const APawn* Pawn = GetOwningPlayerPawn();
	const UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Description : FText::GetEmpty();
}
