#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LCOVentSound.generated.h"

class ALCOInspectSpot;
class ATriggerBox;
class UAudioComponent;
class ULevel;
class ULCOInteractComponent;

UCLASS(NotBlueprintable)
class ALCOVentSound : public AActor
{
	GENERATED_BODY()

public:
	ALCOVentSound();
	void ConfigureAudio(ALCOInspectSpot* InspectSpot, ATriggerBox& AudioZone);

protected:
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void HandleVentInspected(ULCOInteractComponent* Source, AActor* Interactor);

	void RestoreVolume();

	TWeakObjectPtr<ULCOInteractComponent> Inspection;

	UPROPERTY()
	TObjectPtr<UAudioComponent> Audio;

	FTimerHandle BoostTimer;
};

UCLASS()
class ULCOVentSoundSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& World) override;

private:
	void HandleLevelAdded(ULevel* Level, UWorld* World);
	void HandleLevelRemoved(ULevel* Level, UWorld* World);

	TWeakObjectPtr<ALCOVentSound> VentSound;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;
	bool bWorldStarted = false;
};
