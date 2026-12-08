#include "Interaction/LCODrawerContainer.h"
#include "Interaction/LCOInteractComponent.h"
#include "AI/SuspicionComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Item/LCOFieldItem.h"
#include "UObject/ConstructorHelpers.h"

ALCODrawerContainer::ALCODrawerContainer()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultHollowHitboxMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultHollowHitboxMesh.Succeeded())
	{
		HollowHitboxMesh = DefaultHollowHitboxMesh.Object;
	}

	DrawerOpenPrompt = NSLOCTEXT("LCOInteraction", "DrawerOpenPrompt", "서랍 열기");
	DrawerClosePrompt = NSLOCTEXT("LCOInteraction", "DrawerClosePrompt", "서랍 닫기");
	ContentsPrompt = NSLOCTEXT("LCOInteraction", "DrawerContentsPrompt", "살펴보기");
}

void ALCODrawerContainer::BeginPlay()
{
	// 쿡된 레벨에서는 OnConstruction이 실행되지 않아 판정 박스가 없을 수 있다.
	const UPrimitiveComponent* DrawerMesh = FindDrawerMesh();
	const TInlineComponentArray<ULCOInteractComponent*> ExistingHitboxes(this);
	const TCHAR* PartNames[] = { TEXT("HollowFloor"), TEXT("HollowWallMinX"), TEXT("HollowWallMaxX"), TEXT("HollowWallMinY"), TEXT("HollowWallMaxY") };
	for (const TCHAR* PartName : PartNames)
	{
		const bool bHasPart = ExistingHitboxes.ContainsByPredicate([DrawerMesh, PartName](const ULCOInteractComponent* Component)
		{
			return IsValid(Component) && Component->IsRegistered() && Component->GetStaticMesh()
				&& Component->GetAttachParent() == DrawerMesh && Component->GetFName().GetPlainNameString() == PartName;
		});
		if (!bHasPart)
		{
			BuildHollowCollision();
			break;
		}
	}

	// 차단 박스가 없으면 (이 기능 추가 전에 저장된 레벨 등) 다시 만듦
	if (bUseHollowCollision && !FindContentsBlocker())
	{
		BuildHollowCollision();
	}

	// Super에서도 BP BeginPlay / OnInitialized가 실행되므로 닫힌 위치에서 먼저 붙인다.
	AttachFieldItemsToDrawer();

	Super::BeginPlay();

	OnDrawerInitialized(bDrawerOpen);
	RefreshContentsBlocker();
}

void ALCODrawerContainer::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	BuildHollowCollision();
}

UPrimitiveComponent* ALCODrawerContainer::FindDrawerMesh() const
{
	TInlineComponentArray<UPrimitiveComponent*> DrawerComponents(this);
	for (UPrimitiveComponent* Component : DrawerComponents)
	{
		if (Component && Component->GetFName() == DrawerMeshComponentName)
		{
			return Component;
		}
	}

	return nullptr;
}

