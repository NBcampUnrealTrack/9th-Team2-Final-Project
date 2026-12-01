#include "Interaction/LCOContainer.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

ALCOContainer::ALCOContainer()
{
	// 아이템 정보 DataTable 기본 경로 (Content/Data/DT/DT_ItemData)
	ItemDataTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Data/DT/DT_ItemData.DT_ItemData")));
}

FName ALCOContainer::GetContainerTitleKey() const
{
	return ContainerTitleKey.IsNone() ? FName(TEXT("CONTAINER_STORAGE_CABINET")) : ContainerTitleKey;
}

TArray<FName> ALCOContainer::GetContainerTitleKeyOptions() const
{
	// UI.csv에 이미 있는 키만
	return {
		TEXT("CONTAINER_STORAGE_CABINET"),
		TEXT("CONTAINER_DRAWER"),
		TEXT("CONTAINER_DESK_DRAWER"),
		TEXT("CONTAINER_FRONT_DESK_DRAWER"),
		TEXT("CONTAINER_SAFE"),
		TEXT("CONTAINER_TRASH_CAN")
	};
}

bool ALCOContainer::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	// 열려 있는 동안(UI 사용 중)에는 상호작용 불가
	return bBlockInteractionWhileOpen && IsOpen();
}

FText ALCOContainer::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (!IsLocked() && IsOpen())
	{
		return OpenPrompt;
	}

	return Super::GetInteractionPrompt_Implementation(SourceComponent, Interactor);
}

FLCOActorSaveState ALCOContainer::SaveActorState_Implementation() const
{
	// 열림·잠금은 부모가 채움 → 남은 아이템만 추가
	FLCOActorSaveState State = Super::SaveActorState_Implementation();
	for (const FLCOContainerItem& Item : ContainedItems)
	{
		FLCOSavedItem SavedItem;
		SavedItem.ItemID = Item.ItemID;
		SavedItem.Quantity = Item.Quantity;
		State.Items.Add(SavedItem);
	}
	return State;
}

void ALCOContainer::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 창고의 열림은 "UI 사용 중" 상태라, 열린 채로 복원하면 bBlockInteractionWhileOpen 때문에 다시 열 수 없게 됨
	// UI를 연 채로 맵 상태가 기록된 경우를 대비해 항상 닫힌 상태로 복원
	FLCOActorSaveState ClosedState = State;
	ClosedState.bIsOpen = false;
	Super::LoadActorState_Implementation(ClosedState);

	// 저장된 남은 아이템으로 교체
	ContainedItems.Reset();
	for (const FLCOSavedItem& SavedItem : State.Items)
	{
		FLCOContainerItem Item;
		Item.ItemID = SavedItem.ItemID;
		Item.Quantity = SavedItem.Quantity;
		ContainedItems.Add(Item);
	}
}

void ALCOContainer::HandleUnlockedInteraction(AActor* Interactor)
{
	if (!IsOpen())
	{
		Open();
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOContainer] %s Opened by %s (Items: %d)"),
		*GetName(), *GetNameSafe(Interactor), ContainedItems.Num());

	OnContainerOpened(Interactor);
	OnContainerOpenedDelegate.Broadcast(this, Interactor);
}

bool ALCOContainer::TakeItem(AActor* Interactor, FName ItemID, int32 Quantity)
{
	if (!IsValid(Interactor) || ItemID.IsNone() || Quantity <= 0)
	{
		return false;
	}

	// 보관 목록에서 해당 아이템 항목 찾기
	const int32 ItemIndex = ContainedItems.IndexOfByPredicate([ItemID](const FLCOContainerItem& Item)
	{
		return Item.ItemID == ItemID;
	});

	if (ItemIndex == INDEX_NONE || ContainedItems[ItemIndex].Quantity < Quantity)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOContainer] %s TakeItem failed: not enough %s"), *GetName(), *ItemID.ToString());
		return false;
	}

	UInventoryComponent* Inventory = Interactor->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOContainer] %s TakeItem failed: %s has no InventoryComponent"),
			*GetName(), *GetNameSafe(Interactor));
		return false;
	}

	// AddItem은 DataTable에 없는 아이템을 무시하므로, 창고에서 빼기 전에 먼저 확인
	// (확인하지 않으면 인벤토리에는 안 들어가고 창고에서만 사라짐)
	if (!Inventory->GetItemData(ItemID))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOContainer] %s TakeItem failed: %s is not in inventory ItemDataTable (or ItemDataTable is not set)"),
			*GetName(), *ItemID.ToString());
		return false;
	}

	// 증거품·열쇠·장비를 이미 가지고 있으면 AddItem이 무시하므로, 창고에서 빼지 않고 실패 처리
	// (확인하지 않으면 인벤토리에는 안 들어가고 창고에서만 사라짐)
	if (!Inventory->CanAddItem(ItemID))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOContainer] %s TakeItem skipped: %s already owned"),
			*GetName(), *ItemID.ToString());
		return false;
	}

	Inventory->AddItem(ItemID, Quantity);

	// 보관 수량 감소, 0이 되면 항목 삭제
	ContainedItems[ItemIndex].Quantity -= Quantity;
	if (ContainedItems[ItemIndex].Quantity <= 0)
	{
		ContainedItems.RemoveAt(ItemIndex);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOContainer] %s ItemTaken: %s x%d"), *GetName(), *ItemID.ToString(), Quantity);

	OnItemTaken(Interactor, ItemID, Quantity);
	OnItemTakenDelegate.Broadcast(this, Interactor, ItemID, Quantity);
	return true;
}

TArray<FName> ALCOContainer::GetItemIDOptions() const
{
	if (const UDataTable* Table = ItemDataTable.LoadSynchronous())
	{
		return Table->GetRowNames();
	}

	return TArray<FName>();
}
