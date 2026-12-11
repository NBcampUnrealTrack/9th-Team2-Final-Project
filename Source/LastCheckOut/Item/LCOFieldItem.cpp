#include "Item/LCOFieldItem.h"
#include "Interaction/LCOInteractComponent.h"
#include "Inventory/InventoryComponent.h" // FItemData 포함 (GetItemData 반환형)
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "TimerManager.h"
#include "UI/LCOMonologueSubsystem.h"

namespace LCOFieldItemPrivate
{
	// 상호작용 문구 형식 (UI.csv, {0} = 아이템 이름)
	static const FName PickupPromptFormatKey(TEXT("INTERACT_PICKUP_FORMAT"));

	// 중복 획득이 불가능한 아이템을 이미 가지고 있을 때 독백 (UI.csv)
	static const FName AlreadyOwnedMonologueKey(TEXT("MONOLOGUE_ITEM_ALREADY_OWNED"));

	// 생성자 기본 문구 (이 값이면 UI.csv 형식을 우선 사용, 직접 바꾼 문구면 그대로 사용)
	static const TCHAR* DefaultPickupPromptFormat = TEXT("{ItemName} 줍기");
}

ALCOFieldItem::ALCOFieldItem()
{
	PrimaryActorTick.bCanEverTick = false;

	// 상호작용 컴포넌트를 루트로 사용 (ALCOOpenableBase는 Scene Root + BP 메시 구조지만, 필드 아이템은 메시 하나라 컴포넌트 자체를 루트로) (기본 Cube 메시, BlockAll 충돌, 외곽선 Self)
	InteractComponent = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("InteractComponent"));
	SetRootComponent(InteractComponent);

	// 아이템 정보 DataTable 기본 경로 (ALCOContainer와 동일)
	ItemDataTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Data/DT/DT_ItemData.DT_ItemData")));

	PickupPromptFormat = NSLOCTEXT("LCOFieldItem", "PickupPrompt", "{ItemName} 줍기");
}

void ALCOFieldItem::BeginPlay()
{
	Super::BeginPlay();
	if (IsSensePracticeItem()) SetSensePracticeState(false, false);
	if (!HasPickupCondition()) return;

	UGameInstance* GameInstance = GetGameInstance();
	ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	PickupStorySubsystem = Story;
	PickupNotebookSubsystem = Notebook;
	if (Story)
	{
		Story->OnStateFlagChanged.AddUniqueDynamic(this, &ThisClass::HandlePickupStateFlagChanged);
		Story->OnStoryFlagUnlocked.AddUniqueDynamic(this, &ThisClass::HandlePickupStoryFlagUnlocked);
		Story->OnChapterAdvanced.AddUniqueDynamic(this, &ThisClass::HandlePickupChapterAdvanced);
	}
	if (Notebook)
	{
		// 수첩 조건과 세이브 복원 후 일괄 변경도 반영한다.
		Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::RefreshPickupCondition);
	}

	// 목표 완료와 직접적인 챕터 변경에는 알림이 없어 미충족 동안만 폴링한다.
	bPollPickupCondition = !Story || !PickupCondition.RequiredChapterID.IsNone()
		|| !PickupCondition.RequiredCompletedObjectives.IsEmpty()
		|| (!Notebook && (!PickupCondition.RequiredNotebookEntries.IsEmpty()
			|| !PickupCondition.ForbiddenNotebookEntries.IsEmpty()));
	RefreshPickupCondition();
}

bool ALCOFieldItem::IsSensePracticeItem() const
{
	static const FName SensePracticeItemTag(TEXT("SensePracticeItem"));
	return ActorHasTag(SensePracticeItemTag);
}

void ALCOFieldItem::SetSensePracticeState(bool bVisible, bool bPickupEnabled)
{
	bSensePracticePickupEnabled = bPickupEnabled;
	SetActorHiddenInGame(!bVisible || bPickedUp);
	SetActorEnableCollision(bVisible && !bPickedUp);
	if (InteractComponent) InteractComponent->SetInteractionEnabled(bPickupEnabled && !bPickedUp);
}

