#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LCOAmbiencePrioritySubsystem.generated.h"

class AAmbientSound;
class ALCOAmbiencePriorityZone;
class UAudioComponent;

struct FLCOAmbienceSoundState
{
	TWeakObjectPtr<UAudioComponent> Audio;
	float TargetVolume = 1.f;
	float RestoreSeconds = 2.5f;
	bool bWasPlaying = false;
	bool bMayHaveStoppedAtZero = false;
};

// World-owned weak references keep streaming levels and separate PIE worlds isolated.
UCLASS()
class LASTCHECKOUT_API ULCOAmbiencePrioritySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	void SetZoneActive(ALCOAmbiencePriorityZone* Zone, bool bActive, bool bImmediate = false);

private:
	void Reconcile(bool bImmediate, float ExitFadeSeconds = -1.f);

	TSet<TWeakObjectPtr<ALCOAmbiencePriorityZone>> ActiveZones;
	TMap<TWeakObjectPtr<AAmbientSound>, FLCOAmbienceSoundState> Sounds;
	float RefreshElapsed = 0.f;
};
