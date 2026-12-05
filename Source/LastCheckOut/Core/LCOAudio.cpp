#include "Core/LCOAudio.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"

void LCOAudio::PlayGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
	float VolumeMultiplier, float PitchMultiplier, float StartTime, USoundConcurrency* ConcurrencySettings, AActor* OwningActor)
{
	UGameplayStatics::PlaySound2D(WorldContextObject, Sound, VolumeMultiplier, PitchMultiplier, StartTime,
		ConcurrencySettings, OwningActor, /*bIsUISound*/ false);
}

UAudioComponent* LCOAudio::SpawnGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
	float VolumeMultiplier, float PitchMultiplier, float StartTime, USoundConcurrency* ConcurrencySettings,
	bool bPersistAcrossLevelTransition, bool bAutoDestroy)
{
	UAudioComponent* Audio = CreateGameplaySound2D(WorldContextObject, Sound, VolumeMultiplier, PitchMultiplier,
		StartTime, ConcurrencySettings, bPersistAcrossLevelTransition, bAutoDestroy);
	// Set the gameplay flag before Play copies it into the active sound.
	if (Audio) Audio->Play(StartTime);
	return Audio;
}

UAudioComponent* LCOAudio::CreateGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
	float VolumeMultiplier, float PitchMultiplier, float StartTime, USoundConcurrency* ConcurrencySettings,
	bool bPersistAcrossLevelTransition, bool bAutoDestroy)
{
	UAudioComponent* Audio = UGameplayStatics::CreateSound2D(WorldContextObject, Sound, VolumeMultiplier, PitchMultiplier,
		StartTime, ConcurrencySettings, bPersistAcrossLevelTransition, bAutoDestroy);
	if (Audio) Audio->bIsUISound = false;
	return Audio;
}
