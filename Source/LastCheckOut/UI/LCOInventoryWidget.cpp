#include "UI/LCOInventoryWidget.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "UI/LCOControlHints.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Engine/LocalPlayer.h"
#include "InputCoreTypes.h"
#include "Sound/SoundBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/InventorySlot.h"
#include "Item/ItemData.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOInventoryItemWidget.h"
#include "UI/LCOContainerWidget.h"
#include "UI/LCONotebookWidget.h"

void ULCOInventoryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);

	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleCloseButtonClicked);
		CloseButton->OnClicked.AddDynamic(this, &ThisClass::HandleCloseButtonClicked);
	}

	if (Btn_Use)
	{
		Btn_Use->OnClicked.RemoveDynamic(this, &ThisClass::HandleUseClicked);
		Btn_Use->OnClicked.AddDynamic(this, &ThisClass::HandleUseClicked);

		// [사용]에서 ← 를 누르면 선택된 칸으로 돌아감
		FCustomWidgetNavigationDelegate UseToSlot;
		UseToSlot.BindDynamic(this, &ThisClass::HandleNavigateUseToSlot);
		Btn_Use->SetNavigationRuleCustom(EUINavigation::Left, UseToSlot);
	}

	if (Btn_TabConsumables)
	{
		Btn_TabConsumables->OnClicked.RemoveDynamic(this, &ThisClass::HandleTabConsumablesClicked);
		Btn_TabConsumables->OnClicked.AddDynamic(this, &ThisClass::HandleTabConsumablesClicked);
	}

	if (Btn_TabItems)
	{
		Btn_TabItems->OnClicked.RemoveDynamic(this, &ThisClass::HandleTabItemsClicked);
		Btn_TabItems->OnClicked.AddDynamic(this, &ThisClass::HandleTabItemsClicked);
	}

	if (Btn_TabEvidence)
	{
		Btn_TabEvidence->OnClicked.RemoveDynamic(this, &ThisClass::HandleTabEvidenceClicked);
		Btn_TabEvidence->OnClicked.AddDynamic(this, &ThisClass::HandleTabEvidenceClicked);
	}

	RefreshTabVisuals();

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnInventoryRequested.RemoveDynamic(this, &ThisClass::HandleInventoryRequested);
		LCOPC->OnInventoryRequested.AddDynamic(this, &ThisClass::HandleInventoryRequested);
	}

	HideItemDetail();
}

void ULCOInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 키보드 이동이 이 창 밖(뒤에 있는 다른 위젯·게임 화면)으로 나가지 않게 네 방향 모두 막음
	// (Stop 경계: 다음 포커스 후보를 이 위젯 안쪽으로만 찾음. 안쪽에 더 갈 곳이 없으면 제자리)
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);

	BindLocalizationEvents();
	RefreshLocalizedTexts();
}

void ULCOInventoryWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	if (SlotFocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SlotFocusTickerHandle);
		SlotFocusTickerHandle.Reset();
	}

	if (bInventoryInputModeApplied && bRestoreGameInputOnClose)
	{
		RestoreGameInputMode();
	}

	Super::NativeDestruct();
}

FReply ULCOInventoryWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey()))
	{
		if (!InKeyEvent.IsRepeat()) CloseInventory();
		return FReply::Handled();
	}
	const FKey Key = InKeyEvent.GetKey();
	if (IsInViewport() && (Key == EKeys::Tab || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder))
	{
		// 길게 누른 반복 입력은 무시 (탭이 빠르게 넘어가지 않게), 그래도 소비해서 Slate 이동 / IA_Sense로 안 넘어가게
		if (!InKeyEvent.IsRepeat())
		{
			const bool bPreviousTab = Key == EKeys::Gamepad_LeftShoulder || (Key == EKeys::Tab && InKeyEvent.IsShiftDown());
			CycleTab(bPreviousTab ? -1 : 1);
		}
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOInventoryWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		CloseInventory();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOInventoryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		CloseInventory();
		return FReply::Handled();
	}
	// 칸 / 버튼 클릭은 각 버튼이 먼저 처리하므로 여기에는 빈 배경 클릭만 옴
	return FReply::Handled();
}

