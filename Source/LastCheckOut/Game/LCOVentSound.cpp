#include "Game/LCOVentSound.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Interaction/LCOInteractComponent.h"
#include "Engine/TriggerBox.h"
#include "Interaction/LCOInspectSpot.h"
#include "Player/LCOPlayerCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName VentTag(TEXT("B1.Vent.Whisper"));
	const FName VentInspectTag(TEXT("B1.Vent.Inspect"));
	const FName VentAudioZoneTag(TEXT("B1.Vent.AudioZone"));
	constexpr float QuietVolume = 0.05f;
	constexpr float BoostSeconds = 10.f;
	constexpr float MaxFalloffDistance = 50.f;
	constexpr float InspectionVolumeMultiplier = 1.4f;
}

ALCOVentSound::ALCOVentSound()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Audio = CreateDefaultSubobject<UAudioComponent>(TEXT("VentAudio"));
	Audio->SetupAttachment(GetRootComponent());
	Audio->SetAutoActivate(false);
	static ConstructorHelpers::FObjectFinder<USoundWave> VentLoop(
		TEXT("/Game/Audio/SFX/Scare/SFX_B1_VentScream.SFX_B1_VentScream"));
	Audio->SetSound(VentLoop.Object);
	Audio->SetVolumeMultiplier(QuietVolume);
	Audio->bOverrideAttenuation = true;
	Audio->AttenuationOverrides.bAttenuate = true;
	Audio->AttenuationOverrides.bSpatialize = false;
	Audio->AttenuationOverrides.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
	Audio->AttenuationOverrides.AttenuationShape = EAttenuationShape::Box;
	Audio->SetLowPassFilterEnabled(true);
	Audio->SetLowPassFilterFrequency(2600.f);
}

void ALCOVentSound::ConfigureAudio(ALCOInspectSpot* InspectSpot, ATriggerBox& AudioZone)
{
	if (IsValid(InspectSpot))
	{
		if (ULCOInteractComponent* Component = InspectSpot->FindComponentByClass<ULCOInteractComponent>())
		{
			Inspection = Component;
			Component->OnInteracted.AddUniqueDynamic(this, &ThisClass::HandleVentInspected);
		}
	}
	UBoxComponent* Box = Cast<UBoxComponent>(AudioZone.GetCollisionComponent());
	if (!Box)
	{
		return;
	}

	// Use the placed box as the outer audible area, with the falloff inside its walls.
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AttachToComponent(Box, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	const FVector Extent = Box->GetScaledBoxExtent().GetAbs();
	const float Falloff = FMath::Min(MaxFalloffDistance, static_cast<float>(Extent.GetMin()) * 0.5f);
	FSoundAttenuationSettings Attenuation = Audio->AttenuationOverrides;
	Attenuation.AttenuationShapeExtents = Extent - FVector(Falloff);
	Attenuation.FalloffDistance = Falloff;
	Audio->SetAttenuationOverrides(Attenuation);

	// The looping wave stays active through inaudible sections and while outside the box.
	Audio->Play();
}

void ALCOVentSound::HandleVentInspected(ULCOInteractComponent*, AActor* Interactor)
{
	if (!Cast<ALCOPlayerCharacter>(Interactor) || !Audio->Sound)
	{
		return;
	}

	Audio->SetVolumeMultiplier(QuietVolume * InspectionVolumeMultiplier);
	GetWorldTimerManager().SetTimer(BoostTimer, this, &ThisClass::RestoreVolume, BoostSeconds, false);
}

void ALCOVentSound::RestoreVolume()
{
	Audio->SetVolumeMultiplier(QuietVolume);
}

void ALCOVentSound::EndPlay(EEndPlayReason::Type Reason)
{
	if (ULCOInteractComponent* Component = Inspection.Get())
	{
		Component->OnInteracted.RemoveDynamic(this, &ThisClass::HandleVentInspected);
	}
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Audio->Stop();
	Super::EndPlay(Reason);
}

bool ULCOVentSoundSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->GetNetMode() != NM_DedicatedServer
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE)
		&& Super::ShouldCreateSubsystem(Outer);
}

void ULCOVentSoundSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &ThisClass::HandleLevelRemoved);
}

void ULCOVentSoundSubsystem::Deinitialize()
{
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	Super::Deinitialize();
}

void ULCOVentSoundSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	bWorldStarted = true;
	for (ULevel* Level : World.GetLevels())
	{
		HandleLevelAdded(Level, &World);
	}
}

void ULCOVentSoundSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (!bWorldStarted || World != GetWorld() || !Level || VentSound.IsValid())
	{
		return;
	}
	AActor* Vent = nullptr;
	ALCOInspectSpot* InspectSpot = nullptr;
	ATriggerBox* AudioZone = nullptr;
	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}
		if (Actor->ActorHasTag(VentTag))
		{
			Vent = Actor;
		}
		else if (Actor->ActorHasTag(VentInspectTag))
		{
			InspectSpot = Cast<ALCOInspectSpot>(Actor);
		}
		else if (Actor->ActorHasTag(VentAudioZoneTag))
		{
			AudioZone = Cast<ATriggerBox>(Actor);
		}
		if (Vent && InspectSpot && AudioZone)
		{
			break;
		}
	}
	if (!Vent || !AudioZone)
	{
		return;
	}

	FActorSpawnParameters Spawn;
	Spawn.Owner = Vent;
	Spawn.OverrideLevel = Level;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALCOVentSound* Sound = World->SpawnActor<ALCOVentSound>(AudioZone->GetActorLocation(), AudioZone->GetActorRotation(), Spawn))
	{
		VentSound = Sound;
		Sound->ConfigureAudio(InspectSpot, *AudioZone);
	}
}

void ULCOVentSoundSubsystem::HandleLevelRemoved(ULevel* Level, UWorld* World)
{
	ALCOVentSound* Sound = VentSound.Get();
	if (World == GetWorld() && Level && Sound && Sound->GetLevel() == Level)
	{
		Sound->Destroy();
		VentSound.Reset();
	}
}
