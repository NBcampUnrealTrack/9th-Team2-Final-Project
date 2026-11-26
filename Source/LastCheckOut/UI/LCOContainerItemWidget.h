#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOContainerItemWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture2D;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOContainerItemClicked, FName, ItemID, int32, Quantity);

// 마우스를 올리거나 키보드 / 패드 포커스가 칸에 들어왔을 때 (빈 칸이면 ItemID = None)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOContainerItemHighlighted, FName, ItemID);

// 상자 아이템 한 칸
// 마우스를 올리면 테두리(Img_Selected) + 설명 툴팁(TooltipWidgetClass, 인벤토리와 같은 WBP_ItemTooltip 사용)
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOContainerItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void SetItem(FName InItemID, int32 InQuantity, const FText& InDisplayName, UTexture2D* InIcon);

	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	FName GetItemID() const { return ItemID; }

	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	int32 GetQuantity() const { return Quantity; }

	// 좌클릭 / Enter (ItemButton 클릭) → 수납장 창이 바로 꺼냄
	UPROPERTY(BlueprintAssignable, Category = "LCO|Container")
	FOnLCOContainerItemClicked OnItemClicked;

	// 마우스를 올림 / 키보드 포커스가 들어옴 → 수납장 창이 오른쪽 상세를 이 아이템으로
	UPROPERTY(BlueprintAssignable, Category = "LCO|Container")
	FOnLCOContainerItemHighlighted OnItemHighlighted;

	// 선택 표시 (Img_Selected)
	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void SetSelected(bool bInSelected);

	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	bool IsSelected() const { return bSelected; }

	// 빈 칸인지 (SetItem에 None을 넣으면 빈 칸)
	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	bool IsEmptySlot() const { return ItemID.IsNone(); }

	// 이 칸에 키보드 / 패드 포커스 주기 (ItemButton이 있으면 버튼에)
	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void FocusSlot();

protected:
	virtual void NativeOnInitialized() override;

	// 마우스를 올리면 테두리 표시 (툴팁과 같이 동작)
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// 키보드 포커스 표시 (Img_Focus) + 수납장 창에 알림
	virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ItemButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QuantityText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> ItemIconImage;

	// 마우스를 올렸을 때 / 선택된 칸 테두리 (인벤토리 칸과 같음, 0.85) - 없어도 동작 (평소 Hidden)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Selected;

	// 아이템이 있는 칸만 보이는 테두리 / 배경 (빈 칸과 구분) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_SlotFilled;

	// 키보드 / 패드 포커스 테두리 - 없어도 동작. 마우스를 올린 동안에는 숨김
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus;

	// 마우스를 올렸을 때 뜨는 설명 창 (WBP_ItemTooltip). 비워두면 툴팁 없음
	// WBP 안에 Img_TooltipIcon / Txt_TooltipName / Txt_TooltipDescription 이름으로 배치 (전부 선택)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Container")
	TSubclassOf<UUserWidget> TooltipWidgetClass;

private:
	UFUNCTION()
	void HandleItemButtonClicked();

	// 테두리 보이기 / 숨기기
	void SetHovered(bool bInHovered);

	// Img_Selected = 선택됨 || 마우스 올림 / Img_Focus = 포커스 && 마우스 안 올림
	void ApplySelectionVisual();

	bool bSelected = false;
	bool bHovered = false;
	bool bFocused = false;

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
};
