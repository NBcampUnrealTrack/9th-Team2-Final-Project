#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOQuickSlotEntryWidget.generated.h"

class UImage;
class UTextBlock;
class UWidget;
class UTexture2D;

/**
 * Q 휠의 한 칸 (WBP_QuickSlotEntry의 부모)
 * 칸 배경 / 선택 표시는 휠 원판(LCOQuickSlotWheelRing)이 그리고, 이 위젯은 아이콘과 글자만 표시
 * 위젯 이름을 아래와 똑같이 맞추면 자동 연결 (전부 선택사항)
 *   Img_Icon       : 아이템 아이콘
 *   Txt_Count      : 보유 수량 ("x3", 소비 칸만)
 *   LightModeBox   : 손전등 칸 "일반 / UV" 묶음 (UV 라이트도 있을 때 아이콘 대신 표시)
 *   Txt_ModeNormal / Txt_ModeUV : 그 안의 글자 (고른 쪽 밝게)
 *   Txt_Label      : 아이콘 대신 보여 줄 글자 (맨손 칸)
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOQuickSlotEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 슬롯 데이터 반영. ItemID가 None이면 빈 칸, Count가 0이면 흐리게 표시
	// InSlotIndex: 소비 칸 번호 (카메라 / 손전등 칸은 INDEX_NONE - 개수 표시 안 함)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetSlotData(int32 InSlotIndex, FName InItemID, UTexture2D* InIcon, const FText& InItemName, int32 InCount);

	// 휠에서 이 칸이 선택됐는지 (BP 연출용 이벤트만 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetHighlighted(bool bInHighlighted);

	// 손전등 칸 모드 표시. bShow면 아이콘 대신 "일반 / UV", bUV면 UV 쪽이 밝게
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetLightMode(bool bShow, bool bUV, const FText& NormalText, const FText& UVText);

	// 아이콘 대신 글자 표시 (빈 텍스트면 숨기고 아이콘 사용)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetLabel(const FText& InLabel);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	FName GetItemID() const { return ItemID; }

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	FText GetItemName() const { return ItemName; }

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool IsHighlighted() const { return bHighlighted; }

protected:
	// BP에서 연출 추가용 (스케일 애니메이션, 사운드 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|QuickSlot")
	void OnSlotDataChanged(bool bHasItem, bool bUsable);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|QuickSlot")
	void OnHighlightChanged(bool bInHighlighted);

	// 보유 수량 0 / 빈 칸일 때 아이콘 투명도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	float UnusableOpacity = 0.35f;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Icon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Count;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Label;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> LightModeBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_ModeNormal;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_ModeUV;

	// 모드 글자 색 (고른 쪽 / 안 고른 쪽)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	FLinearColor ModeActiveColor = FLinearColor(1.f, 1.f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	FLinearColor ModeInactiveColor = FLinearColor(1.f, 1.f, 1.f, 0.4f);

private:
	int32 SlotIndex = INDEX_NONE;
	FName ItemID = NAME_None;
	FText ItemName;
	bool bHighlighted = false;
	bool bShowLightMode = false;
};
