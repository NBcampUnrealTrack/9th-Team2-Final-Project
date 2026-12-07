#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "LCOInventoryWidget.generated.h"

class APlayerController;
class UButton;
class UInventoryComponent;
class UPanelWidget;
class USoundBase;
class UImage;
class UTextBlock;
class UTexture2D;
class UWidget;
class ULCOInventoryItemWidget;
class ULCOQuickSlotComponent;

// 인벤토리 탭 (처음 열 때는 소모품)
enum class ELCOInventoryTab : uint8
{
	Consumables,	// 소모품 = Consumable
	Items,			// 소지품 = KeyItem / Equipment / Passive
	Evidence		// 증거품 = Evidence
};

UCLASS(Abstract)
class LASTCHECKOUT_API ULCOInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void OpenInventory();

	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void CloseInventory();

	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void ToggleInventory();

	UFUNCTION(BlueprintCallable, Category = "LCO|Inventory")
	void RefreshItems();

	void UnbindFromInventoryInput();

	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	bool IsInventoryOpen() const { return IsInViewport(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Tab / Shift+Tab = 다음 / 이전 탭 (칸·버튼보다 먼저 받음 → Slate Tab 이동, IA_Sense(Tab)로 넘어가지 않음)
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 빈 배경 클릭은 여기서 소비 → 게임 화면으로 포커스가 빠지지 않음 (키보드 조작 유지)
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory")
	TSubclassOf<ULCOInventoryItemWidget> ItemWidgetClass;

	// 키보드로 탭을 바꿀 때 소리 (비워 두면 소리 없음, 예: SCue_UI_Select)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory|Tab")
	TObjectPtr<USoundBase> TabSwitchSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory")
	int32 ViewportZOrder = 7;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory")
	bool bRestoreGameInputOnClose = true;

	// ---------- 그리드 (ItemsPanel이 UniformGridPanel이면 행·열로 배치, 아니면 AddChild) ----------

	// 한 줄 칸 수
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory|Grid", meta = (ClampMin = "1"))
	int32 GridColumns = 6;

	// 최소 줄 수 (아이템이 적어도 빈 칸으로 채움, 넘치면 줄 추가)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory|Grid", meta = (ClampMin = "1"))
	int32 MinGridRows = 4;

	// ---------- 탭 글자색 ----------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory|Tab")
	FSlateColor TabActiveColor = FSlateColor(FLinearColor::FromSRGBColor(FColor(0xD8, 0xD4, 0xCC)));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Inventory|Tab")
	FSlateColor TabInactiveColor = FSlateColor(FLinearColor::FromSRGBColor(FColor(0x77, 0x73, 0x6C)));

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ItemsPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InventoryTitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyText;

	// (삭제) QuickSlotPanel: 좌측 하단 HUD(장비 표시)를 인벤토리에 보여 주고 드래그로 Q 소모품 칸에 등록하던 패널
	//        보이는 것(장비)과 등록되는 곳(Q 소모품)이 달라서 제거. 소모품은 주우면 Q 쪽에 자동 등록됨

	// ---------- 아이템 상세 설명 (아이템 좌클릭 시 표시, 전부 선택사항) ----------

	// 상세 패널 전체 (선택한 아이템이 없으면 숨김)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> DetailPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DetailIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailName;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailDescription;

	// 아이템 종류 (소모품 / 중요 아이템 / 증거품 / 소지 효과 / 장비)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailType;

	// ---------- 탭 [소모품][소지품][증거품] (전부 선택사항) ----------
	// 소모품 = Consumable / 소지품 = KeyItem·Equipment·Passive / 증거품 = Evidence

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_TabConsumables;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_TabConsumables;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_TabConsumablesUnderline;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_TabItems;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_TabItems;

	// 선택된 탭 밑줄 (선택 탭만 표시)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_TabItemsUnderline;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_TabEvidence;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_TabEvidence;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_TabEvidenceUnderline;

	// ---------- 키 안내 라벨 (키캡 글자는 WBP에 고정, 라벨만 다국어) ----------

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Select;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Close;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

	// [Tab] 탭 전환 (UI.csv KEYHINT_TAB_SWITCH)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Tab;

	// ---------- 상세 영역 아래 동작 버튼 줄 (전부 선택사항) ----------
	// 선택한 아이템에서 가능한 동작만 표시. 하나도 없으면 ActionBar 숨김

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ActionBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_Use;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Use;

	// (삭제) Btn_AssignQuickSlot / Txt_AssignQuickSlot: 소모품은 주우면 Q 퀵슬롯에 자동 등록되므로 [퀵슬롯 등록] 버튼 제거

	// 상세 패널이 바뀔 때 (BP 연출용, ItemID가 None이면 닫힘)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Inventory")
	void OnItemDetailChanged(FName ItemID);

private:
	UFUNCTION()
	void HandleInventoryRequested();

	UFUNCTION()
	void HandleCloseButtonClicked();

	void ApplyInventoryInputMode();
	void RestoreGameInputMode();
	UInventoryComponent* GetPlayerInventory() const;
	FText ResolveItemName(FName ItemID, const UInventoryComponent* Inventory) const;
	UTexture2D* ResolveItemIcon(FName ItemID, const UInventoryComponent* Inventory) const;

	// 설명: Items.csv의 "아이템ID_DESC" 키 → 없으면 DT_ItemData의 Description
	FText ResolveItemDescription(FName ItemID, const UInventoryComponent* Inventory) const;

	// 아이템 선택 → 상세 설명
	UFUNCTION()
	void HandleItemSelected(FName ItemID);

	void ShowItemDetail(FName ItemID);
	void HideItemDetail();
	void UpdateItemSelectionVisuals();

	// ---------- 동작 버튼 ----------
	UFUNCTION()
	void HandleUseClicked();

	// 선택 아이템 기준으로 버튼 표시 / 활성 갱신
	void RefreshActionButtons();

	// 인벤토리 창에서 바로 쓸 수 있는지: 버프가 있는 소모품(Consumable)만
	// (손전등 등 소지품 / 증거품은 [사용] 숨김 - 손전등은 전용 키로 켜고 끔)
	bool CanUseFromInventory(FName ItemID) const;

	// ---------- 키보드: 칸 ↔ [사용] ----------
	// 맨 오른쪽 열 칸에서 → : [사용]이 보이면 [사용]으로
	UFUNCTION()
	UWidget* HandleNavigateSlotToUse(EUINavigation InNavigation);

	// [사용]에서 ← : 선택된 칸(없으면 첫 칸)으로
	UFUNCTION()
	UWidget* HandleNavigateUseToSlot(EUINavigation InNavigation);

	// 선택된 칸 위젯 (없으면 첫 칸)
	ULCOInventoryItemWidget* FindSelectedOrFirstSlot() const;

	// 탭 순환 (Direction = +1 다음 / -1 이전)
	void CycleTab(int32 Direction);

	// ---------- 탭 / 그리드 ----------
	UFUNCTION()
	void HandleTabConsumablesClicked();

	UFUNCTION()
	void HandleTabItemsClicked();

	UFUNCTION()
	void HandleTabEvidenceClicked();

	void SetCurrentTab(ELCOInventoryTab NewTab);
	void RefreshTabVisuals();

	// 현재 탭에 보여줄 아이템인지
	bool IsItemInCurrentTab(FName ItemID, const UInventoryComponent* Inventory) const;

	// 그리드 Index번째 칸에 추가 (UniformGridPanel이면 행·열 지정)
	void AddGridChild(UWidget* Child, int32 Index);

	// 종류 이름 (UI.csv ITEM_TYPE_*)
	FText ResolveItemTypeText(FName ItemID, const UInventoryComponent* Inventory) const;

	ELCOInventoryTab CurrentTab = ELCOInventoryTab::Consumables;

	// ---------- 키보드 / 패드 첫 포커스 ----------
	// 열 때 / 탭을 바꿀 때: 선택된 칸이 있으면 그 칸, 없으면 첫 칸
	// 칸 위젯이 막 만들어진 직후라 다음 프레임에 포커스 (입력 모드 변경이 포커스를 덮어쓰는 것도 피함)
	void FocusInitialSlotNextTick();
	void FocusInitialSlot();
	FTSTicker::FDelegateHandle SlotFocusTickerHandle;

	// 현재 상세 설명을 보고 있는 아이템 (없으면 None)
	FName SelectedItemID = NAME_None;
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);
	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void RefreshLocalizedTexts();

	// [사용]을 Q 퀵슬롯과 같은 경로(소리 + OnQuickSlotItemUsed → 버프 표시)로 처리하려고 씀
	ULCOQuickSlotComponent* GetPlayerQuickSlot() const;

	UPROPERTY(Transient)
	bool bInventoryInputModeApplied = false;
};