void ALCOFieldItem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULCOStorySubsystem* Story = PickupStorySubsystem.Get())
	{
		Story->OnStateFlagChanged.RemoveDynamic(this, &ThisClass::HandlePickupStateFlagChanged);
		Story->OnStoryFlagUnlocked.RemoveDynamic(this, &ThisClass::HandlePickupStoryFlagUnlocked);
		Story->OnChapterAdvanced.RemoveDynamic(this, &ThisClass::HandlePickupChapterAdvanced);
	}
	if (ULCONotebookSubsystem* Notebook = PickupNotebookSubsystem.Get())
	{
		Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::RefreshPickupCondition);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PickupConditionTimer);
	}
	PickupStorySubsystem.Reset();
	PickupNotebookSubsystem.Reset();
	Super::EndPlay(EndPlayReason);
}

bool ALCOFieldItem::HasPickupCondition() const
{
	return !PickupCondition.RequiredChapterID.IsNone() || !PickupCondition.RequiredCompletedObjectives.IsEmpty()
		|| !PickupCondition.RequiredFlags.IsEmpty() || !PickupCondition.RequiredStateFlags.IsEmpty()
		|| !PickupCondition.RequiredNotebookEntries.IsEmpty()
		|| !PickupCondition.ForbiddenStateFlags.IsEmpty() || !PickupCondition.ForbiddenNotebookEntries.IsEmpty();
}

void ALCOFieldItem::RefreshPickupCondition()
{
	if (!HasPickupCondition()) return;
	const bool bCanPickUp = !IsInteractionLocked_Implementation(nullptr, nullptr);
	if (InteractComponent)
	{
		if (!bCanPickUp)
		{
			InteractComponent->SetFocused(false);
			if (!bPickupTraceSuppressed)
			{
				OriginalPickupVisibilityResponse = InteractComponent->GetCollisionResponseToChannel(ECC_Visibility);
				bPickupTraceSuppressed = true;
			}
			// 비활성화 플래그만으로는 단일 라인트레이스를 통과하지 못한다.
			InteractComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		}
		else if (bPickupTraceSuppressed)
		{
			InteractComponent->SetCollisionResponseToChannel(ECC_Visibility, OriginalPickupVisibilityResponse);
			bPickupTraceSuppressed = false;
		}
		InteractComponent->SetInteractionEnabled(bCanPickUp);
	}

	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (!bPickedUp && !bCanPickUp && bPollPickupCondition)
		{
			if (!Timers.IsTimerActive(PickupConditionTimer))
			{
				Timers.SetTimer(PickupConditionTimer, this, &ThisClass::RefreshPickupCondition, 0.5f, true);
			}
		}
		else
		{
			Timers.ClearTimer(PickupConditionTimer);
		}
	}
}

void ALCOFieldItem::HandlePickupStateFlagChanged(FName FlagName, bool bIsSet)
{
	RefreshPickupCondition();
}

void ALCOFieldItem::HandlePickupStoryFlagUnlocked(ELCOStoryFlag Flag)
{
	RefreshPickupCondition();
}

void ALCOFieldItem::HandlePickupChapterAdvanced(FName CompletedChapterID, FName NewChapterID)
{
	RefreshPickupCondition();
}

void ALCOFieldItem::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	TryPickUp(Interactor);
}

bool ALCOFieldItem::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	// 이미 주웠으면 상호작용 불가 (숨김 + 충돌 해제 전 한 프레임 사이의 중복 입력 방지)
	return bPickedUp || (IsSensePracticeItem() && !bSensePracticePickupEnabled)
		|| (HasPickupCondition() && !PickupCondition.IsMet(this));
}

FText ALCOFieldItem::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (HasPickupCondition() && !PickupCondition.IsMet(this)) return FText::GetEmpty();

	// 비어 있으면 InteractComponent의 기본 문구(InteractPrompt)를 사용
	if (PickupPromptFormat.IsEmpty())
	{
		return FText::GetEmpty();
	}

	const FText ItemName = GetItemDisplayName();

	// 기본 문구를 쓰는 경우에만 UI.csv의 언어별 형식으로 교체 (BP/인스턴스에서 직접 바꾼 문구는 존중)
	if (PickupPromptFormat.ToString() == LCOFieldItemPrivate::DefaultPickupPromptFormat)
	{
		const UGameInstance* GameInstance = GetGameInstance();
		if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
		{
			// GetUIText는 키가 없으면 키 문자열 자체를 돌려주므로 비교해서 걸러냄
			const FText LocalizedFormat = Localization->GetUIText(LCOFieldItemPrivate::PickupPromptFormatKey);
			if (!LocalizedFormat.IsEmpty() && LocalizedFormat.ToString() != LCOFieldItemPrivate::PickupPromptFormatKey.ToString())
			{
				return FText::Format(LocalizedFormat, ItemName);
			}
		}
	}

	// CSV에 키가 없거나 문구를 직접 지정한 경우: 기존 {ItemName} 형식
	FFormatNamedArguments Args;
	Args.Add(TEXT("ItemName"), ItemName);
	return FText::Format(PickupPromptFormat, Args);
}

