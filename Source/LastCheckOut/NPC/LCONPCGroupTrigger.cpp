#include "NPC/LCONPCGroupTrigger.h"
#include "NPC/LCONPCDebug.h"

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

#if WITH_EDITOR
EDataValidationResult ALCONPCGroupTrigger::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (Targets.IsEmpty())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Targets가 비어 있어 아무 일도 하지 않습니다."), *GetName())));
		return EDataValidationResult::Invalid;
	}

	int32 EmptySlots = 0;
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		const AActor* Target = Targets[Index];
		if (!Target)
		{
			++EmptySlots;
			continue;
		}

		if (Action != ELCONPCGroupAction::SwitchRoutine)
		{
			continue;
		}

		// SwitchRoutine은 이름이 맞는 세트를 가진 NPC에만 통한다. 안 맞으면 실행 중에 경고만 남고 조용히 넘어간다.
		const ALCONPCBase* NPC = Cast<ALCONPCBase>(Target);
		if (!NPC)
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Targets[%d] %s는 NPC가 아니라서 루틴 교체가 무시됩니다."), *GetName(), Index, *Target->GetName())));
		}
		else if (!NPC->HasRoutineSet(RoutineSetName))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Targets[%d] %s의 RoutineSets에 '%s' 세트가 없습니다."), *GetName(), Index, *Target->GetName(), *RoutineSetName.ToString())));
			Result = EDataValidationResult::Invalid;
		}
	}

	if (EmptySlots > 0)
	{
		Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Targets에 비어 있는 칸이 %d개 있습니다. (실행 시 건너뜁니다)"), *GetName(), EmptySlots)));
	}

	if (Action == ELCONPCGroupAction::SwitchRoutine && RoutineSetName.IsNone())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Action이 SwitchRoutine인데 RoutineSetName이 비어 있습니다."), *GetName())));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif

void ALCONPCGroupTrigger::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ALCONPCGroupTrigger::HandleBeginOverlap);
}

void ALCONPCGroupTrigger::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
#if !UE_BUILD_SHIPPING
	if (bDebugLog && GEngine && LCONPCDebug::IsTextEnabled())
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow,
			FString::Printf(TEXT("[NPCGroupTrigger %s] overlap: %s"), *GetName(), *GetNameSafe(OtherActor)));
	}
#endif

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

FLCOActorSaveState ALCONPCGroupTrigger::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bTriggered;
	return State;
}

void ALCONPCGroupTrigger::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!State.bIsEnabled)
	{
		bTriggered = true;

		// Log Test
		UE_LOG(LogTemp, Log, TEXT("[NPCGroupTrigger] %s: Restored as triggered"), *GetName());
	}
}

void ALCONPCGroupTrigger::Execute()
{
	const bool bStart = (Action == ELCONPCGroupAction::StartRoutine);
	const bool bSwitch = (Action == ELCONPCGroupAction::SwitchRoutine);

#if !UE_BUILD_SHIPPING
	if (bDebugLog && GEngine && LCONPCDebug::IsTextEnabled())
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green,
			FString::Printf(TEXT("[NPCGroupTrigger %s] %s -> %d targets"), *GetName(),
				bSwitch ? TEXT("SwitchRoutine") : (bStart ? TEXT("Start") : TEXT("Despawn")), Targets.Num()));
	}
#endif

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

	#if !UE_BUILD_SHIPPING
	if (bDebugLog && GEngine && LCONPCDebug::IsTextEnabled())
		{
			const ALCONPCBase* AsNPC = Cast<ALCONPCBase>(Target);
			GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Cyan,
				FString::Printf(TEXT("  - %s | NPC캐스트:%s | 숨김:%s | 위치:%s | 루틴켜짐:%s"),
					*Target->GetName(), AsNPC ? TEXT("성공") : TEXT("실패(소품)"),
					Target->IsHidden() ? TEXT("예") : TEXT("아니오"),
					*Target->GetActorLocation().ToCompactString(),
					AsNPC ? (AsNPC->IsRoutineEnabled() ? TEXT("예") : TEXT("아니오")) : TEXT("-")));
		}
#endif
	}
}
