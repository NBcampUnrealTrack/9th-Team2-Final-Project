#include "UI/LCOContainerWidget.h"
#include "Player/LCOPlayerController.h"
#include "UI/LCODialogueSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/UniformGridPanel.h"
#include "Engine/Texture2D.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Interaction/LCOContainer.h"
#include "Inventory/InventoryComponent.h"
#include "Item/ItemData.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCOContainerItemWidget.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"

void ULCOContainerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);

	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleCloseButtonClicked);
		CloseButton->OnClicked.AddDynamic(this, &ThisClass::HandleCloseButtonClicked);
	}

	HideItemDetail();
}

void ULCOContainerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 키보드 이동이 이 창 밖(뒤에 있는 다른 위젯·게임 화면)으로 나가지 않게 네 방향 모두 막음
	// (Stop 경계: 다음 포커스 후보를 이 위젯 안쪽으로만 찾음. 안쪽에 더 갈 곳이 없으면 제자리)
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);

	BindLocalizationEvents();
	RefreshLocalizedTexts();
}

void ULCOContainerWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	if (SlotFocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SlotFocusTickerHandle);
		SlotFocusTickerHandle.Reset();
	}

	RestoreGameInputMode();

	Container.Reset();
	Interactor.Reset();

	Super::NativeDestruct();
}

FReply ULCOContainerWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsInViewport())
	{
		const FKey Key = InKeyEvent.GetKey();
		if (ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey()) || Key == EKeys::Escape) return NativeOnKeyDown(InGeometry, InKeyEvent);
		if (bWaitConfirmRelease) return FReply::Handled();
		if (ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InKeyEvent.GetKey()) && InKeyEvent.IsRepeat()) return FReply::Handled();
		// Interact is now Slate Accept: let a focused button handle it first.
		// NativeOnKeyDown only provides the fallback when no child consumes the key.
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOContainerWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bWaitConfirmRelease && InMouseEvent.GetEffectingButton() == ConfirmReleaseKey)
	{
		bWaitConfirmRelease = false;
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply ULCOContainerWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bWaitConfirmRelease && InKeyEvent.GetKey() == ConfirmReleaseKey)
	{
		bWaitConfirmRelease = false;
		return FReply::Handled();
	}
	return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}

FReply ULCOContainerWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsInViewport() && (ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey()) || InKeyEvent.GetKey() == EKeys::Escape))
	{
		if (!InKeyEvent.IsRepeat()) CloseContainer();
		return FReply::Handled();
	}
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InKeyEvent.GetKey())
		&& InKeyEvent.GetKey() != EKeys::Gamepad_FaceButton_Bottom && InKeyEvent.GetKey() != EKeys::LeftMouseButton)
	{
		if (InKeyEvent.IsRepeat() || bWaitConfirmRelease) return FReply::Handled();
		TakeSelectedItem();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOContainerWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		CloseContainer();
		return FReply::Handled();
	}
	if (IsInViewport() && bWaitConfirmRelease) return FReply::Handled();
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			TakeSelectedItem();
			return FReply::Handled();
		}
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOContainerWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton())) CloseContainer();
	// 칸 / 버튼 클릭은 각 버튼이 먼저 처리하므로 여기에는 빈 배경 클릭만 옴
	return FReply::Handled();
}

void ULCOContainerWidget::OpenContainer(ALCOContainer* InContainer, AActor* InInteractor)
{
	if (!IsValid(InContainer))
	{
		return;
	}

	ConfirmReleaseKey = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Interact"), EKeys::F);
	bWaitConfirmRelease = GetOwningPlayer() && GetOwningPlayer()->IsInputKeyDown(ConfirmReleaseKey);
	Container = InContainer;
	Interactor = InInteractor;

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

	ApplyContainerInputMode();
	RefreshLocalizedTexts();

	// 열 때마다 선택 초기화 → 첫 칸에 포커스 (포커스가 들어오면 상세가 그 아이템으로)
	SelectedItemID = NAME_None;
	RefreshItems();
	FocusSlotNextTick(0);
}