void ULCOInventoryWidget::OpenInventory()
{
	// 상자 창이 열려 있으면 먼저 닫음 (상자 입력 모드가 먼저 정리된 뒤 인벤토리 UI 모드 적용)
	ULCOContainerWidget::CloseAllOpenContainers(this);

	if (!IsInViewport())
	{
		AddToViewport(ViewportZOrder);
	}

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, true);
		}
	}

	ApplyInventoryInputMode();
	RefreshLocalizedTexts();

	// 열 때마다 선택 초기화 (상세 패널 닫힌 상태로 시작), 탭은 소모품부터
	SelectedItemID = NAME_None;
	CurrentTab = ELCOInventoryTab::Consumables;
	RefreshTabVisuals();
	RefreshItems();

	// 첫 칸(또는 선택된 칸)에 키보드 / 패드 포커스
	FocusInitialSlotNextTick();
}

void ULCOInventoryWidget::CloseInventory()
{
	if (bInventoryInputModeApplied && bRestoreGameInputOnClose)
	{
		RestoreGameInputMode();
	}

	if (IsInViewport())
	{
		RemoveFromParent();
	}

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, false);
		}
	}
}

void ULCOInventoryWidget::ToggleInventory()
{
	if (IsInViewport())
	{
		CloseInventory();
	}
	else
	{
		if (UGameplayStatics::IsGamePaused(this))
		{
			return;
		}

		// 수첩이 열려 있으면 인벤토리를 열지 않음
		if (ULCONotebookWidget::IsAnyNotebookOpen(this))
		{
			return;
		}

		OpenInventory();
	}
}

void ULCOInventoryWidget::UnbindFromInventoryInput()
{
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnInventoryRequested.RemoveDynamic(this, &ThisClass::HandleInventoryRequested);
	}
}

void ULCOInventoryWidget::RefreshItems()
{
	if (!ItemsPanel)
	{
		return;
	}

	ItemsPanel->ClearChildren();

	UInventoryComponent* Inventory = GetPlayerInventory();
	// 빈 칸(6×4)으로 비어 있는 게 보이므로 "소지품이 없다." 문구는 쓰지 않음 (탭과 상관없이 고정이라 증거품 탭에서도 떴음)
	if (EmptyText)
	{
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!Inventory || !ItemWidgetClass)
	{
		return;
	}

	bool bSelectedItemFound = false;
	int32 GridIndex = 0;
	for (const FInventorySlot& InventorySlot : Inventory->InventorySlots)
	{
		if (InventorySlot.ItemID.IsNone() || InventorySlot.Quantity <= 0)
		{
			continue;
		}

		// 현재 탭(소지품 / 증거품)에 해당하는 아이템만
		if (!IsItemInCurrentTab(InventorySlot.ItemID, Inventory))
		{
			continue;
		}

		ULCOInventoryItemWidget* ItemWidget = CreateWidget<ULCOInventoryItemWidget>(GetOwningPlayer(), ItemWidgetClass);
		if (!ItemWidget)
		{
			continue;
		}

		ItemWidget->SetItem(InventorySlot.ItemID, InventorySlot.Quantity, ResolveItemName(InventorySlot.ItemID, Inventory), ResolveItemIcon(InventorySlot.ItemID, Inventory));
		ItemWidget->OnItemSelected.AddDynamic(this, &ThisClass::HandleItemSelected);
		ItemWidget->SetSelected(InventorySlot.ItemID == SelectedItemID);
		AddGridChild(ItemWidget, GridIndex++);

		if (InventorySlot.ItemID == SelectedItemID)
		{
			bSelectedItemFound = true;
		}
	}

	// 빈 칸 채우기: 최소 Columns × MinRows, 넘치면 마지막 줄까지
	const int32 Columns = FMath::Max(1, GridColumns);
	const int32 TotalSlots = FMath::Max(Columns * FMath::Max(1, MinGridRows), FMath::DivideAndRoundUp(GridIndex, Columns) * Columns);
	while (GridIndex < TotalSlots)
	{
		ULCOInventoryItemWidget* EmptyWidget = CreateWidget<ULCOInventoryItemWidget>(GetOwningPlayer(), ItemWidgetClass);
		if (!EmptyWidget)
		{
			break;
		}

		EmptyWidget->SetItem(NAME_None, 0, FText::GetEmpty(), nullptr);
		AddGridChild(EmptyWidget, GridIndex++);
	}

	// 맨 오른쪽 열 칸: → 를 누르면 [사용]으로 (보일 때만, 안 보이면 그 자리에 머묾)
	{
		FCustomWidgetNavigationDelegate SlotToUse;
		SlotToUse.BindDynamic(this, &ThisClass::HandleNavigateSlotToUse);

		const TArray<UWidget*> Children = ItemsPanel->GetAllChildren();
		for (int32 ChildIndex = 0; ChildIndex < Children.Num(); ++ChildIndex)
		{
			if (Children[ChildIndex] && ChildIndex % Columns == Columns - 1)
			{
				Children[ChildIndex]->SetNavigationRuleCustom(EUINavigation::Right, SlotToUse);
			}
		}
	}

	// 선택했던 아이템이 사라졌으면(다 씀 등) 상세 패널 닫기, 남아 있으면 내용 갱신
	if (bSelectedItemFound)
	{
		ShowItemDetail(SelectedItemID);
	}
	else
	{
		HideItemDetail();
	}

}

