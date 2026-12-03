#include "Game/LCOScareSoundVolume.h"
#include "LastCheckOut.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Interaction/LCOInteractComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/LCOPlayerCharacter.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

ALCOScareSoundVolume::ALCOScareSoundVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Orange;                 // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);
}

void ALCOScareSoundVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	TriggerBox->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);

	// 조건 액터가 있으면 상호작용할 때까지 꺼둠 (세이브에서 이미 켜졌으면 LoadActorState에서 켜짐)
	if (!bArmed && !bHasTriggered)
	{
		bool bHasRequired = false;
		for (AActor* Actor : RequiredInteractedActors)
		{
			bHasRequired |= IsValid(Actor);
		}

		if (bHasRequired)
		{
			BindRequiredActors(true);
		}
		else
		{
			bArmed = true;
		}
	}

	// 배치 실수 확인용
	if (!ScareSound)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOScareSoundVolume] %s: ScareSound is empty"), *GetName());
	}
}

void ALCOScareSoundVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SoundTimer);
	BindRequiredActors(false);
	StopScareSound();
	Super::EndPlay(EndPlayReason);
}

void ALCOScareSoundVolume::BindRequiredActors(bool bBind)
{
	for (AActor* Actor : RequiredInteractedActors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		TArray<ULCOInteractComponent*> InteractComponents;
		Actor->GetComponents(InteractComponents);
		for (ULCOInteractComponent* InteractComponent : InteractComponents)
		{
			if (bBind)
			{
				InteractComponent->OnInteracted.AddUniqueDynamic(this, &ThisClass::HandleRequiredInteracted);
			}
			else
			{
				InteractComponent->OnInteracted.RemoveDynamic(this, &ThisClass::HandleRequiredInteracted);
			}
		}
	}
}

void ALCOScareSoundVolume::HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor)
{
	if (bArmed || !Cast<ALCOPlayerCharacter>(Interactor))
	{
		return;
	}

	bArmed = true;
	BindRequiredActors(false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareSoundVolume] %s: Armed"), *GetName());
}

void ALCOScareSoundVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bTriggerOnExit && Cast<ALCOPlayerCharacter>(OtherActor))
	{
		TryTrigger();
	}
}

void ALCOScareSoundVolume::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (bTriggerOnExit && Cast<ALCOPlayerCharacter>(OtherActor))
	{
		TryTrigger();
	}
}

void ALCOScareSoundVolume::TryTrigger()
{
	if (bHasTriggered)
	{
		return;
	}

	if (!bArmed)
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOScareSoundVolume] %s: Not armed (interact with required actor first)"), *GetName());
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOScareSoundVolume] %s: Condition not met"), *GetName());
		return;
	}

	bHasTriggered = true;

	if (StartDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(SoundTimer, this, &ThisClass::PlayScareSound, StartDelay, false);
	}
	else
	{
		PlayScareSound();
	}
}

void ALCOScareSoundVolume::PlayScareSound()
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareSoundVolume] %s: Play %s"), *GetName(), *GetNameSafe(ScareSound));

	if (ScareSound)
	{
		const FVector SoundLocation = IsValid(SoundSourceActor) ? SoundSourceActor->GetActorLocation() : GetActorLocation();
		ActiveAudio = UGameplayStatics::SpawnSoundAtLocation(this, ScareSound, SoundLocation, FRotator::ZeroRotator, VolumeMultiplier);

		if (CutOffTime > 0.f)
		{
			GetWorldTimerManager().SetTimer(SoundTimer, this, &ThisClass::StopScareSound, CutOffTime, false);
		}
	}

	OnScareSoundPlayed();
}

void ALCOScareSoundVolume::StopScareSound()
{
	if (UAudioComponent* Audio = ActiveAudio.Get())
	{
		Audio->Stop();
	}
	ActiveAudio.Reset();
}

FLCOActorSaveState ALCOScareSoundVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	State.bIsOpen = bArmed;
	return State;
}

void ALCOScareSoundVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bHasTriggered = !State.bIsEnabled;

	if (State.bIsOpen && !bArmed)
	{
		bArmed = true;
		BindRequiredActors(false);
	}
}
