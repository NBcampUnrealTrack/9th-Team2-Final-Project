#pragma once

#include "CoreMinimal.h"

class AActor;
class UAudioComponent;
class USoundBase;
class USoundConcurrency;

namespace LCOAudio
{
	LASTCHECKOUT_API void PlayGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
		float VolumeMultiplier = 1.f, float PitchMultiplier = 1.f, float StartTime = 0.f,
		USoundConcurrency* ConcurrencySettings = nullptr, AActor* OwningActor = nullptr);

	LASTCHECKOUT_API UAudioComponent* SpawnGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
		float VolumeMultiplier = 1.f, float PitchMultiplier = 1.f, float StartTime = 0.f,
		USoundConcurrency* ConcurrencySettings = nullptr, bool bPersistAcrossLevelTransition = false, bool bAutoDestroy = true);

	LASTCHECKOUT_API UAudioComponent* CreateGameplaySound2D(const UObject* WorldContextObject, USoundBase* Sound,
		float VolumeMultiplier = 1.f, float PitchMultiplier = 1.f, float StartTime = 0.f,
		USoundConcurrency* ConcurrencySettings = nullptr, bool bPersistAcrossLevelTransition = false, bool bAutoDestroy = true);
}