void ULCOInventoryWidget::HandleInventoryRequested()
{
	ToggleInventory();
}

void ULCOInventoryWidget::HandleCloseButtonClicked()
{
	CloseInventory();
}

void ULCOInventoryWidget::ApplyInventoryInputMode()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || bInventoryInputModeApplied)
	{
		return;
	}

	// 상자 / 대화 등 다른 UI가 이미 커서를 켜 둔 상태면 입력 모드를 건드리지 않음
	// (여기서 UI 모드를 켜면, 인벤토리를 닫을 때 게임 모드로 되돌리면서
	//  아래에 열려 있는 상자 창의 마우스 커서까지 사라지기 때문)
	if (PC->bShowMouseCursor)
	{
		return;
	}

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(true);
	}
	else
	{
		UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(PC, this, EMouseLockMode::DoNotLock, false);
		PC->SetShowMouseCursor(true);
	}

	bInventoryInputModeApplied = true;
}

void ULCOInventoryWidget::RestoreGameInputMode()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(false);
	}
	else
	{
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
		PC->SetShowMouseCursor(false);
	}

	bInventoryInputModeApplied = false;
}

ULCOQuickSlotComponent* ULCOInventoryWidget::GetPlayerQuickSlot() const
{
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	return IsValid(Pawn) ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr;
}

UInventoryComponent* ULCOInventoryWidget::GetPlayerInventory() const
{
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	return IsValid(Pawn) ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
}

FText ULCOInventoryWidget::ResolveItemName(FName ItemID, const UInventoryComponent* Inventory) const
{
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText LocalizedItemName = LocalizationSubsystem->GetItemText(ItemID);
		if (!LocalizedItemName.IsEmpty())
		{
			return LocalizedItemName;
		}
	}

	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->ItemName : FText::FromString(ItemID.ToString());
}

UTexture2D* ULCOInventoryWidget::ResolveItemIcon(FName ItemID, const UInventoryComponent* Inventory) const
{
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Icon : nullptr;
}

