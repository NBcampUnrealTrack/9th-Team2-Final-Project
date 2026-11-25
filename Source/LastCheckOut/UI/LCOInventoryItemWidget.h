#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOInventoryItemWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOInventoryItemSelected, FName, ItemID);

// 인벤토리 아이템 한 칸
// 소비 아이템은 얻으면 Q 휠 퀵슬롯에 자동 등록됨 (인벤토리에서 끌어 놓는 등록 없음)
// 마우스를 올리면 선택 테두리(Img_Selected) 표시, 내리면 숨김
// 마우스를 올리면 TooltipWidgetClass(WBP_ItemTooltip)로 설명 창 표시
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOInventoryItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void SetItem(FName InItemID, int32 InQuantity, const FText& InDisplayName, UTexture2D* InIcon);

	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	FName GetItemID() const { return ItemID; }

	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	int32 GetQuantity() const { return Quantity; }

	// 선택 표시 (Img_Selected 보이기 + BP 이벤트)
	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void SetSelected(bool bInSelected);

	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	bool IsSelected() const { return bSelected; }

	// 좌클릭으로 선택했을 때 (인벤토리 창이 바인딩해서 상세 설명 표시)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Inventory")
	FOnLCOInventoryItemSelected OnItemSelected;

protected:
	// 마우스를 올리면 테두리 표시 (툴팁과 같이 동작)
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ItemButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QuantityText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> ItemIconImage;

	// 선택 테두리 / 배경 (선택된 아이템만 표시) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Selected;

	// 선택 상태가 바뀔 때 (BP 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Inventory")
	void OnSelectedChanged(bool bInSelected);

	// 마우스를 올렸을 때 뜨는 설명 창 (WBP_ItemTooltip). 비워두면 툴팁 없음
	// WBP 안에 Img_TooltipIcon / Txt_TooltipName / Txt_TooltipDescription 이름으로 배치 (전부 선택)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Inventory")
	TSubclassOf<UUserWidget> TooltipWidgetClass;

private:
	// 툴팁 생성 / 내용 채우기 (SetItem에서 호출)
	void RefreshTooltip();

	// 설명: Items.csv의 "아이템ID_DESC" → 없으면 DT_ItemData의 Description
	FText ResolveDescription() const;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ItemTooltipWidget;

	UPROPERTY(Transient)
	FText DisplayName;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Icon;

	UPROPERTY(Transient)
	FName ItemID;

	UPROPERTY(Transient)
	int32 Quantity = 0;

	bool bSelected = false;
};
