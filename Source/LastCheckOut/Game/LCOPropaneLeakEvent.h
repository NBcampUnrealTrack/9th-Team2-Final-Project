#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/Actor.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "Save/LCOSaveableActor.h"
#include "LCOPropaneLeakEvent.generated.h"

class ALCOOpenableBase;
class ALCOPowerOutageEvent;
class APlayerController;
class SBackgroundBlur;
class SBorder;
class SWidget;
class STextBlock;
class UAudioComponent;
class UBoxComponent;
class ULCOInteractComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;

UCLASS()
class ULCOPropaneCameraSway : public UCameraModifier
{
	GENERATED_BODY()

public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	void RemoveFromCamera();
	float Strength = 0.f;

private:
	float Elapsed = 0.f;
};

UCLASS()
class LASTCHECKOUT_API ALCOPropaneLeakEvent : public AActor, public ILCOInteractionReceiver, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOPropaneLeakEvent();
	void BeginTrap(float ApproachSoundSeconds);
	void EnableLegacyTrigger();
	bool HasOutageStarted() const;
	bool IsSolved() const { return Phase == EPhase::Solved; }
	void ForEachAvailableTool(TFunctionRef<void(AActor&, ULCOInteractComponent&)> Visit) const;
	bool CanAssistToolPickup(const ULCOInteractComponent& Component) const;
	virtual void Tick(float DeltaSeconds) override;
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* Source, AActor* Interactor) override;
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* Source, AActor* Interactor) const override;
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EPhase : uint8 { Idle, Arrival, Countdown, Failed, Solved };
	struct FTool
	{
		FName ID;
		TWeakObjectPtr<AActor> Prop;
		TWeakObjectPtr<ULCOInteractComponent> Hitbox;
		FTransform ShelfTransform = FTransform::Identity;
		bool bPickedUp = false;
		bool bOnFloor = false;
		bool bInitiallyHidden = false;
		bool bInitiallyColliding = true;
	};

	ULCOInteractComponent* CreateHitbox(AActor* Target, FName Name);
	void SetHitboxEnabled(ULCOInteractComponent* Hitbox, bool bEnabled);
	void CloseEntrance();
	void CloseEntranceWithSound();
	void StartCountdown();
	void StartCountdownMusic();
	void StopCountdownMusic(float FadeSeconds = 0.f);
	void StartFloorMist();
	void UpdateFloorMist();
	void StopFloorMist();
	void SetValveClosed(bool bPlaySound);
	bool PlaceUsedToolOnFloor(const FTool& Tool, AActor& Prop) const;
	void RefreshTools();
	void SetShelfAvailable(bool bAvailable);
	void ShowTimer();
	void ClearOverlay();
	void UpdateCameraSway(float Strength);
	void ClearCameraSway();
	void Fail();
	void ReleaseDeathInput();
	void ConfigureEntranceCheckpoint();
	void RefreshOutageGate();
	void SetLeakEffectsEnabled(bool bEnabled);

	UFUNCTION()
	void HandleEntranceOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Gas Leak", meta = (ClampMin = "5.0", Units = "s"))
	float CountdownSeconds = 60.f;

	UPROPERTY()
	TObjectPtr<USoundBase> ValveTurnSound;

	UPROPERTY()
	TObjectPtr<USoundBase> EntranceCloseSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Gas Leak")
	TObjectPtr<USoundBase> CountdownMusic;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Gas Leak")
	TObjectPtr<UNiagaraSystem> FloorMistEffect;

	UPROPERTY()
	TObjectPtr<UBoxComponent> EntranceCheckpoint;

	EPhase Phase = EPhase::Idle;
	TArray<FTool> Tools;
	TArray<TWeakObjectPtr<ALCOOpenableBase>> EntranceDoors;
	TMap<TWeakObjectPtr<ULCOInteractComponent>, TEnumAsByte<ECollisionEnabled::Type>> ShelfHitboxes;
	TWeakObjectPtr<ULCOInteractComponent> ValveHitbox;
	TWeakObjectPtr<ALCOPowerOutageEvent> PowerOutage;
	bool bLegacyTriggerRequested = false;
	TWeakObjectPtr<AActor> ValveEffects;
	TWeakObjectPtr<AActor> LeakAudio;
	TWeakObjectPtr<APlayerController> LockedController;
	TWeakObjectPtr<ULCOPropaneCameraSway> CameraSway;
	TWeakObjectPtr<UAudioComponent> CountdownMusicAudio;
	struct FFloorMistPatch
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		FVector FloorLocation = FVector::ZeroVector;
		float ArrivalSeconds = 0.f;
		bool bUpperLayer = false;
	};
	TArray<FFloorMistPatch> FloorMistPatches;
	FTimerHandle DoorTimer, CountdownStartTimer;
	FVector EntranceDirection = FVector::ZeroVector;
	bool bCheckpointCaptured = false;
	FName HeldToolID = NAME_None;
	float TimeRemaining = 0.f;

	TSharedPtr<SWidget> Overlay;
	TSharedPtr<STextBlock> TimerText;
	TSharedPtr<SBackgroundBlur> Blur;
	TSharedPtr<SBorder> Blackout;
};