FText ULCOInventoryWidget::ResolveItemDescription(FName ItemID, const UInventoryComponent* Inventory) const
{
	// Items.csv에 "아이템ID_DESC" 키가 있으면 번역 문구 우선
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FName DescKey(*FString::Printf(TEXT("%s_DESC"), *ItemID.ToString()));
		const FText LocalizedDesc = LocalizationSubsystem->GetItemText(DescKey);
		if (!LocalizedDesc.IsEmpty())
		{
			return LocalizedDesc;
		}
	}

	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Description : FText::GetEmpty();
}

// ======================================================================
// 아이템 상세 설명
// ======================================================================

void ULCOInventoryWidget::HandleItemSelected(FName ItemID)
{
	if (ItemID.IsNone())
	{
		return;
	}

	ShowItemDetail(ItemID);
}

void ULCOInventoryWidget::ShowItemDetail(FName ItemID)
{
	const UInventoryComponent* Inventory = GetPlayerInventory();
	if (ItemID.IsNone() || !Inventory)
	{
		HideItemDetail();
		return;
	}

	SelectedItemID = ItemID;

	if (Img_DetailIcon)
	{
		if (UTexture2D* DetailIcon = ResolveItemIcon(ItemID, Inventory))
		{
			Img_DetailIcon->SetBrushFromTexture(DetailIcon);
			Img_DetailIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Img_DetailIcon->SetVisibility(ESlateVisibility::Hidden);
		}
	}

	if (Txt_DetailName)
	{
		Txt_DetailName->SetText(ResolveItemName(ItemID, Inventory));
	}

	if (Txt_DetailDescription)
	{
		Txt_DetailDescription->SetText(ResolveItemDescription(ItemID, Inventory));
	}

	if (Txt_DetailType)
	{
		Txt_DetailType->SetText(ResolveItemTypeText(ItemID, Inventory));
	}

	if (DetailPanel)
	{
		DetailPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	UpdateItemSelectionVisuals();
	RefreshActionButtons();
	OnItemDetailChanged(SelectedItemID);
}

void ULCOInventoryWidget::HideItemDetail()
{
	SelectedItemID = NAME_None;

	if (DetailPanel)
	{
		DetailPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	UpdateItemSelectionVisuals();
	RefreshActionButtons();
	OnItemDetailChanged(NAME_None);
}

void ULCOInventoryWidget::UpdateItemSelectionVisuals()
{
	if (!ItemsPanel)
	{
		return;
	}

	for (UWidget* Child : ItemsPanel->GetAllChildren())
	{
		if (ULCOInventoryItemWidget* ItemWidget = Cast<ULCOInventoryItemWidget>(Child))
		{
			ItemWidget->SetSelected(!SelectedItemID.IsNone() && ItemWidget->GetItemID() == SelectedItemID);
		}
	}
}

void ULCOInventoryWidget::HandleLanguageChanged(FName NewLanguage)
{
	if (!IsInViewport())
	{
		return;
	}

	RefreshLocalizedTexts();
	RefreshItems();
}

void ULCOInventoryWidget::BindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOInventoryWidget::UnbindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOInventoryWidget::RefreshLocalizedTexts()
{
	if (UTextBlock* SelectKeycap = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_Keycap_Enter"))))
	{
		SelectKeycap->SetText(LCOControlHints::GetConfirmKeyDisplayText(this));
	}
	if (UTextBlock* TabKeycap = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_Keycap_Tab"))))
	{
		TabKeycap->SetText(LCOControlHints::GetTabKeyDisplayText(this));
	}
	LCOControlHints::RefreshBackKeycaps(this, Txt_Keycap_Cancel);

	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		return;
	}

	if (InventoryTitleText)
	{
		const FName InventoryTitleKey = TEXT("INVENTORY_TITLE");
		const FText InventoryTitle = LocalizationSubsystem->GetUIText(InventoryTitleKey);
		InventoryTitleText->SetText(InventoryTitle);
	}

	if (EmptyText)
	{
		const FName EmptyKey = TEXT("INVENTORY_EMPTY");
		const FText EmptyMessage = LocalizationSubsystem->GetUIText(EmptyKey);
		EmptyText->SetText(EmptyMessage);
	}

	if (Txt_Use)
	{
		Txt_Use->SetText(LocalizationSubsystem->GetUIText(TEXT("INVENTORY_USE")));
	}

	if (Txt_TabConsumables)
	{
		Txt_TabConsumables->SetText(LocalizationSubsystem->GetUIText(TEXT("INVENTORY_TAB_CONSUMABLES")));
	}

	if (Txt_TabItems)
	{
		Txt_TabItems->SetText(LocalizationSubsystem->GetUIText(TEXT("INVENTORY_TAB_ITEMS")));
	}

	if (Txt_TabEvidence)
	{
		Txt_TabEvidence->SetText(LocalizationSubsystem->GetUIText(TEXT("INVENTORY_TAB_EVIDENCE")));
	}

	if (Txt_KeyHint_Select)
	{
		Txt_KeyHint_Select->SetText(LocalizationSubsystem->GetUIText(TEXT("KEYHINT_SELECT")));
	}

	if (Txt_KeyHint_Close)
	{
		Txt_KeyHint_Close->SetText(LocalizationSubsystem->GetUIText(TEXT("KEYHINT_CLOSE")));
	}

	if (Txt_KeyHint_Tab)
	{
		Txt_KeyHint_Tab->SetText(LocalizationSubsystem->GetUIText(TEXT("KEYHINT_TAB_SWITCH")));
	}

	// 상세에 보이는 종류 이름도 언어에 맞게
	if (Txt_DetailType && !SelectedItemID.IsNone())
	{
		Txt_DetailType->SetText(ResolveItemTypeText(SelectedItemID, GetPlayerInventory()));
	}
}

// ======================================================================
// 탭 [소모품][소지품][증거품] / 그리드
// ======================================================================

void ULCOInventoryWidget::HandleTabConsumablesClicked()
{
	SetCurrentTab(ELCOInventoryTab::Consumables);
}

void ULCOInventoryWidget::HandleTabItemsClicked()
{
	SetCurrentTab(ELCOInventoryTab::Items);
}

void ULCOInventoryWidget::HandleTabEvidenceClicked()
{
	SetCurrentTab(ELCOInventoryTab::Evidence);
}

void ULCOInventoryWidget::SetCurrentTab(ELCOInventoryTab NewTab)
{
	if (CurrentTab == NewTab)
	{
		return;
	}

	CurrentTab = NewTab;
	RefreshTabVisuals();

	// 다른 탭 아이템이 선택돼 있으면 RefreshItems에서 상세가 닫힘
	RefreshItems();

	// 탭을 바꾸면 첫 칸으로
	FocusInitialSlotNextTick();
}

void ULCOInventoryWidget::CycleTab(int32 Direction)
{
	// 소모품 → 소지품 → 증거품 → 소모품 (Shift+Tab은 반대)
	static const ELCOInventoryTab TabOrder[] = { ELCOInventoryTab::Consumables, ELCOInventoryTab::Items, ELCOInventoryTab::Evidence };
	constexpr int32 TabCount = UE_ARRAY_COUNT(TabOrder);

	int32 CurrentIndex = 0;
	for (int32 Index = 0; Index < TabCount; ++Index)
	{
		if (TabOrder[Index] == CurrentTab)
		{
			CurrentIndex = Index;
			break;
		}
	}

	const int32 NextIndex = (CurrentIndex + (Direction >= 0 ? 1 : TabCount - 1)) % TabCount;
	if (TabSwitchSound)
	{
		UGameplayStatics::PlaySound2D(this, TabSwitchSound);
	}

	// SetCurrentTab이 그리드 갱신 + 첫 칸 포커스까지 처리
	SetCurrentTab(TabOrder[NextIndex]);
}

ULCOInventoryItemWidget* ULCOInventoryWidget::FindSelectedOrFirstSlot() const
{
	if (!ItemsPanel)
	{
		return nullptr;
	}

	ULCOInventoryItemWidget* FirstSlot = nullptr;
	for (UWidget* Child : ItemsPanel->GetAllChildren())
	{
		ULCOInventoryItemWidget* ItemWidget = Cast<ULCOInventoryItemWidget>(Child);
		if (!ItemWidget)
		{
			continue;
		}

		if (!SelectedItemID.IsNone() && ItemWidget->GetItemID() == SelectedItemID)
		{
			return ItemWidget;
		}

		if (!FirstSlot)
		{
			FirstSlot = ItemWidget;
		}
	}

	return FirstSlot;
}

UWidget* ULCOInventoryWidget::HandleNavigateSlotToUse(EUINavigation InNavigation)
{
	// [사용]이 보일 때만 이동 (nullptr이면 제자리)
	return (Btn_Use && Btn_Use->IsVisible() && Btn_Use->GetIsEnabled()) ? Btn_Use.Get() : nullptr;
}

UWidget* ULCOInventoryWidget::HandleNavigateUseToSlot(EUINavigation InNavigation)
{
	ULCOInventoryItemWidget* TargetSlot = FindSelectedOrFirstSlot();
	return TargetSlot ? TargetSlot->GetFocusTarget() : nullptr;
}

void ULCOInventoryWidget::FocusInitialSlotNextTick()
{
	if (SlotFocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SlotFocusTickerHandle);
	}

	TWeakObjectPtr<ULCOInventoryWidget> WeakThis(this);
	SlotFocusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (ULCOInventoryWidget* Self = WeakThis.Get())
		{
			Self->SlotFocusTickerHandle.Reset();
			Self->FocusInitialSlot();
		}
		return false;
	}));
}

