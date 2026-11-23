#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InventorySlot.h"
#include "Engine/DataTable.h"
#include "Item/ItemData.h"
#include "InventoryComponent.generated.h"

class ALCOPlayerCharacter;
class UDataTable;

// 인벤토리 내용이 변경되었을 때 발생하는 이벤트
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);

// 아이템이 실제로 인벤토리에 들어왔을 때 (중복이라 무시된 경우 / 세이브 복원은 제외)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInventoryItemAdded, FName, ItemID, int32, Quantity);

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class LASTCHECKOUT_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

protected:
	virtual void BeginPlay() override;

public:

	// 플레이어가 가지고 있는 아이템 슬롯 목록
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FInventorySlot> InventorySlots;
	
	// ------------------------------------------------------------------------------------------------------
	
	// 아이템을 인벤토리에 추가
	UFUNCTION(BlueprintCallable)
	void AddItem(FName ItemID, int32 Quantity);

	// AddItem으로 실제로 들어가는지 (DataTable에 있고, 중복 불가 아이템을 이미 가지고 있지 않음)
	// 필드 아이템 / 수납장 / 대화 지급이 같은 기준을 쓰도록 이 함수 하나로 판정
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanAddItem(FName ItemID) const;

	// 특정 아이템을 가지고 있는지 확인
	UFUNCTION(BlueprintCallable)
	bool HasItem(FName ItemID) const;

	// 특정 아이템의 현재 보유 개수 반환
	UFUNCTION(BlueprintPure)
	int32 GetItemCount(FName ItemID) const;

	// 특정 아이템을 인벤토리에서 제거
	UFUNCTION(BlueprintCallable)
	bool RemoveItem(FName ItemID, int32 Quantity);

	// 장비 아이템 사용 처리
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseEquipment(FName ItemID);
	
	// 아이템 ID를 기준으로 아이템 사용 처리
	// 소비 아이템은 사용 후 1개 소모
	// 비소모 아이템은 해당 기능만 실행
	UFUNCTION(BlueprintCallable)
	bool UseItem(FName ItemID);
	
	// ---------------------------------------------------------------------------------------------------------
	
	// 아이템 정보를 저장하고 있는 DataTable
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDataTable> ItemDataTable;
	
	// 수첩 데이터가 저장된 DataTable
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDataTable> NotebookTable;
	
	// ItemID를 이용해 DataTable에서 아이템 정보를 가져옴
	const FItemData* GetItemData(FName ItemID) const;
	
	// ---------------------------------------------------------------------------------------------------------
	
	// 인벤토리 변경 이벤트
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryChanged OnInventoryChanged;

	// 아이템 획득 이벤트 (획득 알림은 LCONotificationSubsystem이 이 이벤트를 받아 띄움)
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryItemAdded OnItemAdded;

private:
	// 같은 ItemID를 두 개 가질 수 없는 종류 (증거품 / 열쇠 / 장비)
	static bool IsUniqueItemType(EItemType ItemType);
	

};