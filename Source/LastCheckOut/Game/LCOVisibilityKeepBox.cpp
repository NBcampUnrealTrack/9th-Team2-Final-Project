#include "Game/LCOVisibilityKeepBox.h"
#include "Game/LCOVisibilityRegionSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

ALCOVisibilityKeepBox::ALCOVisibilityKeepBox()
{
	PrimaryActorTick.bCanEverTick = false;
	KeepBox = CreateDefaultSubobject<UBoxComponent>(TEXT("KeepBox"));
	SetRootComponent(KeepBox);
	KeepBox->SetBoxExtent(FVector(100.f));
	KeepBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KeepBox->SetGenerateOverlapEvents(false);
	KeepBox->SetHiddenInGame(true);
	KeepBox->SetCanEverAffectNavigation(false);
}

void ALCOVisibilityKeepBox::BeginPlay()
{
	Super::BeginPlay();
	if (ULCOVisibilityRegionSubsystem* Regions = GetWorld()->GetSubsystem<ULCOVisibilityRegionSubsystem>())
	{
		Regions->RegisterKeepBox(this);
	}
}

void ALCOVisibilityKeepBox::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULCOVisibilityRegionSubsystem* Regions = GetWorld()->GetSubsystem<ULCOVisibilityRegionSubsystem>())
	{
		Regions->UnregisterKeepBox(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ALCOVisibilityKeepBox::IsLocationInside(const FVector& Location) const
{
	if (!KeepBox) return false;
	const FVector Local = KeepBox->GetComponentQuat().UnrotateVector(Location - KeepBox->GetComponentLocation());
	const FVector Extent = KeepBox->GetScaledBoxExtent();
	return FBox(-Extent, Extent).IsInsideOrOn(Local);
}
