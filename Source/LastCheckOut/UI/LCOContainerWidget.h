#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "LCOContainerWidget.generated.h"

class ALCOContainer;
class APlayerController;
class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class UWidget;
class ULCOContainerItemWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOContainerWidgetClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLCOContainerWidgetItemTaken, ALCOContainer*, Container, FName, ItemID, int32, Quantity);

UCLASS(Abstract)
class LASTCHECKOUT_API ULCOContainerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void OpenContainer(ALCOContainer* InContainer, AActor* InInteractor);

	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void CloseContainer();

	// 화면에 열려 있는 상자(서랍장) 창을 모두 닫음 (상자 위에 인벤토리 / 수첩을 겹쳐 열지 않도록)
	static void CloseAllOpenContainers(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	void RefreshItems();

	UFUNCTION(BlueprintCallable, Category = "LCO|Container")
	bool TakeContainerItem(FName ItemID, int32 Quantity = 1);

	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	ALCOContainer* GetContainer() const { return Container.Get(); }

	UFUNCTION(BlueprintPure, Category = "LCO|Container")
	AActor* GetInteractor() const { return Interactor.Get(); }

	UPROPERTY(BlueprintAssignable, Category = "LCO|Container")
	FOnLCOContainerWidgetClosed OnContainerWidgetClosed;

	UPROPERTY(BlueprintAssignable, Category = "LCO|Container")
	FOnLCOContainerWidgetItemTaken OnContainerWidgetItemTaken;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 빈 배경 클릭은 여기서 소비 → 게임 화면으로 포커스가 빠지지 않음
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container")
	TSubclassOf<ULCOContainerItemWidget> ItemWidgetClass;

	// (사용 안 함) 꺼낼 때는 칸 수량을 통째로 꺼냄. BP에서 읽는 곳이 있을 수 있어 속성만 남겨 둠
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container", meta = (ClampMin = "1"))
	int32 QuantityToTakeOnClick = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container")
	int32 ViewportZOrder = 8;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container")
	bool bRestoreGameInputOnClose = true;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ItemsPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ContainerTitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyText;

	// ---------- 그리드 (ItemsPanel이 UniformGridPanel이면 행·열 + 빈 칸, 아니면 예전처럼 AddChild) ----------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container|Grid", meta = (ClampMin = "1"))
	int32 GridColumns = 4;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Container|Grid", meta = (ClampMin = "1"))
	int32 MinGridRows = 3;

	// ---------- 오른쪽 상세 (전부 선택사항, 버튼 없음) ----------
	// 칸 좌클릭 / Enter = 그 칸 수량 통째로 바로 꺼내기
	// 마우스를 올리거나 키보드로 칸을 옮기면 상세가 그 칸으로 따라옴

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> DetailPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DetailIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailName;

	// 종류 (UI.csv ITEM_TYPE_*: 소모품 / 중요 아이템 / 증거품 / 소지 효과 / 장비)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailType;

	// 수량 "×N" (2개 이상일 때만, 칸 수량 표시와 같은 규칙)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailQuantity;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailDescription;

	// 키 안내 라벨: [Enter] 꺼내기 / [Esc] 닫기
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Take;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Close;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Interact;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

private:
	UFUNCTION()
	void HandleCloseButtonClicked();

	UFUNCTION()
	void HandleItemClicked(FName ItemID, int32 ListedQuantity);

	UFUNCTION()
	void HandleItemHighlighted(FName ItemID);

	// 꺼내기: 칸 수량 통째로, 꺼낸 뒤 같은 자리 칸에 포커스 (마지막이면 앞 칸)
	void TakeAndRefocus(FName ItemID, int32 ListedQuantity);
	void TakeSelectedItem();

	void ShowItemDetail(FName ItemID);
	void HideItemDetail();
	void UpdateItemSelectionVisuals();
	FText ResolveItemDescription(FName ItemID) const;
	FText ResolveItemTypeText(FName ItemID) const;
	int32 GetListedQuantity(FName ItemID) const;

	// 그리드 Index번째 칸 (UniformGridPanel이면 행·열 지정)
	void AddGridChild(UWidget* Child, int32 Index);

	// 다음 프레임에 SlotIndex번째 칸에 포커스 (칸 위젯이 막 만들어진 직후 / 입력 모드 변경 뒤)
	void FocusSlotNextTick(int32 SlotIndex);
	void FocusSlot(int32 SlotIndex);
	FTSTicker::FDelegateHandle SlotFocusTickerHandle;

	FName SelectedItemID = NAME_None;
	bool bWaitConfirmRelease = false;
	FKey ConfirmReleaseKey;

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void RefreshLocalizedTexts();
	void ApplyContainerInputMode();
	void RestoreGameInputMode();
	bool ShouldRestoreGameOnlyInputMode(APlayerController* PC) const;
	FText ResolveItemName(FName ItemID) const;
	UTexture2D* ResolveItemIcon(FName ItemID) const;

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCOContainer> Container;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Interactor;

	UPROPERTY(Transient)
	bool bContainerInputModeApplied = false;

	UPROPERTY(Transient)
	bool bPreviousShowMouseCursor = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> InputModePlayerController;

	UPROPERTY(Transient)
	bool bMoveInputBlockedByThisWidget = false;

	UPROPERTY(Transient)
	bool bLookInputBlockedByThisWidget = false;
};
