#include "Game/LCOAmbiencePriorityZone.h"

#include "Game/LCOAmbiencePrioritySubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

ALCOAmbiencePriorityZone::ALCOAmbiencePriorityZone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	ZoneBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBox"));
	SetRootComponent(ZoneBox);
	ZoneBox->SetBoxExtent(FVector(300.f, 300.f, 200.f));
	ZoneBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ZoneBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ZoneBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ZoneBox->SetGenerateOverlapEvents(true);
	ZoneBox->SetCanEverAffectNavigation(false);
	ZoneBox->SetHiddenInGame(true);
}

void ALCOAmbiencePriorityZone::BeginPlay()
{
	Super::BeginPlay();
	ZoneBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleBeginOverlap);
	ZoneBox->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::HandleEndOverlap);
	ZoneBox->UpdateOverlaps();
	bReady = true;
	RefreshPlayerOverlap(true);
}

void ALCOAmbiencePriorityZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bReady = false;
	ZoneBox->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
	ZoneBox->OnComponentEndOverlap.RemoveDynamic(this, &ThisClass::HandleEndOverlap);
	if (ULCOAmbiencePrioritySubsystem* Ambience = GetWorld()->GetSubsystem<ULCOAmbiencePrioritySubsystem>())
	{
		Ambience->SetZoneActive(this, false);
	}
	bPlayerInside = false;
	Super::EndPlay(EndPlayReason);
}

void ALCOAmbiencePriorityZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Also handles possession changes, pawn destruction and teleport/load overlap refreshes.
	RefreshPlayerOverlap();
}

void ALCOAmbiencePriorityZone::RefreshPlayerOverlap(bool bImmediate)
{
	if (!bReady) return;
	const APlayerController* LocalPC = UGameplayStatics::GetPlayerController(this, 0);
	const APawn* LocalPawn = LocalPC && LocalPC->IsLocalController() ? LocalPC->GetPawn() : nullptr;
	bool bInside = false;
	if (IsValid(LocalPawn))
	{
		const FVector LocalPosition = ZoneBox->GetComponentTransform().InverseTransformPosition(LocalPawn->GetActorLocation());
		const FVector Extent = ZoneBox->GetUnscaledBoxExtent();
		// The position fallback works even before the first physics overlap update after loading.
		bInside = ZoneBox->IsOverlappingActor(LocalPawn) || FBox(-Extent, Extent).IsInsideOrOn(LocalPosition);
	}
	if (bInside == bPlayerInside) return;
	bPlayerInside = bInside;
	if (ULCOAmbiencePrioritySubsystem* Ambience = GetWorld()->GetSubsystem<ULCOAmbiencePrioritySubsystem>())
	{
		Ambience->SetZoneActive(this, bPlayerInside, bImmediate);
	}
}

void ALCOAmbiencePriorityZone::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	RefreshPlayerOverlap();
}

void ALCOAmbiencePriorityZone::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	// Recheck the whole pawn so one component leaving cannot release another component's overlap.
	RefreshPlayerOverlap();
}
