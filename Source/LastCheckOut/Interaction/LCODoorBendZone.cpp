#include "Interaction/LCODoorBendZone.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Interaction/LCOOpenableBase.h"
#include "NPC/LCOCaretaker.h"

ALCODoorBendZone::ALCODoorBendZone()
{
	PrimaryActorTick.bCanEverTick = false;

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	SetRootComponent(Zone);
	Zone->SetBoxExtent(FVector(150.f, 150.f, 100.f));
	Zone->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
}

void ALCODoorBendZone::BeginPlay()
{
	Super::BeginPlay();

	Zone->OnComponentBeginOverlap.AddDynamic(this, &ALCODoorBendZone::OnZoneBeginOverlap);
}

void ALCODoorBendZone::OnZoneBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 관리인만 대상으로 한다. 캡슐과 메시가 각각 겹침을 보내므로 캡슐만 센다.
	ALCOCaretaker* Caretaker = Cast<ALCOCaretaker>(OtherActor);
	if (!Caretaker || OtherComp != Caretaker->GetCapsuleComponent())
	{
		return;
	}

	// 연결된 문이 없으면 가장 가까운 문을 찾는다.
	ALCOOpenableBase* Door = LinkedDoor;
	if (!Door)
	{
		float BestDistSq = FMath::Square(DoorSearchRadius);
		for (TActorIterator<ALCOOpenableBase> It(GetWorld()); It; ++It)
		{
			const float DistSq = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (DistSq <= BestDistSq)
			{
				BestDistSq = DistSq;
				Door = *It;
			}
		}
	}

	// 닫혀 있는 문이면 멈춰서 찬다. 열려 있으면 KickOpenDoor가 무시한다.
	Caretaker->KickOpenDoor(Door);
}