void ULCOContainerWidget::CloseAllOpenContainers(const UObject* WorldContextObject)
{
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(const_cast<UObject*>(WorldContextObject), FoundWidgets, ULCOContainerWidget::StaticClass(), true);

	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOContainerWidget* ContainerWidget = Cast<ULCOContainerWidget>(Widget);
		if (ContainerWidget && ContainerWidget->IsInViewport())
		{
			ContainerWidget->CloseContainer();
		}
	}
}

void ULCOContainerWidget::CloseContainer()
{
	ALCOContainer* ContainerActor = Container.Get();
	if (IsValid(ContainerActor) && ContainerActor->IsOpen())
	{
		ContainerActor->Close();
	}

	if (!IsInViewport())
	{
		RestoreGameInputMode();

		Container.Reset();
		Interactor.Reset();
		if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
		{
			if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
			{
				InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, false);
			}
		}
		return;
	}

	RestoreGameInputMode();

	Container.Reset();
	Interactor.Reset();
	RemoveFromParent();
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, false);
		}
	}
	OnContainerWidgetClosed.Broadcast();
}

void ULCOContainerWidget::RefreshItems()
{
	if (!ItemsPanel)
	{
		return;
	}

	ItemsPanel->ClearChildren();

	ALCOContainer* ContainerActor = Container.Get();
	if (!IsValid(ContainerActor) || !ItemWidgetClass)
	{
		if (EmptyText)
		{
			EmptyText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		return;
	}

	const TArray<FLCOContainerItem>& Items = ContainerActor->GetContainedItems();
	if (EmptyText)
	{
		EmptyText->SetVisibility(Items.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	bool bSelectedItemFound = false;
	int32 GridIndex = 0;
	for (const FLCOContainerItem& Item : Items)
	{
		if (Item.ItemID.IsNone() || Item.Quantity <= 0)
		{
			continue;
		}

		ULCOContainerItemWidget* ItemWidget = CreateWidget<ULCOContainerItemWidget>(GetOwningPlayer(), ItemWidgetClass);
		if (!ItemWidget)
		{
			continue;
		}

		ItemWidget->SetItem(Item.ItemID, Item.Quantity, ResolveItemName(Item.ItemID), ResolveItemIcon(Item.ItemID));
		ItemWidget->OnItemClicked.RemoveDynamic(this, &ThisClass::HandleItemClicked);
		ItemWidget->OnItemClicked.AddDynamic(this, &ThisClass::HandleItemClicked);
		ItemWidget->OnItemHighlighted.RemoveDynamic(this, &ThisClass::HandleItemHighlighted);
		ItemWidget->OnItemHighlighted.AddDynamic(this, &ThisClass::HandleItemHighlighted);
		AddGridChild(ItemWidget, GridIndex++);

		if (Item.ItemID == SelectedItemID)
		{
			bSelectedItemFound = true;
		}
	}

	// UniformGridPanel일 때만 빈 칸 채우기 (인벤토리와 같은 슬롯 스타일)
	if (Cast<UUniformGridPanel>(ItemsPanel))
	{
		const int32 Columns = FMath::Max(1, GridColumns);
		const int32 TotalSlots = FMath::Max(Columns * FMath::Max(1, MinGridRows), FMath::DivideAndRoundUp(GridIndex, Columns) * Columns);
		while (GridIndex < TotalSlots)
		{
			ULCOContainerItemWidget* EmptyWidget = CreateWidget<ULCOContainerItemWidget>(GetOwningPlayer(), ItemWidgetClass);
			if (!EmptyWidget)
			{
				break;
			}

			EmptyWidget->SetItem(NAME_None, 0, FText::GetEmpty(), nullptr);
			EmptyWidget->OnItemHighlighted.AddDynamic(this, &ThisClass::HandleItemHighlighted);
			AddGridChild(EmptyWidget, GridIndex++);
		}
	}

	// 선택했던 아이템을 다 꺼냈으면 상세 닫기, 남아 있으면 갱신
	if (bSelectedItemFound)
	{
		ShowItemDetail(SelectedItemID);
	}
	else
	{
		HideItemDetail();
	}
}

void ULCOContainerWidget::AddGridChild(UWidget* Child, int32 Index)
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

// ======================================================================
// 선택 / 상세 / 꺼내기
// ======================================================================

void ULCOContainerWidget::HandleItemHighlighted(FName ItemID)
{
	// 마우스를 올리거나 키보드로 칸을 옮기면 상세가 따라옴 (빈 칸이면 상세 닫힘)
	if (ItemID.IsNone())
	{
		HideItemDetail();
	}
	else
	{
		ShowItemDetail(ItemID);
	}
}

void ULCOContainerWidget::TakeSelectedItem()
{
	FName ItemID = SelectedItemID;
	if (ItemID.IsNone() && ItemsPanel)
	{
		for (UWidget* Child : ItemsPanel->GetAllChildren())
		{
			ULCOContainerItemWidget* ItemSlotWidget = Cast<ULCOContainerItemWidget>(Child);
			if (ItemSlotWidget && (ItemSlotWidget->HasUserFocus(GetOwningPlayer()) || ItemSlotWidget->HasUserFocusedDescendants(GetOwningPlayer())))
			{
				ItemID = ItemSlotWidget->GetItemID();
				break;
			}
		}
	}
	if (!ItemID.IsNone()) TakeAndRefocus(ItemID, GetListedQuantity(ItemID));
}

void ULCOContainerWidget::TakeAndRefocus(FName ItemID, int32 ListedQuantity)
{
	// 보관 목록의 실제 수량 기준 (칸에 표시된 수량과 다르면 실제 수량 우선)
	const int32 ActualQuantity = GetListedQuantity(ItemID);
	const int32 Quantity = ActualQuantity > 0 ? ActualQuantity : ListedQuantity;
	if (ItemID.IsNone() || Quantity <= 0)
	{
		return;
	}

	// 꺼내기 전 그 아이템의 칸 번호 (꺼낸 뒤 같은 자리에 포커스)
	int32 SlotIndex = 0;
	if (ItemsPanel)
	{
		const TArray<UWidget*> Children = ItemsPanel->GetAllChildren();
		for (int32 Index = 0; Index < Children.Num(); ++Index)
		{
			const ULCOContainerItemWidget* ItemWidget = Cast<ULCOContainerItemWidget>(Children[Index]);
			if (ItemWidget && ItemWidget->GetItemID() == ItemID)
			{
				SlotIndex = Index;
				break;
			}
		}
	}

	// 칸 수량 통째로 꺼냄. 이미 가진 아이템이면 TakeContainerItem이 MONOLOGUE_ITEM_ALREADY_OWNED 독백만 띄우고 false
	if (TakeContainerItem(ItemID, Quantity))
	{
		FocusSlotNextTick(SlotIndex);
	}
}

int32 ULCOContainerWidget::GetListedQuantity(FName ItemID) const
{
	const ALCOContainer* ContainerActor = Container.Get();
	if (!IsValid(ContainerActor))
	{
		return 0;
	}

	for (const FLCOContainerItem& Item : ContainerActor->GetContainedItems())
	{
		if (Item.ItemID == ItemID)
		{
			return Item.Quantity;
		}
	}
	return 0;
}

void ULCOContainerWidget::ShowItemDetail(FName ItemID)
{
	if (ItemID.IsNone())
	{
		HideItemDetail();
		return;
	}

	SelectedItemID = ItemID;

	if (Img_DetailIcon)
	{
		if (UTexture2D* DetailIcon = ResolveItemIcon(ItemID))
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
		Txt_DetailName->SetText(ResolveItemName(ItemID));
	}

	if (Txt_DetailType)
	{
		Txt_DetailType->SetText(ResolveItemTypeText(ItemID));
	}

	if (Txt_DetailQuantity)
	{
		// 칸 수량 표시와 같은 규칙: 2개 이상일 때만 "×N"
		const int32 ListedQuantity = GetListedQuantity(ItemID);
		Txt_DetailQuantity->SetText(FText::Format(FText::FromString(TEXT("×{0}")), FText::AsNumber(ListedQuantity)));
		Txt_DetailQuantity->SetVisibility(ListedQuantity >= 2 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (Txt_DetailDescription)
	{
		Txt_DetailDescription->SetText(ResolveItemDescription(ItemID));
	}

	if (DetailPanel)
	{
		DetailPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	UpdateItemSelectionVisuals();
}

void ULCOContainerWidget::HideItemDetail()
{
	SelectedItemID = NAME_None;

	if (DetailPanel)
	{
		DetailPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	UpdateItemSelectionVisuals();
}

FText ULCOContainerWidget::ResolveItemTypeText(FName ItemID) const
{
	const AActor* InteractorActor = Interactor.Get();
	const UInventoryComponent* Inventory = IsValid(InteractorActor) ? InteractorActor->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData)
	{
		return FText::GetEmpty();
	}

	// 인벤토리 상세와 같은 UI.csv ITEM_TYPE_* 키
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

void ULCOContainerWidget::UpdateItemSelectionVisuals()
{
	if (!ItemsPanel)
	{
		return;
	}

	for (UWidget* Child : ItemsPanel->GetAllChildren())
	{
		if (ULCOContainerItemWidget* ItemWidget = Cast<ULCOContainerItemWidget>(Child))
		{
			ItemWidget->SetSelected(!SelectedItemID.IsNone() && ItemWidget->GetItemID() == SelectedItemID);
		}
	}
}

FText ULCOContainerWidget::ResolveItemDescription(FName ItemID) const
{
	// Items.csv에 "아이템ID_DESC" 키가 있으면 번역 문구 우선 (인벤토리와 같음)
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FName DescKey(*FString::Printf(TEXT("%s_DESC"), *ItemID.ToString()));
		const FText LocalizedDesc = LocalizationSubsystem->GetItemText(DescKey);
		if (!LocalizedDesc.IsEmpty())
		{
			return LocalizedDesc;
		}
	}

	const AActor* InteractorActor = Interactor.Get();
	const UInventoryComponent* Inventory = IsValid(InteractorActor) ? InteractorActor->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Description : FText::GetEmpty();
}

// ======================================================================
// 키보드 / 패드 포커스
// ======================================================================

void ULCOContainerWidget::FocusSlotNextTick(int32 SlotIndex)
{
	if (SlotFocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SlotFocusTickerHandle);
	}

	TWeakObjectPtr<ULCOContainerWidget> WeakThis(this);
	SlotFocusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, SlotIndex](float)
	{
		if (ULCOContainerWidget* Self = WeakThis.Get())
		{
			// An Accept key-up can be consumed by SButton even when its press was blocked.
			// Keep focus here until the opening key is released, then focus the requested slot.
			if (Self->bWaitConfirmRelease && Self->IsInViewport())
			{
				Self->SetKeyboardFocus();
				return true;
			}
			Self->SlotFocusTickerHandle.Reset();
			Self->FocusSlot(SlotIndex);
		}
		return false;
	}));
}

void ULCOContainerWidget::FocusSlot(int32 SlotIndex)
{
	if (!ItemsPanel || !IsInViewport())
	{
		return;
	}

	// 아이템 칸 수 (아이템 칸이 앞쪽, 빈 칸이 뒤쪽)
	TArray<ULCOContainerItemWidget*> Slots;
	int32 ItemSlotCount = 0;
	for (UWidget* Child : ItemsPanel->GetAllChildren())
	{
		if (ULCOContainerItemWidget* ItemWidget = Cast<ULCOContainerItemWidget>(Child))
		{
			Slots.Add(ItemWidget);
			if (!ItemWidget->IsEmptySlot())
			{
				++ItemSlotCount;
			}
		}
	}

	if (Slots.IsEmpty())
	{
		return;
	}

	// 아이템이 남아 있으면 아이템 칸 안에서 고름 (마지막 아이템을 꺼냈으면 바로 앞 칸), 다 비었으면 첫 칸
	const int32 TargetIndex = ItemSlotCount > 0 ? FMath::Clamp(SlotIndex, 0, ItemSlotCount - 1) : 0;
	Slots[TargetIndex]->FocusSlot();
}

bool ULCOContainerWidget::TakeContainerItem(FName ItemID, int32 Quantity)
{
	ALCOContainer* ContainerActor = Container.Get();
	AActor* InteractorActor = Interactor.Get();
	if (!IsValid(ContainerActor) || !IsValid(InteractorActor) || ItemID.IsNone() || Quantity <= 0)
	{
		return false;
	}

	// 중복 불가 아이템(증거품 / 열쇠 / 장비)을 이미 가지고 있으면 꺼내지 않고 독백으로 알림 (필드 아이템과 같은 처리)
	if (const UInventoryComponent* Inventory = InteractorActor->FindComponentByClass<UInventoryComponent>())
	{
		if (Inventory->GetItemData(ItemID) && !Inventory->CanAddItem(ItemID))
		{
			ULCOMonologueSubsystem::ShowMonologueByKey(this, TEXT("MONOLOGUE_ITEM_ALREADY_OWNED"));
			return false;
		}
	}

	if (!ContainerActor->TakeItem(InteractorActor, ItemID, Quantity))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOContainerWidget] TakeContainerItem failed. ItemID=%s Quantity=%d"),
			*ItemID.ToString(),
			Quantity);
		return false;
	}

	// 획득 알림은 UInventoryComponent::OnItemAdded를 받은 LCONotificationSubsystem이 띄움
	// (필드 아이템 / 대화 지급 등 모든 획득 경로에서 같은 알림이 뜨도록 여기서 직접 호출하지 않음)

	OnContainerWidgetItemTaken.Broadcast(ContainerActor, ItemID, Quantity);
	RefreshItems();
	return true;
}