FText ALCOFieldItem::GetItemDisplayName() const
{
	// Items.csv의 현재 언어 이름 우선 (인벤토리·퀵슬롯과 같은 키 = ItemID)
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			const FText LocalizedName = Localization->GetItemText(ItemID);
			if (!LocalizedName.IsEmpty())
			{
				return LocalizedName;
			}
		}
	}

	// CSV에 없으면 DataTable의 ItemName
	if (const UDataTable* Table = ItemDataTable.LoadSynchronous())
	{
		if (const FItemData* Data = Table->FindRow<FItemData>(ItemID, TEXT("LCOFieldItem"), false))
		{
			return Data->ItemName;
		}
	}

	return FText::FromName(ItemID);
}

bool ALCOFieldItem::TryPickUp(AActor* Interactor)
{
	if (IsInteractionLocked_Implementation(nullptr, Interactor)
		|| !IsValid(Interactor) || ItemID.IsNone() || Quantity <= 0)
	{
		return false;
	}

	UInventoryComponent* Inventory = Interactor->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOFieldItem] %s PickUp failed: %s has no InventoryComponent"),
			*GetName(), *GetNameSafe(Interactor));
		return false;
	}

	// ALCOContainer::TakeItem과 같은 이유로 먼저 확인
	// (AddItem은 DataTable에 없는 아이템을 무시하므로, 확인 없이 숨기면 아이템만 사라짐)
	const FItemData* ItemData = Inventory->GetItemData(ItemID);
	if (!ItemData)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOFieldItem] %s PickUp failed: %s is not in inventory ItemDataTable (or ItemDataTable is not set)"),
			*GetName(), *ItemID.ToString());
		return false;
	}

	// 증거품·열쇠·장비를 이미 가지고 있으면 AddItem이 조용히 무시하므로 (판정: UInventoryComponent::CanAddItem),
	// 그 전에 막아서 필드에 그대로 남기고 독백으로 알려준다 (획득 알림·숨김 처리 없음)
	if (!Inventory->CanAddItem(ItemID))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOFieldItem] %s PickUp skipped: %s already owned"),
			*GetName(), *ItemID.ToString());
		ULCOMonologueSubsystem::ShowMonologueByKey(this, LCOFieldItemPrivate::AlreadyOwnedMonologueKey);
		return false;
	}

	// 캐비닛과 같은 지급 경로 → 증거품도 캐비닛에서 얻을 때와 동일하게 처리된다
	Inventory->AddItem(ItemID, Quantity);

	bPickedUp = true;

	UE_LOG(LogTemp, Log, TEXT("[LCOFieldItem] %s PickedUp: %s x%d by %s"),
		*GetName(), *ItemID.ToString(), Quantity, *GetNameSafe(Interactor));

	OnPickedUp(Interactor);
	OnPickedUpDelegate.Broadcast(this, Interactor, ItemID, Quantity);

	ApplyPickedUpState();
	return true;
}

void ALCOFieldItem::ApplyPickedUpState()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PickupConditionTimer);
	}

	if (InteractComponent)
	{
		InteractComponent->SetFocused(false);
		InteractComponent->SetInteractionEnabled(false);
	}

	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

FLCOActorSaveState ALCOFieldItem::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	if (!bPickedUp)
	{
		FLCOSavedItem SavedItem;
		SavedItem.ItemID = ItemID;
		SavedItem.Quantity = Quantity;
		State.Items.Add(SavedItem);
	}
	return State;
}

void ALCOFieldItem::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 저장된 남은 아이템이 없으면 이미 주운 것
	bPickedUp = State.Items.IsEmpty();
	if (bPickedUp)
	{
		ApplyPickedUpState();
	}
	else if (HasActorBegunPlay())
	{
		RefreshPickupCondition();
	}
}

TArray<FName> ALCOFieldItem::GetItemIDOptions() const
{
	if (const UDataTable* Table = ItemDataTable.LoadSynchronous())
	{
		return Table->GetRowNames();
	}

	return TArray<FName>();
}
