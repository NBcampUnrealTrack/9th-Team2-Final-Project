#include "Interaction/LCODrawerContainer.h"
#include "Interaction/LCOInteractComponent.h"
#include "AI/SuspicionComponent.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "Item/LCOFieldItem.h"

ALCODrawerContainer::ALCODrawerContainer()
{
	DrawerOpenPrompt = NSLOCTEXT("LCOInteraction", "DrawerOpenPrompt", "서랍 열기");
	DrawerClosePrompt = NSLOCTEXT("LCOInteraction", "DrawerClosePrompt", "서랍 닫기");
	ContentsPrompt = NSLOCTEXT("LCOInteraction", "DrawerContentsPrompt", "살펴보기");
}

void ALCODrawerContainer::BeginPlay()
{
	// Super에서도 BP BeginPlay / OnInitialized가 실행되므로 닫힌 위치에서 먼저 붙인다.
	AttachFieldItemsToDrawer();

	Super::BeginPlay();

	OnDrawerInitialized(bDrawerOpen);
}

void ALCODrawerContainer::AttachFieldItemsToDrawer()
{
	TInlineComponentArray<UPrimitiveComponent*> DrawerComponents;
	GetComponents(DrawerComponents);
	UPrimitiveComponent* DrawerMesh = nullptr;
	for (UPrimitiveComponent* Component : DrawerComponents)
	{
		if (Component->GetFName() == DrawerMeshComponentName)
		{
			DrawerMesh = Component;
			break;
		}
	}

	if (!DrawerMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODrawerContainer] %s: Drawer mesh component '%s' not found"),
			*GetName(), *DrawerMeshComponentName.ToString());
		return;
	}

	const FBox Bounds = DrawerMesh->CalcBounds(DrawerMesh->GetComponentTransform()).GetBox();
	// 위쪽은 확장하지 않아 위 서랍 바닥의 아이템과 범위가 겹치지 않게 한다.
	const FBox DrawerBounds = Bounds.ExpandBy(FVector(2.f, 2.f, 2.f), FVector(2.f, 2.f, 0.f));
	// BeginPlay를 마친 액터 목록에 의존하지 않는다 (ChildActor 서랍과 레벨 아이템의 실행 순서는 보장되지 않음).
	const FName AttachToDrawerTag(TEXT("AttachToDrawer"));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Item = *It;
		if (!IsValid(Item) || Item == this || Item->IsA<ALCODrawerContainer>())
		{
			continue;
		}

		const ALCOFieldItem* FieldItem = Cast<ALCOFieldItem>(Item);
		if ((!FieldItem && !Item->ActorHasTag(AttachToDrawerTag))
			|| (FieldItem && FieldItem->IsPickedUp())
			|| !DrawerBounds.IsInsideOrOn(Item->GetActorLocation()))
		{
			continue;
		}

		USceneComponent* ItemRoot = Item->GetRootComponent();
		if (!ItemRoot)
		{
			continue;
		}

		// 다른 서랍의 원래 바운드 안에 붙어 있는 아이템은 현재 서랍으로 옮기지 않는다.
		const UPrimitiveComponent* AttachedMesh = Cast<UPrimitiveComponent>(ItemRoot->GetAttachParent());
		const ALCODrawerContainer* AttachedDrawer = AttachedMesh ? Cast<ALCODrawerContainer>(AttachedMesh->GetOwner()) : nullptr;
		if (AttachedDrawer && AttachedDrawer != this && AttachedMesh->GetFName() == AttachedDrawer->DrawerMeshComponentName)
		{
			const FBox AttachedBounds = AttachedMesh->CalcBounds(AttachedMesh->GetComponentTransform()).GetBox();
			if (AttachedBounds.IsInsideOrOn(Item->GetActorLocation()))
			{
				continue;
			}
		}

		TInlineComponentArray<UPrimitiveComponent*> ItemComponents;
		Item->GetComponents(ItemComponents);
		for (UPrimitiveComponent* Component : ItemComponents)
		{
			if (Component->IsSimulatingPhysics())
			{
				Component->SetSimulatePhysics(false);
			}
		}

		// 레벨에 Static으로 배치한 아이템도 움직이는 서랍을 따라갈 수 있어야 한다.
		ItemRoot->SetMobility(EComponentMobility::Movable);
		Item->AttachToComponent(DrawerMesh, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void ALCODrawerContainer::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	bHandlingContents = IsContentsComponent(SourceComponent);

	// 서랍이 닫혀 있으면 물건은 IsInteractionLocked에서 막히지만, 직접 호출되는 경우 대비
	if (bHandlingContents && !bDrawerOpen)
	{
		bHandlingContents = false;
		return;
	}

	Super::HandleInteraction_Implementation(SourceComponent, Interactor);

	bHandlingContents = false;
}

