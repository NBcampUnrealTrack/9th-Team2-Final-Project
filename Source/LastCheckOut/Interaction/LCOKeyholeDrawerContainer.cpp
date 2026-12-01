#include "Interaction/LCOKeyholeDrawerContainer.h"
#include "Components/StaticMeshComponent.h"

ALCOKeyholeDrawerContainer::ALCOKeyholeDrawerContainer()
{
	KeyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KeyMesh"));
	KeyMesh->SetupAttachment(RootComponent);
	KeyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KeyMesh->SetCanEverAffectNavigation(false);
	KeyMesh->SetHiddenInGame(true);
}

void ALCOKeyholeDrawerContainer::BeginPlay()
{
	// 서랍이 닫힌 위치일 때 서랍 메시에 붙여야 열쇠가 서랍과 같이 움직임 (부모 BeginPlay에서 서랍 위치가 바뀜)
	TInlineComponentArray<UPrimitiveComponent*> Components(this);
	for (UPrimitiveComponent* Component : Components)
	{
		if (Component != KeyMesh && Component->GetFName() == DrawerMeshComponentName)
		{
			KeyMesh->AttachToComponent(Component, FAttachmentTransformRules::KeepWorldTransform);
			break;
		}
	}

	Super::BeginPlay();

	UpdateKeyVisibility();
}

void ALCOKeyholeDrawerContainer::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	const bool bWasLocked = IsLocked();

	Super::HandleInteraction_Implementation(SourceComponent, Interactor);

	// 상호작용으로 잠금이 풀렸다 = 열쇠로 열었다 (퍼즐 / 이벤트의 Unlock()은 여기를 거치지 않음)
	if (bWasLocked && !IsLocked())
	{
		bKeyInserted = true;
		UpdateKeyVisibility();
		OnKeyInserted(Interactor);
	}
}

void ALCOKeyholeDrawerContainer::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 맵 상태 복원은 모든 BeginPlay 이후 → 지금 값이 레벨 / 가구에서 지정한 시작 잠금 상태
	const bool bConfiguredKeyLocked = IsLocked() && !RequiredItemID.IsNone();

	Super::LoadActorState_Implementation(State);

	if (bConfiguredKeyLocked && !IsLocked())
	{
		bKeyInserted = true;
	}

	UpdateKeyVisibility();
}

void ALCOKeyholeDrawerContainer::UpdateKeyVisibility()
{
	KeyMesh->SetHiddenInGame(!bKeyInserted);
}