void ALCODrawerContainer::BuildHollowCollision()
{
	UStaticMeshComponent* DrawerMesh = Cast<UStaticMeshComponent>(FindDrawerMesh());
	if (!DrawerMesh)
	{
		return;
	}

	// 서랍 메시 충돌 기본값 (BP 설정). OnConstruction이 여러 번 불려도 꺼 둔 값이 아니라 원래 값을 기준으로 함
	const UPrimitiveComponent* Archetype = Cast<UPrimitiveComponent>(DrawerMesh->GetArchetype());
	const ECollisionEnabled::Type OriginalCollision = Archetype ? Archetype->GetCollisionEnabled() : ECollisionEnabled::QueryAndPhysics;

	if (!bUseHollowCollision || OriginalCollision == ECollisionEnabled::NoCollision)
	{
		DrawerMesh->SetCollisionEnabled(OriginalCollision);
		return;
	}

	const UStaticMesh* Mesh = DrawerMesh->GetStaticMesh();
	UStaticMesh* CubeMesh = HollowHitboxMesh.Get();
	if (!Mesh || !CubeMesh)
	{
		DrawerMesh->SetCollisionEnabled(OriginalCollision);
		return;
	}

	// 메시 로컬 크기 (판정 박스는 서랍 메시에 붙으므로 메시 Scale은 그대로 따라감)
	const FBox Bounds = Mesh->GetBoundingBox();
	const FVector Min = Bounds.Min;
	const FVector Max = Bounds.Max;
	const FVector Size = Bounds.GetSize();
	const FVector Center = Bounds.GetCenter();
	// 두께는 월드 cm 기준 → 메시 로컬 값으로 환산 (부모 액터 Scale이 1.3이면 로컬 1.5가 월드 1.95가 되어
	// 바닥 판정 박스가 서랍 바닥에 놓인 얇은 아이템(봉투 등)을 덮어 조준이 판정 박스에 막히던 문제)
	const FVector WorldScale = DrawerMesh->GetComponentTransform().GetScale3D().GetAbs().ComponentMax(FVector(KINDA_SMALL_NUMBER));
	// FVector 성분은 double이므로 두께도 double로 맞춰 비교
	const double WallX = FMath::Min(static_cast<double>(HollowWallThickness) / WorldScale.X, Size.X * 0.5);
	const double WallY = FMath::Min(static_cast<double>(HollowWallThickness) / WorldScale.Y, Size.Y * 0.5);
	const double Floor = FMath::Min(static_cast<double>(HollowFloorThickness) / WorldScale.Z, Size.Z);

	struct FHollowPart
	{
		const TCHAR* Name;
		FVector Center;
		FVector Size;
	};

	const FHollowPart Parts[] =
	{
		{ TEXT("HollowFloor"), FVector(Center.X, Center.Y, Min.Z + Floor * 0.5f), FVector(Size.X, Size.Y, Floor) },
		{ TEXT("HollowWallMinX"), FVector(Min.X + WallX * 0.5f, Center.Y, Center.Z), FVector(WallX, Size.Y, Size.Z) },
		{ TEXT("HollowWallMaxX"), FVector(Max.X - WallX * 0.5f, Center.Y, Center.Z), FVector(WallX, Size.Y, Size.Z) },
		{ TEXT("HollowWallMinY"), FVector(Center.X, Min.Y + WallY * 0.5f, Center.Z), FVector(Size.X, WallY, Size.Z) },
		{ TEXT("HollowWallMaxY"), FVector(Center.X, Max.Y - WallY * 0.5f, Center.Z), FVector(Size.X, WallY, Size.Z) },
	};

	// 기본 Cube 메시는 한 변 100cm, 피벗이 가운데
	const FVector CubeSize = CubeMesh->GetBoundingBox().GetSize();
	if (CubeSize.X <= KINDA_SMALL_NUMBER || CubeSize.Y <= KINDA_SMALL_NUMBER || CubeSize.Z <= KINDA_SMALL_NUMBER)
	{
		DrawerMesh->SetCollisionEnabled(OriginalCollision);
		return;
	}

	const TInlineComponentArray<ULCOInteractComponent*> ExistingHitboxes(this);
	for (const FHollowPart& Part : Parts)
	{
		ULCOInteractComponent* Hitbox = nullptr;
		for (ULCOInteractComponent* ExistingHitbox : ExistingHitboxes)
		{
			if (IsValid(ExistingHitbox) && ExistingHitbox->GetAttachParent() == DrawerMesh
				&& ExistingHitbox->GetFName().GetPlainNameString() == Part.Name)
			{
				Hitbox = ExistingHitbox;
				break;
			}
		}

		// 생성 방식을 UserConstructionScript로 두면 OnConstruction을 다시 돌 때 엔진이 이전 박스를 지운다
		if (!Hitbox)
		{
			Hitbox = NewObject<ULCOInteractComponent>(this, MakeUniqueObjectName(this, ULCOInteractComponent::StaticClass(), FName(Part.Name)), RF_Transient | RF_TextExportTransient);
		}
		if (!Hitbox)
		{
			DrawerMesh->SetCollisionEnabled(OriginalCollision);
			return;
		}
		Hitbox->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Hitbox->SetHitboxOnly(true);
		Hitbox->SetStaticMesh(CubeMesh);
		Hitbox->SetMobility(DrawerMesh->Mobility);
		if (!Hitbox->IsRegistered())
		{
			Hitbox->SetupAttachment(DrawerMesh);
		}
		Hitbox->SetRelativeLocation(Part.Center);
		Hitbox->SetRelativeScale3D(Part.Size / CubeSize);

		// 서랍 메시와 같은 충돌 설정 (Visibility 라인트레이스, End 바닥 붙이기에 쓰이는 WorldStatic 포함)
		Hitbox->SetCollisionProfileName(DrawerMesh->GetCollisionProfileName());
		Hitbox->SetCollisionObjectType(DrawerMesh->GetCollisionObjectType());
		Hitbox->SetCollisionResponseToChannels(DrawerMesh->GetCollisionResponseToChannels());
		Hitbox->SetCollisionEnabled(OriginalCollision);

		// 판정 전용이라 보이지 않음 (게임 중 숨김은 LCOInteract BeginPlay에서도 처리)
		Hitbox->SetVisibility(false);
		Hitbox->SetHiddenInGame(true);
		Hitbox->SetCastShadow(false);
		Hitbox->SetCanEverAffectNavigation(false);

		if (!Hitbox->IsRegistered())
		{
			Hitbox->RegisterComponent();
		}
		if (!Hitbox->IsRegistered())
		{
			DrawerMesh->SetCollisionEnabled(OriginalCollision);
			return;
		}
	}

	// 내부 차단 박스: 바닥 / 벽 판정 박스 안쪽 공간을 꽉 채움 (앞에서는 앞판 판정 박스가 먼저 맞으므로 서랍 열기 / 닫기는 그대로)
	// 상호작용 컴포넌트가 아니라서 조준이 여기 맞으면 아무것도 선택되지 않음
	UBoxComponent* Blocker = FindContentsBlocker();
	if (!Blocker)
	{
		Blocker = NewObject<UBoxComponent>(this, MakeUniqueObjectName(this, UBoxComponent::StaticClass(), TEXT("HollowBlocker")), RF_Transient | RF_TextExportTransient);
	}
	if (Blocker)
	{
		Blocker->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Blocker->SetMobility(DrawerMesh->Mobility);
		if (!Blocker->IsRegistered())
		{
			Blocker->SetupAttachment(DrawerMesh);
		}
		Blocker->SetRelativeLocation(FVector(Center.X, Center.Y, Min.Z + Floor + (Size.Z - Floor) * 0.5));
		Blocker->SetBoxExtent(FVector(FMath::Max(Size.X * 0.5 - WallX, 0.1), FMath::Max(Size.Y * 0.5 - WallY, 0.1), FMath::Max((Size.Z - Floor) * 0.5, 0.1)), false);
		Blocker->SetCollisionObjectType(ECC_WorldDynamic);
		Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
		Blocker->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Blocker->SetGenerateOverlapEvents(false);
		Blocker->SetHiddenInGame(true);
		Blocker->SetCanEverAffectNavigation(false);
		if (!Blocker->IsRegistered())
		{
			Blocker->RegisterComponent();
		}
		RefreshContentsBlocker();
	}

	// 꽉 찬 서랍 메시 충돌은 끔 (외곽선 / 상호작용 대상 역할은 그대로)
	DrawerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UBoxComponent* ALCODrawerContainer::FindContentsBlocker() const
{
	const UPrimitiveComponent* DrawerMesh = FindDrawerMesh();
	const TInlineComponentArray<UBoxComponent*> Boxes(this);
	for (UBoxComponent* Box : Boxes)
	{
		if (IsValid(Box) && DrawerMesh && Box->GetAttachParent() == DrawerMesh && Box->GetFName().GetPlainNameString() == TEXT("HollowBlocker"))
		{
			return Box;
		}
	}
	return nullptr;
}

void ALCODrawerContainer::RefreshContentsBlocker()
{
	UBoxComponent* Blocker = FindContentsBlocker();
	if (!Blocker)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const bool bBlock = bUseHollowCollision && !bDrawerOpen && World && World->IsGameWorld();
	Blocker->SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ALCODrawerContainer::AttachFieldItemsToDrawer()
{
	UPrimitiveComponent* DrawerMesh = FindDrawerMesh();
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
	RefreshContentsBlocker();
}

void ALCODrawerContainer::OpenDrawer()
{
	if (bDrawerOpen || IsLocked())
	{
		return;
	}

	bDrawerOpen = true;
	RefreshContentsBlocker();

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
	RefreshContentsBlocker();

	UE_LOG(LogTemp, Log, TEXT("[LCODrawerContainer] %s CloseDrawer"), *GetName());
	OnDrawerClosed();
}

bool ALCODrawerContainer::IsContentsComponent(const ULCOInteractComponent* Component) const
{
	return Component && !ContentsInputID.IsNone() && Component->GetInputID() == ContentsInputID;
}