void ALCODrawerContainer::HandleUnlockedInteraction(AActor* Interactor)
{
	if (bHandlingContents)
	{
		// 창고 UI 열기 (OnContainerOpened)
		Super::HandleUnlockedInteraction(Interactor);
		return;
	}

	if (bDrawerOpen)
	{
		if (bCanClose)
		{
			CloseDrawer();
		}
	}
	else
	{
		OpenDrawer();

		// 잠겨 있는 등으로 열리지 않았으면 무시
		if (bDrawerOpen)
		{
			HandleDrawerOpenedByInteractor(Interactor);
		}
	}
}

void ALCODrawerContainer::HandleDrawerOpenedByInteractor(AActor* Interactor)
{
	if (SuspicionOnOpen > 0.f && IsValid(Interactor))
	{
		if (USuspicionComponent* Suspicion = Interactor->FindComponentByClass<USuspicionComponent>())
		{
			Suspicion->AddSuspicion(SuspicionOnOpen);
			UE_LOG(LogTemp, Log, TEXT("[LCODrawerContainer] %s: Suspicion +%.1f (now %.1f)"), *GetName(), SuspicionOnOpen, Suspicion->GetSuspicion());
		}
	}

	OnDrawerOpenedDelegate.Broadcast(this, Interactor);
}

bool ALCODrawerContainer::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	// 창고 UI 사용 중
	if (Super::IsInteractionLocked_Implementation(SourceComponent, Interactor))
	{
		return true;
	}

	if (IsContentsComponent(SourceComponent))
	{
		return !bDrawerOpen;
	}

	return bDrawerOpen && !bCanClose;
}

FText ALCODrawerContainer::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (IsContentsComponent(SourceComponent))
	{
		return ContentsPrompt;
	}

	if (IsLocked())
	{
		return Super::GetInteractionPrompt_Implementation(SourceComponent, Interactor);
	}

	return bDrawerOpen ? DrawerClosePrompt : DrawerOpenPrompt;
}

FLCOActorSaveState ALCODrawerContainer::SaveActorState_Implementation() const
{
	FLCOActorSaveState State = Super::SaveActorState_Implementation();
	State.bIsOpen = bDrawerOpen;
	return State;
}

void ALCODrawerContainer::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 부모는 bIsOpen을 창고 UI 상태로 보고 항상 닫힘으로 복원 → 서랍 상태는 먼저 꺼내 둠
	bDrawerOpen = State.bIsOpen;

	Super::LoadActorState_Implementation(State);

	UE_LOG(LogTemp, Log, TEXT("[LCODrawerContainer] %s LoadActorState (DrawerOpen: %d)"), *GetName(), bDrawerOpen);
	OnDrawerInitialized(bDrawerOpen);
}

void ALCODrawerContainer::OpenDrawer()
{
	if (bDrawerOpen || IsLocked())
	{
		return;
	}

	bDrawerOpen = true;

	UE_LOG(LogTemp, Log, TEXT("[LCODrawerContainer] %s OpenDrawer"), *GetName());
	OnDrawerOpened();
}

void ALCODrawerContainer::CloseDrawer()
{
	// 창고 UI 사용 중에는 닫지 않음
	if (!bDrawerOpen || IsOpen())
	{
		return;
	}

	bDrawerOpen = false;

	UE_LOG(LogTemp, Log, TEXT("[LCODrawerContainer] %s CloseDrawer"), *GetName());
	OnDrawerClosed();
}

bool ALCODrawerContainer::IsContentsComponent(const ULCOInteractComponent* Component) const
{
	return Component && !ContentsInputID.IsNone() && Component->GetInputID() == ContentsInputID;
}
