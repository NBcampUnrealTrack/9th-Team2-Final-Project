#include "Game/LCOAmbiencePrioritySubsystem.h"

#include "Game/LCOAmbiencePriorityZone.h"
#include "Components/AudioComponent.h"
#include "Sound/AmbientSound.h"
#include "Engine/World.h"

namespace
{
	struct FDesiredAmbience
	{
		float Volume = 1.f;
		float FadeOut = 2.f;
		float FadeIn = 2.5f;
		int32 Priority = MIN_int32;
		int32 ZoneCount = 0;
	};
}

bool ULCOAmbiencePrioritySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

TStatId ULCOAmbiencePrioritySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULCOAmbiencePrioritySubsystem, STATGROUP_Tickables);
}

void ULCOAmbiencePrioritySubsystem::SetZoneActive(ALCOAmbiencePriorityZone* Zone, bool bActive, bool bImmediate)
{
	if (!Zone) return;
	if (bActive) ActiveZones.Add(Zone);
	else ActiveZones.Remove(Zone);
	Reconcile(bImmediate, bActive ? -1.f : FMath::Max(0.f, Zone->FadeInSeconds));
}

void ULCOAmbiencePrioritySubsystem::Tick(float DeltaTime)
{
	RefreshElapsed += DeltaTime;
	if (RefreshElapsed < 0.1f) return;
	RefreshElapsed = 0.f;
	// Retry late actor/audio availability without restarting an existing fade each tick.
	Reconcile(false);
}

void ULCOAmbiencePrioritySubsystem::Reconcile(bool bImmediate, float ExitFadeSeconds)
{
	TMap<TWeakObjectPtr<AAmbientSound>, FDesiredAmbience> Desired;
	for (auto It = ActiveZones.CreateIterator(); It; ++It)
	{
		const ALCOAmbiencePriorityZone* Zone = It->Get();
		if (!IsValid(Zone))
		{
			It.RemoveCurrent();
			continue;
		}
		TSet<AAmbientSound*> SeenSounds;
		for (AAmbientSound* Sound : Zone->SuppressedSounds)
		{
			if (!IsValid(Sound) || Sound->GetWorld() != GetWorld() || SeenSounds.Contains(Sound)) continue;
			SeenSounds.Add(Sound);
			FDesiredAmbience& Request = Desired.FindOrAdd(Sound);
			const float Volume = FMath::Clamp(Zone->SuppressedVolume, 0.f, 1.f);
			if (Request.ZoneCount == 0 || Volume < Request.Volume
				|| (Volume == Request.Volume && (Zone->Priority > Request.Priority
					|| (Zone->Priority == Request.Priority && Zone->FadeOutSeconds < Request.FadeOut))))
			{
				Request.Volume = Volume;
				Request.Priority = Zone->Priority;
				Request.FadeOut = FMath::Max(0.f, Zone->FadeOutSeconds);
				Request.FadeIn = FMath::Max(0.f, Zone->FadeInSeconds);
			}
			++Request.ZoneCount;
		}
	}
	for (const auto& Pair : Desired) Sounds.FindOrAdd(Pair.Key);
	for (auto It = Sounds.CreateIterator(); It; ++It)
	{
		AAmbientSound* Sound = It.Key().Get();
		UAudioComponent* Audio = IsValid(Sound) ? Sound->GetAudioComponent() : nullptr;
		if (!IsValid(Sound))
		{
			It.RemoveCurrent();
			continue;
		}
		const FDesiredAmbience* Request = Desired.Find(It.Key());
		if (!IsValid(Audio))
		{
			if (!Request) It.RemoveCurrent();
			continue;
		}
		FLCOAmbienceSoundState& State = It.Value();
		const float Target = Request ? Request->Volume : 1.f;
		const bool bNewAudio = State.Audio.Get() != Audio;
		const bool bPlaying = Audio->IsPlaying();
		const bool bTargetChanged = !FMath::IsNearlyEqual(State.TargetVolume, Target);
		float Duration = Target < State.TargetVolume && Request ? Request->FadeOut
			: (ExitFadeSeconds >= 0.f ? ExitFadeSeconds : (Request ? Request->FadeIn : State.RestoreSeconds));
		if (bImmediate || (bPlaying && !State.bWasPlaying && !bTargetChanged)) Duration = 0.f;
		if (bNewAudio) State.bMayHaveStoppedAtZero = false;
		if (Target > 0.f && State.bMayHaveStoppedAtZero && !bPlaying)
		{
			// AdjustVolume(..., 0) can stop a non-virtualized sound. Restart quietly before restoring.
			Audio->FadeIn(0.f, UE_KINDA_SMALL_NUMBER);
			Audio->AdjustVolume(Duration, Target);
			State.bMayHaveStoppedAtZero = false;
		}
		else if (bNewAudio || bTargetChanged || (bPlaying && !State.bWasPlaying))
		{
			Audio->AdjustVolume(Duration, Target);
			if (Target == 0.f && bPlaying) State.bMayHaveStoppedAtZero = true;
		}
		State.Audio = Audio;
		State.TargetVolume = Target;
		State.bWasPlaying = Audio->IsPlaying();
		if (Request) State.RestoreSeconds = Request->FadeIn;
		else It.RemoveCurrent();
	}
}

void ULCOAmbiencePrioritySubsystem::Deinitialize()
{
	ActiveZones.Empty();
	// Actor EndPlay releases live requests; do not restart audio during world teardown.
	Sounds.Empty();
	Super::Deinitialize();
}
