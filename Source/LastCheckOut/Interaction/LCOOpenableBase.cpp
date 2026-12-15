#include "Interaction/LCOOpenableBase.h"
#include "Inventory/InventoryComponent.h"
#include "Components/ChildActorComponent.h"

ALCOOpenableBase::ALCOOpenableBase()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	ClosePrompt = NSLOCTEXT("LCOInteraction", "OpenableClosePrompt", "닫기");
	LockedPrompt = NSLOCTEXT("LCOInteraction", "OpenableLockedPrompt", "잠겨 있다");
	UnlockWithKeyPrompt = NSLOCTEXT("LCOInteraction", "OpenableUnlockWithKeyPrompt", "열쇠로 열기");
}

void ALCOOpenableBase::BeginPlay()
{
	Super::BeginPlay();

	// 맵 상태 복원(모든 BeginPlay 이후)보다 먼저 이름을 고정해야 저장 / 복원 키가 맞음
	ApplyStableChildActorName();

	// 에디터에서 설정한 시작 상태를 BP 연출에 반영
	OnInitialized(bIsOpen);
}

void ALCOOpenableBase::ApplyStableChildActorName()
{
	const UChildActorComponent* ParentComp = GetParentComponent();
	const AActor* ParentActor = ParentComp ? ParentComp->GetOwner() : nullptr;
	if (!ParentActor)
	{
		return;
	}

	// 부모 이름은 레벨에 배치된 이름이라 실행마다 같고, 컴포넌트 이름은 부모 안에서 유일 → 레벨 안에서 유일
	const FString StableName = FString::Printf(TEXT("%s__%s"), *ParentActor->GetName(), *ParentComp->GetName());
	if (GetName() == StableName)
	{
		return;
	}

	if (!Rename(*StableName, nullptr, REN_Test))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOOpenable] %s: 이름을 %s(으)로 바꿀 수 없어 맵 상태 저장이 어긋날 수 있음"), *GetName(), *StableName);
		return;
	}

	Rename(*StableName, nullptr, REN_DoNotDirty | REN_DontCreateRedirectors | REN_NonTransactional);
}

void ALCOOpenableBase::SetInitialState(bool bOpen, bool bLocked)
{
	const bool bOpenStateChanged = bIsOpen != bOpen || bPartiallyOpen;
	bIsOpen = bOpen;
	bIsLocked = bLocked;
	bPartiallyOpen = false;

	// BeginPlay 전이면 BeginPlay에서 OnInitialized로 모습을 맞추므로 여기서는 값만 바꿈
	if (HasActorBegunPlay())
	{
		OnInitialized(bIsOpen);
	}

	if (bOpenStateChanged)
	{
		NotifyOpenStateChanged();
	}
}

void ALCOOpenableBase::SetRequiredItem(FName ItemID, bool bConsume)
{
	RequiredItemID = ItemID;
	bConsumeKeyItem = bConsume;
}

void ALCOOpenableBase::SetCanClose(bool bInCanClose)
{
	bCanClose = bInCanClose;
}

void ALCOOpenableBase::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	// 쿨타임 중이면 입력만 무시 (포커스 / 문구는 유지). 코드에서 직접 부르는 Open() / Close()에는 적용하지 않음
	const float CurrentTime = GetWorld()->GetTimeSeconds();
	if (InteractionCooldown > 0.f && LastInteractionTime >= 0.f && CurrentTime - LastInteractionTime < InteractionCooldown)
	{
		return;
	}

	LastInteractionTime = CurrentTime;

	// 잠겨 있고 열쇠도 없으면 잠김 피드백만 주고 종료
	if (bIsLocked && !TryUnlockWithKey(Interactor))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s is locked"), *GetName());
		OnLockedTry(Interactor);
		return;
	}

	HandleUnlockedInteraction(Interactor);
}

bool ALCOOpenableBase::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return bIsOpen && !bCanClose;
}

FText ALCOOpenableBase::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (bIsLocked)
	{
		return HasKeyItem(Interactor) ? UnlockWithKeyPrompt : LockedPrompt;
	}

	return bIsOpen ? ClosePrompt : OpenPrompt;
}

FLCOActorSaveState ALCOOpenableBase::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsOpen = bIsOpen;
	State.bIsLocked = bIsLocked;
	return State;
}

void ALCOOpenableBase::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	const bool bOpenStateChanged = bIsOpen != State.bIsOpen || bPartiallyOpen;
	bIsOpen = State.bIsOpen;
	bIsLocked = State.bIsLocked;
	bPartiallyOpen = false;

	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s LoadActorState (Open: %d, Locked: %d)"), *GetName(), bIsOpen, bIsLocked);

	// 애니메이션 없이 열림 / 닫힘 모습으로 맞춤
	OnInitialized(bIsOpen);

	if (bOpenStateChanged)
	{
		NotifyOpenStateChanged();
	}
}

void ALCOOpenableBase::HandleUnlockedInteraction(AActor* Interactor)
{
	if (bIsOpen)
	{
		if (bCanClose)
		{
			Close();
		}
	}
	else
	{
		Open();
	}
}

void ALCOOpenableBase::Open()
{
	if (bIsOpen || bIsLocked)
	{
		return;
	}

	bIsOpen = true;

	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s Open%s"), *GetName(), bPartiallyOpen ? TEXT(" (from partial)") : TEXT(""));
	bPartiallyOpen = false;
	OnOpened();
	NotifyOpenStateChanged();
}

void ALCOOpenableBase::Close()
{
	if (!bIsOpen)
	{
		return;
	}

	bIsOpen = false;
	bPartiallyOpen = false;

	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s Close"), *GetName());
	OnClosed();
	NotifyOpenStateChanged();
}

void ALCOOpenableBase::SetPartiallyOpen(bool bInPartiallyOpen)
{
	const bool bOpenStateChanged = bPartiallyOpen != bInPartiallyOpen || (bInPartiallyOpen && bIsOpen);
	if (bInPartiallyOpen)
	{
		// 열리던 중에 멈춘 문만 대상. 모습은 그대로 두고 상태만 닫힘 (OnClosed 호출 안 함)
		if (!bIsOpen)
		{
			return;
		}
		bIsOpen = false;
	}

	bPartiallyOpen = bInPartiallyOpen;

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s PartiallyOpen = %d"), *GetName(), bPartiallyOpen);

	if (bOpenStateChanged)
	{
		NotifyOpenStateChanged();
	}
}

void ALCOOpenableBase::Unlock()
{
	if (!bIsLocked)
	{
		return;
	}

	bIsLocked = false;

	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s Unlock"), *GetName());
	OnUnlocked();
}

void ALCOOpenableBase::Lock()
{
	bIsLocked = true;

	UE_LOG(LogTemp, Log, TEXT("[LCOOpenable] %s Lock"), *GetName());
}

bool ALCOOpenableBase::HasKeyItem(const AActor* Interactor) const
{
	// 열쇠가 지정되지 않았으면 열쇠로 열 수 없음
	if (RequiredItemID.IsNone() || !IsValid(Interactor))
	{
		return false;
	}

	const UInventoryComponent* Inventory = Interactor->FindComponentByClass<UInventoryComponent>();
	return Inventory && Inventory->HasItem(RequiredItemID);
}

bool ALCOOpenableBase::TryUnlockWithKey(AActor* Interactor)
{
	if (!HasKeyItem(Interactor))
	{
		return false;
	}

	if (bConsumeKeyItem)
	{
		Interactor->FindComponentByClass<UInventoryComponent>()->RemoveItem(RequiredItemID, 1);
	}

	Unlock();
	return true;
}