void ULCOInventoryWidget::FocusInitialSlot()
{
	if (!ItemsPanel || !IsInViewport())
	{
		return;
	}

	ULCOInventoryItemWidget* FirstSlot = nullptr;
	for (UWidget* Child : ItemsPanel->GetAllChildren())
	{
		ULCOInventoryItemWidget* ItemWidget = Cast<ULCOInventoryItemWidget>(Child);
		if (!ItemWidget)
		{
			continue;
		}

		// 선택된 칸이 있으면 그 칸 우선
		if (!SelectedItemID.IsNone() && ItemWidget->GetItemID() == SelectedItemID)
		{
			ItemWidget->FocusSlot();
			return;
		}

		if (!FirstSlot)
		{
			FirstSlot = ItemWidget;
		}
	}

	if (FirstSlot)
	{
		FirstSlot->FocusSlot();
	}
}

void ULCOInventoryWidget::RefreshTabVisuals()
{
	// 탭 하나의 글자색 + 밑줄
	auto ApplyTab = [this](UTextBlock* Label, UWidget* Underline, bool bActive)
	{
		if (Label)
		{
			Label->SetColorAndOpacity(bActive ? TabActiveColor : TabInactiveColor);
		}

		if (Underline)
		{
			Underline->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
	};

	ApplyTab(Txt_TabConsumables, Img_TabConsumablesUnderline, CurrentTab == ELCOInventoryTab::Consumables);
	ApplyTab(Txt_TabItems, Img_TabItemsUnderline, CurrentTab == ELCOInventoryTab::Items);
	ApplyTab(Txt_TabEvidence, Img_TabEvidenceUnderline, CurrentTab == ELCOInventoryTab::Evidence);
}

bool ULCOInventoryWidget::IsItemInCurrentTab(FName ItemID, const UInventoryComponent* Inventory) const
{
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData)
	{
		// 데이터가 없는 아이템은 소지품 탭에 (사라지지 않게)
		return CurrentTab == ELCOInventoryTab::Items;
	}

	switch (ItemData->ItemType)
	{
	case EItemType::Consumable:
		return CurrentTab == ELCOInventoryTab::Consumables;
	case EItemType::Evidence:
		return CurrentTab == ELCOInventoryTab::Evidence;
	case EItemType::KeyItem:
	case EItemType::Equipment:
	case EItemType::Passive:
	default:
		return CurrentTab == ELCOInventoryTab::Items;
	}
}

