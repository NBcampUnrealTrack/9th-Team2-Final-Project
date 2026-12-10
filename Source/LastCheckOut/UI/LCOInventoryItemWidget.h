#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOInventoryItemWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture2D;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOInventoryItemSelected, FName, ItemID);

// 인벤토리 아이템 한 칸
// (드래그로 퀵슬롯 등록은 제거: 소모품은 주우면 Q 퀵슬롯에 자동 등록)
// 클릭(마우스 / Enter)하면 OnItemSelected 알림 → 인벤토리 창이 상세 영역 표시
// Img_Selected = 선택된 칸 또는 마우스를 올린 칸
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

	// 빈 칸인지 (SetItem에 None을 넣으면 빈 칸)
	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	bool IsEmptySlot() const { return ItemID.IsNone(); }

	// 이 칸에 키보드 / 패드 포커스 주기 (ItemButton이 있으면 버튼에)
	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void FocusSlot();

	// 키보드 이동(내비게이션)으로 이 칸에 올 때 포커스를 받을 위젯 (ItemButton, 없으면 칸 자체)
	UWidget* GetFocusTarget();

	// 이 칸(또는 안쪽 버튼)이 키보드 / 패드 포커스를 갖고 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	bool HasSlotFocus() const { return bFocused; }

	// 좌클릭으로 선택했을 때 (인벤토리 창이 바인딩해서 상세 설명 표시)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Inventory")
	FOnLCOInventoryItemSelected OnItemSelected;

protected:
	virtual void NativeOnInitialized() override;

	// 마우스를 올리면 테두리 표시 (툴팁과 같이 동작)
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// 키보드 / 패드 포커스가 이 칸(안쪽 ItemButton 포함)에 들어오고 나갈 때 → Img_Focus 표시 (Tick 없음)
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

	// 선택 테두리 / 배경 (선택된 아이템만 표시) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Selected;

	// 아이템이 있는 칸만 보이는 테두리 / 배경 (빈 칸과 구분) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_SlotFilled;

	// 키보드 / 패드 포커스 테두리 - 없어도 동작. 마우스를 올린 동안에는 숨김 (호버 테두리와 겹치지 않게)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus;

	// 선택 상태가 바뀔 때 (BP 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Inventory")
	void OnSelectedChanged(bool bInSelected);

	// 마우스를 올렸을 때 뜨는 설명 창 (WBP_ItemTooltip). 비워두면 툴팁 없음
	// WBP 안에 Img_TooltipIcon / Txt_TooltipName / Txt_TooltipDescription 이름으로 배치 (전부 선택)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Inventory")
	TSubclassOf<UUserWidget> TooltipWidgetClass;

private:
	// 클릭(마우스 / Enter) → OnItemSelected 알림
	UFUNCTION()
	void HandleItemButtonClicked();

	// Img_Selected 표시 = 선택됨 || 마우스 올림
	// Img_Focus 표시 = 포커스 && 마우스 안 올림
	void ApplySelectionVisual();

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
	bool bHovered = false;
	bool bFocused = false;
};
