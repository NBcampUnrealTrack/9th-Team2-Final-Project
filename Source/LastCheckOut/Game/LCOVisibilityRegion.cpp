#include "Game/LCOVisibilityRegion.h"
#include "Game/LCOVisibilityRegionSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

#if WITH_EDITOR
#include "DrawDebugHelpers.h"
#endif

ALCOVisibilityRegion::ALCOVisibilityRegion()
{
#if WITH_EDITOR
	PrimaryActorTick.bCanEverTick = true;
#else
	PrimaryActorTick.bCanEverTick = false;
#endif
	RegionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("RegionBox"));
	SetRootComponent(RegionBox);
	RegionBox->SetBoxExtent(FVector(500.f, 500.f, 200.f));
	RegionBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RegionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	RegionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	RegionBox->SetGenerateOverlapEvents(true);
	RegionBox->SetHiddenInGame(true);
	RegionBox->SetCanEverAffectNavigation(false);
}

void ALCOVisibilityRegion::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(false);
	if (ULCOVisibilityRegionSubsystem* Regions = GetWorld()->GetSubsystem<ULCOVisibilityRegionSubsystem>())
	{
		Regions->RegisterRegion(this);
	}
}

void ALCOVisibilityRegion::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULCOVisibilityRegionSubsystem* Regions = GetWorld()->GetSubsystem<ULCOVisibilityRegionSubsystem>())
	{
		Regions->UnregisterRegion(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ALCOVisibilityRegion::IsLocationInside(const FVector& Location) const
{
	if (!RegionBox) return false;
	const FVector Local = RegionBox->GetComponentQuat().UnrotateVector(Location - RegionBox->GetComponentLocation());
	const FVector Extent = RegionBox->GetScaledBoxExtent();
	return FBox(-Extent, Extent).IsInsideOrOn(Local);
}

bool ALCOVisibilityRegion::ContainsComponentBounds(const FBoxSphereBounds& Bounds) const
{
	if (!RegionBox) return false;
	const FVector Extent = RegionBox->GetScaledBoxExtent() + FVector(FMath::Max(0.f, BoundsOverflowAllowance));
	const FBox AllowedBox(-Extent, Extent);
	for (int32 CornerIndex = 0; CornerIndex < 8; ++CornerIndex)
	{
		const FVector Corner = Bounds.Origin + Bounds.BoxExtent * FVector(
			(CornerIndex & 1) ? 1.0 : -1.0,
			(CornerIndex & 2) ? 1.0 : -1.0,
			(CornerIndex & 4) ? 1.0 : -1.0);
		const FVector Local = RegionBox->GetComponentQuat().UnrotateVector(Corner - RegionBox->GetComponentLocation());
		if (!AllowedBox.IsInsideOrOn(Local)) return false;
	}
	return true;
}

bool ALCOVisibilityRegion::OverlapsPlayer(const APawn* Pawn) const
{
	// 위치 검사는 텔레포트 / 로드 직후 overlap 갱신 전과 overlap을 만들지 않는 Pawn도 보완한다.
	return IsValid(Pawn) && RegionBox
		&& (RegionBox->IsOverlappingActor(Pawn) || IsLocationInside(Pawn->GetActorLocation()));
}

#if WITH_EDITOR
void ALCOVisibilityRegion::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!GetWorld() || GetWorld()->IsGameWorld() || !IsSelected()) return;
	for (const ALCOVisibilityRegion* Neighbor : VisibleNeighbors)
	{
		if (IsValid(Neighbor) && Neighbor != this)
		{
			DrawDebugDirectionalArrow(GetWorld(), GetActorLocation(), Neighbor->GetActorLocation(),
				35.f, FColor::Cyan, false, 0.f, 0, 2.f);
		}
	}
}
#endif
