#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LCOMainMenuBellboyPeekSubsystem.generated.h"

class ULightComponent;
class UMaterialInterface;

UCLASS()
class LASTCHECKOUT_API ULCOMainMenuBellboyPeekSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	void SetupBellboyPeek();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> OriginalLampFunction;

	TWeakObjectPtr<AActor> BellboyPeekActor;
	TWeakObjectPtr<ULightComponent> PeekLamp;
	FVector BellboyRevealLocation = FVector::ZeroVector;
	FVector BellboyRetractOffset = FVector::ZeroVector;
	float NextBindingAttempt = 0.f;
	float OriginalLampIntensity = 0.f;
	float BellboyPeekStartTime = -1.f;
	float PeekOutSeconds = 0.09f;
	float PeekHoldSeconds = 0.12f;
	float PeekInSeconds = 0.09f;
	bool bLampWasDimmed = false;
	bool bPeekedThisBurst = false;
};