void ULCOContainerWidget::HandleCloseButtonClicked()
{
	CloseContainer();
}

void ULCOContainerWidget::HandleItemClicked(FName ItemID, int32 ListedQuantity)
{
	// 좌클릭 / Enter = 그 칸 수량 통째로 바로 꺼내기
	TakeAndRefocus(ItemID, ListedQuantity);
}

void ULCOContainerWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshLocalizedTexts();
	RefreshItems();
}

void ULCOContainerWidget::BindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOContainerWidget::UnbindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOContainerWidget::RefreshLocalizedTexts()
{
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		if (ContainerTitleText)
		{
			ContainerTitleText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	if (ContainerTitleText)
	{
		// 열린 액터가 고른 제목 키 (없으면 기본 "수납장")
		const ALCOContainer* ContainerActor = Container.Get();
		const FName ContainerNameKey = IsValid(ContainerActor) ? ContainerActor->GetContainerTitleKey() : FName(TEXT("CONTAINER_STORAGE_CABINET"));
		const FText ContainerTitle = LocalizationSubsystem->GetUIText(ContainerNameKey);

		if (!ContainerNameKey.IsNone() && !ContainerTitle.IsEmpty() && ContainerTitle.ToString() != ContainerNameKey.ToString())
		{
			ContainerTitleText->SetText(ContainerTitle);
			ContainerTitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			ContainerTitleText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (EmptyText)
	{
		EmptyText->SetText(LocalizationSubsystem->GetUIText(TEXT("CONTAINER_EMPTY")));
	}

	if (Txt_KeyHint_Take)
	{
		// UI.csv CONTAINER_TAKE (꺼내기)
		Txt_KeyHint_Take->SetText(FText::Format(NSLOCTEXT("LCOContainer", "BoundKeyHint", "{0} [{1}]"),
			LocalizationSubsystem->GetUIText(TEXT("CONTAINER_TAKE")),
			ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Interact"), EKeys::F).GetDisplayName()));
	}

	if (Txt_KeyHint_Close)
	{
		Txt_KeyHint_Close->SetText(FText::Format(NSLOCTEXT("LCOContainer", "BoundKeyHint", "{0} [{1}]"),
			LocalizationSubsystem->GetUIText(TEXT("KEYHINT_CLOSE")),
			ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Cancel"), EKeys::RightMouseButton).GetDisplayName()));
	}
}

void ULCOContainerWidget::ApplyContainerInputMode()
{
	APlayerController* PC = GetOwningPlayer();
	if (bContainerInputModeApplied && InputModePlayerController.Get() != PC)
	{
		RestoreGameInputMode();
	}
	if (!PC || !PC->IsLocalPlayerController())
	{
		return;
	}

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetWidgetToFocus(TakeWidget());

	if (!bContainerInputModeApplied)
	{
		InputModePlayerController = PC;
		bPreviousShowMouseCursor = PC->bShowMouseCursor;

		// 기존 차단과 별개로 한 번만 추가하고, 닫을 때 추가한 한 번만 해제한다.
		PC->SetIgnoreMoveInput(true);
		bMoveInputBlockedByThisWidget = true;
		PC->SetIgnoreLookInput(true);
		bLookInputBlockedByThisWidget = true;
	}

	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(true);
	bContainerInputModeApplied = true;
}

void ULCOContainerWidget::RestoreGameInputMode()
{
	// OwningPlayer가 바뀌더라도 실제 차단을 적용한 컨트롤러에서 정리한다.
	if (APlayerController* PC = InputModePlayerController.Get())
	{
		if (bMoveInputBlockedByThisWidget) PC->SetIgnoreMoveInput(false);
		if (bLookInputBlockedByThisWidget) PC->SetIgnoreLookInput(false);

		// 입력 차단 해제는 커서/모드 복구 옵션과 무관하게 수행한다.
		if (bContainerInputModeApplied && bRestoreGameInputOnClose && ShouldRestoreGameOnlyInputMode(PC))
		{
			UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
			PC->SetShowMouseCursor(false);
			ULCODialogueSubsystem::ReapplyActiveDialogueInput(PC);
		}
	}

	bMoveInputBlockedByThisWidget = false;
	bLookInputBlockedByThisWidget = false;
	InputModePlayerController.Reset();
	bContainerInputModeApplied = false;
}

bool ULCOContainerWidget::ShouldRestoreGameOnlyInputMode(APlayerController* PC) const
{
	if (!PC || UGameplayStatics::IsGamePaused(this)) return false;
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	return !(LCOPC && (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsDialogueLogOpen()));
}

FText ULCOContainerWidget::ResolveItemName(FName ItemID) const
{
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText LocalizedItemName = LocalizationSubsystem->GetItemText(ItemID);
		if (!LocalizedItemName.IsEmpty())
		{
			return LocalizedItemName;
		}
	}

	const AActor* InteractorActor = Interactor.Get();
	const UInventoryComponent* Inventory = IsValid(InteractorActor) ? InteractorActor->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->ItemName : FText::FromString(ItemID.ToString());
}

UTexture2D* ULCOContainerWidget::ResolveItemIcon(FName ItemID) const
{
	const AActor* InteractorActor = Interactor.Get();
	const UInventoryComponent* Inventory = IsValid(InteractorActor) ? InteractorActor->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Icon : nullptr;
}