void ULCOInventoryWidget::AddGridChild(UWidget* Child, int32 Index)
{
	if (!ItemsPanel || !Child)
	{
		return;
	}

	if (UUniformGridPanel* Grid = Cast<UUniformGridPanel>(ItemsPanel))
	{
		const int32 Columns = FMath::Max(1, GridColumns);
		Grid->AddChildToUniformGrid(Child, Index / Columns, Index % Columns);
	}
	else
	{
		ItemsPanel->AddChild(Child);
	}
}

FText ULCOInventoryWidget::ResolveItemTypeText(FName ItemID, const UInventoryComponent* Inventory) const
{
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData)
	{
		return FText::GetEmpty();
	}

	FName TypeKey = NAME_None;
	switch (ItemData->ItemType)
	{
	case EItemType::Consumable: TypeKey = TEXT("ITEM_TYPE_CONSUMABLE"); break;
	case EItemType::KeyItem:    TypeKey = TEXT("ITEM_TYPE_KEYITEM");    break;
	case EItemType::Evidence:   TypeKey = TEXT("ITEM_TYPE_EVIDENCE");   break;
	case EItemType::Passive:    TypeKey = TEXT("ITEM_TYPE_PASSIVE");    break;
	case EItemType::Equipment:  TypeKey = TEXT("ITEM_TYPE_EQUIPMENT");  break;
	default:                    return FText::GetEmpty();
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	return LocalizationSubsystem ? LocalizationSubsystem->GetUIText(TypeKey) : FText::GetEmpty();
}

