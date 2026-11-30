#include "NPC/LCONPCGroupTrigger.h"

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "NPC/LCONPCBase.h"

ALCONPCGroupTrigger::ALCONPCGroupTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->SetBoxExtent(FVector(200.f, 200.f, 150.f));
	TriggerBox->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	TriggerBox->SetGenerateOverlapEvents(true);
}

void ALCONPCGroupTrigger::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ALCONPCGroupTrigger::HandleBeginOverlap);
}

void ALCONPCGroupTrigger::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bDebugLog && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow,
			FString::Printf(TEXT("[NPCGroupTrigger %s] overlap: %s"), *GetName(), *GetNameSafe(OtherActor)));
	}

	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn || !Pawn->IsPlayerControlled())
	{
		return;
	}

	if (bOnce && bTriggered)
	{
		return;
	}
	bTriggered = true;

	Execute();
}

void ALCONPCGroupTrigger::Execute()
{
	const bool bStart = (Action == ELCONPCGroupAction::StartRoutine);
	const bool bSwitch = (Action == ELCONPCGroupAction::SwitchRoutine);

	if (bDebugLog && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green,
			FString::Printf(TEXT("[NPCGroupTrigger %s] %s -> %d targets"), *GetName(),
				bSwitch ? TEXT("SwitchRoutine") : (bStart ? TEXT("Start") : TEXT("Despawn")), Targets.Num()));
	}

	for (AActor* Target : Targets)
	{
		if (!Target)
		{
			continue;
		}

		if (bSwitch)
		{
			// 루틴 교체는 NPC에만 의미가 있다. 숨기거나 보이게 하지 않는다.
			if (ALCONPCBase* NPC = Cast<ALCONPCBase>(Target))
			{
				NPC->SwitchRoutineSet(RoutineSetName);
			}
		}
		else if (ALCONPCBase* NPC = Cast<ALCONPCBase>(Target))
		{
			if (bStart)
			{
				NPC->ActivateNPC();
			}
			else
			{
				NPC->DeactivateNPC();
			}
		}
		else
		{
			Target->SetActorHiddenInGame(!bStart);
			Target->SetActorEnableCollision(bStart);
		}

		if (bDebugLog && GEngine)
		{
			const ALCONPCBase* AsNPC = Cast<ALCONPCBase>(Target);
			GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Cyan,
				FString::Printf(TEXT("  - %s | NPC캐스트:%s | 숨김:%s | 위치:%s | 루틴켜짐:%s"),
					*Target->GetName(), AsNPC ? TEXT("성공") : TEXT("실패(소품)"),
					Target->IsHidden() ? TEXT("예") : TEXT("아니오"),
					*Target->GetActorLocation().ToCompactString(),
					AsNPC ? (AsNPC->IsRoutineEnabled() ? TEXT("예") : TEXT("아니오")) : TEXT("-")));
		}
	}
}