// ======================================================================
// 상세 영역 아래 동작 버튼 (사용 / 퀵슬롯 등록)
// ======================================================================

bool ULCOInventoryWidget::CanUseFromInventory(FName ItemID) const
{
	const UInventoryComponent* Inventory = GetPlayerInventory();
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData)
	{
		return false;
	}

	// 버프가 있는 소모품만 [사용] 표시
	// (손전등 등 장비 / 열쇠 / 증거품은 소지품·증거품 탭에서 보기만 함)
	return ItemData->ItemType == EItemType::Consumable && !ItemData->BuffEffects.IsEmpty();
}

void ULCOInventoryWidget::RefreshActionButtons()
{
	const bool bCanUse = !SelectedItemID.IsNone() && CanUseFromInventory(SelectedItemID);

	if (Btn_Use)
	{
		Btn_Use->SetVisibility(bCanUse ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (ActionBar)
	{
		ActionBar->SetVisibility(bCanUse ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULCOInventoryWidget::HandleUseClicked()
{
	UInventoryComponent* Inventory = GetPlayerInventory();
	if (!Inventory || SelectedItemID.IsNone() || !CanUseFromInventory(SelectedItemID))
	{
		return;
	}

	// Q 퀵슬롯 사용(UseSlot)과 같은 경로: 사용 소리 + OnQuickSlotItemUsed(버프 표시 LCOSpeedBoostUISubsystem)
	ULCOQuickSlotComponent* QuickSlot = GetPlayerQuickSlot();
	const bool bUsed = QuickSlot
		? QuickSlot->UseItemFromInventory(SelectedItemID)
		: Inventory->UseItem(SelectedItemID);

	if (bUsed)
	{
		// 이 창은 OnInventoryChanged를 구독하지 않으므로 직접 갱신 (다 쓰면 상세 닫힘)
		RefreshItems();

		// 다 써서 [사용]이 사라지면 키보드 포커스가 갈 곳이 없어지므로 칸으로 돌려놓음
		// (남아 있으면 [사용]에 그대로 → Enter로 연달아 사용 가능)
		if (!Btn_Use || !Btn_Use->IsVisible())
		{
			FocusInitialSlotNextTick();
		}
	}
}

