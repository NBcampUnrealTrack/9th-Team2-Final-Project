#include "Game/LCOPropaneLeakEvent.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Game/LCOGameMode.h"
#include "Game/LCOPassingFigureScare.h"
#include "Game/LCOPowerOutageEvent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOOpenableBase.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Player/LCOPlayerController.h"
#include "Save/LCOSaveManager.h"
#include "Sound/AmbientSound.h"
#include "Sound/SoundBase.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FName HammerTag(TEXT("B1.Propane.Hammer"));
	const FName PipeWrenchTag(TEXT("B1.Propane.PipeWrench"));
	const FName SpannerTag(TEXT("B1.Propane.Spanner"));
	const FName RemainingTimeKey(TEXT("RemainingMilliseconds"));
	const FName EntranceCheckpointKey(TEXT("EntranceCheckpoint"));
	const FName ScriptedDoorCloseTag(TEXT("B1.Propane.ScriptedClose"));
	const FName MistSpawnRate(TEXT("User.MistSpawnRate"));
	constexpr float DoorCloseSeconds = 2.02f;
	constexpr float DistressSeconds = 9.f;
	constexpr float FadeSeconds = 4.5f;
	constexpr float DeathScreenMinimumSeconds = 1.1f;
	constexpr float CountdownMusicVolume = 0.36f;
	constexpr float MildBlurIntervalSeconds = 20.f;
	constexpr float MildBlurDurationSeconds = 1.6f;

	UGameViewportClient* FindViewport(const UWorld* World)
	{
		return World && World->GetGameInstance() ? World->GetGameInstance()->GetGameViewportClient() : nullptr;
	}
}

bool ULCOPropaneCameraSway::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Elapsed += DeltaTime;
	const float Breath = FMath::Sin(Elapsed * 7.4f);
	const float Tremor = FMath::Sin(Elapsed * 17.3f);
	const FRotator Sway(
		(Breath * 3.8f + Tremor * 1.1f) * Strength,
		FMath::Sin(Elapsed * 5.9f + 0.8f) * 3.5f * Strength,
		(FMath::Sin(Elapsed * 6.8f + 2.1f) * 5.4f + Tremor * 0.8f) * Strength);
	InOutPOV.Location += InOutPOV.Rotation.RotateVector(FVector(0.f, Breath * 4.f, Tremor * 1.5f) * Strength);
	InOutPOV.Rotation += Sway;
	return false;
}

void ULCOPropaneCameraSway::RemoveFromCamera()
{
	if (CameraOwner)
	{
		CameraOwner->RemoveCameraModifier(this);
	}
}

ALCOPropaneLeakEvent::ALCOPropaneLeakEvent()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	EntranceCheckpoint = CreateDefaultSubobject<UBoxComponent>(TEXT("EntranceCheckpoint"));
	EntranceCheckpoint->SetupAttachment(RootComponent);
	EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EntranceCheckpoint->SetCollisionResponseToAllChannels(ECR_Ignore);
	EntranceCheckpoint->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	EntranceCheckpoint->SetGenerateOverlapEvents(true);
	EntranceCheckpoint->SetHiddenInGame(true);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<USoundBase> TurnSound(
		TEXT("/Game/Audio/SFX/Clock/SFX_Clock_HandTurn.SFX_Clock_HandTurn"));
	ValveTurnSound = TurnSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> CloseSound(
		TEXT("/Game/Audio/SFX/Door/SFX_Metal_Door_Close.SFX_Metal_Door_Close"));
	EntranceCloseSound = CloseSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> Music(
		TEXT("/Game/Audio/BGM/BGM_B1_PropaneCountdown.BGM_B1_PropaneCountdown"));
	CountdownMusic = Music.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Mist(
		TEXT("/Game/FX/NS_B1_PropaneFloorMist.NS_B1_PropaneFloorMist"));
	FloorMistEffect = Mist.Object;
}

void ALCOPropaneLeakEvent::BeginPlay()
{
	Super::BeginPlay();

	for (AActor* Actor : GetLevel()->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		if (ALCOPowerOutageEvent* Outage = Cast<ALCOPowerOutageEvent>(Actor))
		{
			PowerOutage = Outage;
		}
		if (Actor->ActorHasTag(TEXT("B1.Propane.Valve")))
		{
			ValveHitbox = CreateHitbox(Actor, TEXT("ValveHitbox"));
		}
		else if (Actor->ActorHasTag(TEXT("B1.Propane.Door")))
		{
			if (ALCOOpenableBase* Door = Cast<ALCOOpenableBase>(Actor))
			{
				EntranceDoors.Add(Door);
			}
		}
		else if (Actor->ActorHasTag(TEXT("B1.Propane.FX")))
		{
			ValveEffects = Actor;
		}
		else if (Actor->ActorHasTag(TEXT("B1.Propane.Audio")))
		{
			LeakAudio = Actor;
		}
		else if (Actor->ActorHasTag(TEXT("B1.Propane.ShelfInspection")))
		{
			TInlineComponentArray<ULCOInteractComponent*> Boxes(Actor);
			for (ULCOInteractComponent* Box : Boxes)
			{
				ShelfHitboxes.Add(Box, ECollisionEnabled::NoCollision);
			}
		}

		for (const FName ToolTag : {HammerTag, PipeWrenchTag, SpannerTag})
		{
			if (Actor->ActorHasTag(ToolTag))
			{
				const FName BoxName(*FString::Printf(TEXT("ToolHitbox%d"), Tools.Num()));
				FTool& Tool = Tools.AddDefaulted_GetRef();
				Tool.ID = ToolTag;
				Tool.Prop = Actor;
				Tool.ShelfTransform = Actor->GetActorTransform();
				Tool.Hitbox = CreateHitbox(Actor, BoxName);
				Tool.bInitiallyHidden = Actor->IsHidden();
				Tool.bInitiallyColliding = Actor->GetActorEnableCollision();
			}
		}
	}
	ConfigureEntranceCheckpoint();
	if (ALCOPowerOutageEvent* Outage = PowerOutage.Get())
	{
		Outage->OnOutageStateChanged.AddUObject(this, &ThisClass::RefreshOutageGate);
	}
	RefreshOutageGate();
}

bool ALCOPropaneLeakEvent::HasOutageStarted() const
{
	const ALCOPowerOutageEvent* Outage = PowerOutage.Get();
	return Outage && Outage->HasOutageStarted();
}

void ALCOPropaneLeakEvent::RefreshOutageGate()
{
	const bool bOutageStarted = HasOutageStarted();
	SetLeakEffectsEnabled(bOutageStarted && Phase != EPhase::Solved);

	if (ALCOPassingFigureScare* Scare = Cast<ALCOPassingFigureScare>(GetOwner()))
	{
		Scare->SetPropaneInspectionAvailable(bOutageStarted && Phase == EPhase::Idle);
	}
	if (Phase == EPhase::Idle)
	{
		SetHitboxEnabled(ValveHitbox.Get(), bOutageStarted && bLegacyTriggerRequested);
	}
}

void ALCOPropaneLeakEvent::SetLeakEffectsEnabled(bool bEnabled)
{
	if (AActor* Effects = ValveEffects.Get())
	{
		Effects->SetActorHiddenInGame(!bEnabled);
		if (UNiagaraComponent* Jet = Effects->FindComponentByClass<UNiagaraComponent>())
		{
			if (bEnabled && !Jet->IsActive())
			{
				Jet->Activate();
			}
			else if (!bEnabled)
			{
				Jet->DeactivateImmediate();
			}
		}
	}
	if (AAmbientSound* Hiss = Cast<AAmbientSound>(LeakAudio.Get()))
	{
		UAudioComponent* Audio = Hiss->GetAudioComponent();
		if (bEnabled && !Audio->IsPlaying())
		{
			Audio->Play();
		}
		else if (!bEnabled)
		{
			Audio->Stop();
		}
	}
}

void ALCOPropaneLeakEvent::ConfigureEntranceCheckpoint()
{
	if (EntranceDoors.Num() != 2 || !EntranceDoors[0].IsValid() || !EntranceDoors[1].IsValid() || !ValveHitbox.IsValid())
	{
		return;
	}

	const FVector A = EntranceDoors[0]->GetActorLocation();
	const FVector B = EntranceDoors[1]->GetActorLocation();
	const FVector Center = (A + B) * 0.5f;
	EntranceDirection = FVector::CrossProduct((B - A).GetSafeNormal2D(), FVector::UpVector);
	if (EntranceDirection.IsNearlyZero())
	{
		return;
	}
	if (FVector::DotProduct(EntranceDirection, ValveHitbox->GetComponentLocation() - Center) < 0.f)
	{
		EntranceDirection *= -1.f;
	}
	// The inside edge is far enough from both door leaves to resume without spawning in the threshold.
	const FVector TriggerLocation = Center + EntranceDirection * 130.f + FVector(0.f, 0.f, 90.f);
	EntranceCheckpoint->SetWorldLocationAndRotation(TriggerLocation, EntranceDirection.Rotation());
	EntranceCheckpoint->SetBoxExtent(FVector(24.f, FVector::Dist2D(A, B) * 0.5f, 95.f));
	EntranceCheckpoint->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleEntranceOverlap);
	EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void ALCOPropaneLeakEvent::HandleEntranceOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!HasOutageStarted() || bCheckpointCaptured || Phase != EPhase::Idle || !Player || OtherActor != Player
		|| FVector::DotProduct(Player->GetVelocity(), EntranceDirection) <= 0.f
		|| !EntranceDoors.ContainsByPredicate([](const TWeakObjectPtr<ALCOOpenableBase>& Door)
			{ return Door.IsValid() && Door->IsOpen(); }))
	{
		return;
	}

	UGameInstance* Instance = GetGameInstance();
	ULCOSaveManager* Saves = Instance ? Instance->GetSubsystem<ULCOSaveManager>() : nullptr;
	if (Saves)
	{
		// Persist the marker with the pre-trap snapshot so continuing cannot replace that checkpoint.
		bCheckpointCaptured = true;
		bCheckpointCaptured = Saves->SaveCheckpoint();
		if (bCheckpointCaptured)
		{
			EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[PropaneLeak] Could not capture the entrance checkpoint"));
		}
	}
}

ULCOInteractComponent* ALCOPropaneLeakEvent::CreateHitbox(AActor* Target, FName Name)
{
	FVector Origin, Extent;
	Target->GetActorBounds(false, Origin, Extent);
	Extent += FVector(3.f);
	Extent = Extent.ComponentMax(FVector(7.f, 7.f, 8.f));

	ULCOInteractComponent* Box = NewObject<ULCOInteractComponent>(this, Name);
	AddInstanceComponent(Box);
	Box->SetupAttachment(GetRootComponent());
	Box->SetHitboxOnly(true);
	Box->SetHiddenInGame(true);
	Box->SetCastShadow(false);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->SetHighlightActors({Target});
	SetHitboxEnabled(Box, false);
	Box->RegisterComponent();
	Box->SetWorldLocationAndRotation(Origin, FRotator::ZeroRotator);
	Box->SetWorldScale3D(Extent / 50.f);
	return Box;
}

void ALCOPropaneLeakEvent::SetHitboxEnabled(ULCOInteractComponent* Hitbox, bool bEnabled)
{
	if (IsValid(Hitbox))
	{
		Hitbox->SetInteractionEnabled(bEnabled);
		Hitbox->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void ALCOPropaneLeakEvent::BeginTrap(float ApproachSoundSeconds)
{
	if (Phase != EPhase::Idle || !HasOutageStarted())
	{
		return;
	}
	if (!ValveHitbox.IsValid() || EntranceDoors.Num() != 2 || Tools.Num() != 3
		|| !Tools.ContainsByPredicate([](const FTool& Tool) { return Tool.ID == SpannerTag && Tool.Prop.IsValid(); }))
	{
		UE_LOG(LogTemp, Warning, TEXT("[PropaneLeak] Missing valve, two entrance doors, or three tools in %s"), *GetLevel()->GetPathName());
		return;
	}

	if (UGameInstance* Instance = GetGameInstance())
	{
		if (ULCOSaveManager* Saves = Instance->GetSubsystem<ULCOSaveManager>())
		{
			Saves->CaptureEndingCheckpoint();
		}
	}
	Phase = EPhase::Arrival;
	EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetHitboxEnabled(ValveHitbox.Get(), false);
	if (ApproachSoundSeconds <= DoorCloseSeconds)
	{
		CloseEntranceWithSound();
		StartCountdown();
		return;
	}

	GetWorldTimerManager().SetTimer(DoorTimer, this, &ThisClass::CloseEntranceWithSound, DoorCloseSeconds, false);
	GetWorldTimerManager().SetTimer(CountdownStartTimer, this, &ThisClass::StartCountdown, ApproachSoundSeconds, false);
}

void ALCOPropaneLeakEvent::EnableLegacyTrigger()
{
	bLegacyTriggerRequested = true;
	RefreshOutageGate();
}

void ALCOPropaneLeakEvent::CloseEntrance()
{
	for (const TWeakObjectPtr<ALCOOpenableBase>& Entry : EntranceDoors)
	{
		if (ALCOOpenableBase* Door = Entry.Get())
		{
			Door->Tags.AddUnique(ScriptedDoorCloseTag);
			Door->SetRequiredItem(NAME_None, false);
			if (!Door->IsLocked())
			{
				Door->Lock();
			}
			// Changing the initial state does not drive this door Blueprint's hinge timeline.
			Door->Close();
		}
	}
}

void ALCOPropaneLeakEvent::CloseEntranceWithSound()
{
	CloseEntrance();
	if (EntranceCloseSound && EntranceDoors.Num() == 2 && EntranceDoors[0].IsValid() && EntranceDoors[1].IsValid())
	{
		const FVector SoundLocation = (EntranceDoors[0]->GetActorLocation() + EntranceDoors[1]->GetActorLocation()) * 0.5f
			+ FVector(0.f, 0.f, 90.f);
		// A checkpoint can start with both doors already closed, in which case the hinge never fires its sound event.
		UGameplayStatics::PlaySoundAtLocation(this, EntranceCloseSound, SoundLocation, 1.3f);
	}
}

void ALCOPropaneLeakEvent::StartCountdown()
{
	if (Phase != EPhase::Arrival)
	{
		return;
	}

	CloseEntrance();
	Phase = EPhase::Countdown;
	UGameInstance* GI = GetGameInstance();
	if (ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr)
	{
		Story->SetStateFlag(LCOStoryIDs::BasementGasSeen);
	}
	if (TimeRemaining <= 0.f)
	{
		TimeRemaining = CountdownSeconds;
	}
	SetShelfAvailable(false);
	RefreshTools();
	SetHitboxEnabled(ValveHitbox.Get(), true);
	ShowTimer();
	StartCountdownMusic();
	StartFloorMist();
	SetActorTickEnabled(true);
}

void ALCOPropaneLeakEvent::StartFloorMist()
{
	if (!FloorMistEffect || !ValveHitbox.IsValid() || !FloorMistPatches.IsEmpty()
		|| EntranceDoors.Num() != 2 || !EntranceDoors[0].IsValid() || !EntranceDoors[1].IsValid()
		|| EntranceDirection.IsNearlyZero())
	{
		return;
	}

	// Room footprint in centimeters from the doorway midpoint, with a little overlap at the walls.
	constexpr int32 DepthCells = 5;
	constexpr int32 WidthCells = 4;
	constexpr float RoomDepth = 1530.f;
	constexpr float RoomLeft = -450.f;
	constexpr float RoomRight = 850.f;
	constexpr float SpreadSpeed = 48.f;
	constexpr float RiseDelay = 5.f;
	const FVector Entrance = (EntranceDoors[0]->GetActorLocation() + EntranceDoors[1]->GetActorLocation()) * 0.5f;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, EntranceDirection);
	const FVector Valve = ValveHitbox->GetComponentLocation();
	FloorMistPatches.Reserve(1 + 2 * DepthCells * WidthCells);

	auto AddPatch = [this, &Entrance](FVector Position, const FVector& Flow, float ArrivalSeconds, bool bUpperLayer)
	{
		Position.Z = Entrance.Z;
		UNiagaraComponent* Mist = NewObject<UNiagaraComponent>(this);
		AddInstanceComponent(Mist);
		Mist->SetupAttachment(GetRootComponent());
		Mist->SetAutoActivate(false);
		Mist->SetAsset(FloorMistEffect);
		Mist->RegisterComponent();
		Mist->SetWorldLocationAndRotation(Position, Flow.GetSafeNormal2D().Rotation());
		FloorMistPatches.Add({Mist, Position, ArrivalSeconds, bUpperLayer});
	};

	AddPatch(Valve, GetActorLocation() - Valve, 0.f, false);
	for (int32 DepthIndex = 0; DepthIndex < DepthCells; ++DepthIndex)
	{
		const float Depth = RoomDepth * (DepthIndex + 0.5f) / DepthCells;
		for (int32 WidthIndex = 0; WidthIndex < WidthCells; ++WidthIndex)
		{
			const float Side = FMath::Lerp(RoomLeft, RoomRight, (WidthIndex + 0.5f) / WidthCells);
			const FVector Center = Entrance + EntranceDirection * Depth + Across * Side;
			const FVector Flow = Center - Valve;
			const float ArrivalSeconds = Flow.Size2D() / SpreadSpeed;
			AddPatch(Center, Flow, ArrivalSeconds, false);
			AddPatch(Center, Flow, ArrivalSeconds + RiseDelay, true);
		}
	}
	UpdateFloorMist();
}

void ALCOPropaneLeakEvent::UpdateFloorMist()
{
	constexpr float WaistHeightTime = 50.f;
	const float Elapsed = FMath::Max(0.f, CountdownSeconds - TimeRemaining);
	const float Rise = FMath::SmoothStep(0.f, WaistHeightTime, Elapsed);
	for (const FFloorMistPatch& Patch : FloorMistPatches)
	{
		UNiagaraComponent* Mist = Patch.Component.Get();
		if (!Mist || Elapsed < Patch.ArrivalSeconds)
		{
			continue;
		}

		const float Density = FMath::SmoothStep(0.f, 9.f, Elapsed - Patch.ArrivalSeconds);
		// The sprites extend above their centers. Keep the upper centers below the visible waist-height edge.
		const float Height = Patch.bUpperLayer ? FMath::Lerp(18.f, 64.f, Rise) : 12.f;
		const float SpawnRate = Patch.bUpperLayer
			? FMath::Lerp(2.f, 7.f, Density)
			: FMath::Lerp(3.f, 10.f, Density);
		Mist->SetWorldLocation(Patch.FloorLocation + FVector(0.f, 0.f, Height));
		Mist->SetVariableFloat(MistSpawnRate, SpawnRate);
		if (!Mist->IsActive())
		{
			Mist->Activate();
		}
	}
}

void ALCOPropaneLeakEvent::StopFloorMist()
{
	for (const FFloorMistPatch& Patch : FloorMistPatches)
	{
		if (UNiagaraComponent* Mist = Patch.Component.Get())
		{
			Mist->Deactivate();
		}
	}
}

void ALCOPropaneLeakEvent::StartCountdownMusic()
{
	if (!CountdownMusic || CountdownMusicAudio.IsValid() || TimeRemaining <= 0.f)
	{
		return;
	}

	const float Elapsed = FMath::Max(0.f, CountdownSeconds - TimeRemaining);
	const float FadeFraction = FMath::Clamp(TimeRemaining / DistressSeconds, 0.f, 1.f);
	UAudioComponent* Audio = UGameplayStatics::SpawnSound2D(this, CountdownMusic,
		CountdownMusicVolume * FadeFraction, 1.f, Elapsed);
	CountdownMusicAudio = Audio;
	if (Audio && TimeRemaining <= DistressSeconds)
	{
		Audio->FadeOut(TimeRemaining, 0.f);
	}
}

void ALCOPropaneLeakEvent::StopCountdownMusic(float FadeDuration)
{
	if (UAudioComponent* Audio = CountdownMusicAudio.Get())
	{
		if (FadeDuration > 0.f)
		{
			Audio->FadeOut(FadeDuration, 0.f);
		}
		else
		{
			Audio->Stop();
			CountdownMusicAudio.Reset();
		}
	}
}

void ALCOPropaneLeakEvent::ForEachAvailableTool(TFunctionRef<void(AActor&, ULCOInteractComponent&)> Visit) const
{
	if (Phase != EPhase::Countdown || !HeldToolID.IsNone())
	{
		return;
	}

	for (const FTool& Tool : Tools)
	{
		AActor* Prop = Tool.Prop.Get();
		ULCOInteractComponent* Hitbox = Tool.Hitbox.Get();
		if (Prop && !Prop->IsHidden() && Hitbox && Hitbox->IsQueryCollisionEnabled())
		{
			Visit(*Prop, *Hitbox);
		}
	}
}

bool ALCOPropaneLeakEvent::CanAssistToolPickup(const ULCOInteractComponent& Component) const
{
	return Phase == EPhase::Countdown && HeldToolID.IsNone() && Tools.ContainsByPredicate([&Component](const FTool& Tool)
	{
		const AActor* Prop = Tool.Prop.Get();
		return Tool.Hitbox.Get() == &Component && !Tool.bPickedUp && Prop && !Prop->IsHidden();
	});
}

bool ALCOPropaneLeakEvent::PlaceUsedToolOnFloor(const FTool& Tool, AActor& Prop) const
{
	UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Prop.GetRootComponent());
	const ULCOInteractComponent* Valve = ValveHitbox.Get();
	const ALCOOpenableBase* Entrance = EntranceDoors.IsEmpty() ? nullptr : EntranceDoors[0].Get();
	UWorld* World = GetWorld();
	if (!Mesh || !Valve || !Entrance || !World || EntranceDirection.IsNearlyZero())
	{
		return false;
	}

	const bool bSpanner = Tool.ID == SpannerTag;
	const bool bHammer = Tool.ID == HammerTag;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, EntranceDirection);
	const double DistanceFromValve = bSpanner ? 88.0 : (bHammer ? 143.0 : 122.0);
	const double SideOffset = bSpanner ? 3.0 : (bHammer ? 46.0 : 105.0);
	FVector FloorSpot = Valve->GetComponentLocation() - EntranceDirection * DistanceFromValve + Across * SideOffset;
	FloorSpot.Z = Entrance->GetActorLocation().Z;

	FCollisionQueryParams Query(SCENE_QUERY_STAT(PropaneToolFloor), true, this);
	for (const FTool& Entry : Tools)
	{
		if (const AActor* OtherTool = Entry.Prop.Get())
		{
			Query.AddIgnoredActor(OtherTool);
		}
	}
	FHitResult FloorHit;
	if (World->LineTraceSingleByObjectType(FloorHit, FloorSpot + FVector(0.0, 0.0, 30.0),
		FloorSpot - FVector(0.0, 0.0, 85.0), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
		&& FloorHit.ImpactNormal.Z > 0.7)
	{
		FloorSpot.Z = FloorHit.ImpactPoint.Z;
	}

	const double YawOffset = bSpanner ? 15.0 : (bHammer ? -38.0 : 68.0);
	FTransform FloorTransform = Tool.ShelfTransform;
	FQuat Rotation = FQuat(FVector::UpVector, FMath::DegreesToRadians(YawOffset)) * FloorTransform.GetRotation();
	const FName DropTag(*(Tool.ID.ToString() + TEXT(".Drop")));
	for (const AActor* Actor : GetLevel()->Actors)
	{
		if (const ATargetPoint* Marker = Cast<ATargetPoint>(Actor); IsValid(Marker) && Marker->ActorHasTag(DropTag))
		{
			FloorSpot = Marker->GetActorLocation();
			Rotation = Marker->GetActorQuat();
			break;
		}
	}
	FloorTransform.SetRotation(Rotation);
	FloorTransform.SetLocation(FloorSpot);
	const FBoxSphereBounds Bounds = Mesh->CalcBounds(FloorTransform);
	// Center offset pivots at the landing point and lift the bottom of the mesh to the floor.
	FloorTransform.AddToTranslation(FloorSpot - Bounds.Origin + FVector(0.0, 0.0, Bounds.BoxExtent.Z + 0.4));

	Mesh->SetMobility(EComponentMobility::Movable);
	return Prop.SetActorTransform(FloorTransform, false, nullptr, ETeleportType::TeleportPhysics);
}

void ALCOPropaneLeakEvent::RefreshTools()
{
	for (FTool& Tool : Tools)
	{
		SetHitboxEnabled(Tool.Hitbox.Get(), Phase == EPhase::Countdown && !Tool.bPickedUp);
		if (AActor* Prop = Tool.Prop.Get())
		{
			const bool bUsed = Tool.bPickedUp && Tool.ID != HeldToolID;
			if (bUsed && !Tool.bOnFloor)
			{
				Tool.bOnFloor = PlaceUsedToolOnFloor(Tool, *Prop);
			}
			else if (!bUsed && Tool.bOnFloor)
			{
				Prop->SetActorTransform(Tool.ShelfTransform, false, nullptr, ETeleportType::TeleportPhysics);
				Tool.bOnFloor = false;
			}
			Prop->SetActorHiddenInGame(Tool.bInitiallyHidden || (Tool.bPickedUp && !Tool.bOnFloor));
			Prop->SetActorEnableCollision(!Tool.bPickedUp && Tool.bInitiallyColliding);
		}
	}
}

void ALCOPropaneLeakEvent::SetShelfAvailable(bool bAvailable)
{
	for (auto& Entry : ShelfHitboxes)
	{
		if (ULCOInteractComponent* Box = Entry.Key.Get())
		{
			if (bAvailable)
			{
				Box->SetCollisionEnabled(Entry.Value.GetValue());
			}
			else
			{
				Entry.Value = Box->GetCollisionEnabled();
				Box->SetFocused(false);
				Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
	}
}

void ALCOPropaneLeakEvent::HandleInteraction_Implementation(ULCOInteractComponent* Source, AActor* Interactor)
{
	if (!Source || !Interactor || Interactor != UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		return;
	}

	if (Source == ValveHitbox.Get() && Phase == EPhase::Idle)
	{
		BeginTrap(0.f);
		return;
	}
	if (Phase != EPhase::Countdown)
	{
		return;
	}

	if (Source != ValveHitbox.Get())
	{
		if (FTool* Tool = Tools.FindByPredicate([Source](const FTool& Entry)
			{ return Entry.Hitbox.Get() == Source && !Entry.bPickedUp; }))
		{
			if (!HeldToolID.IsNone())
			{
				ULCOMonologueSubsystem::ShowMonologueImmediate(this,
					NSLOCTEXT("LCOPropaneLeak", "OneToolAtATime", "공구는 한 번에 하나만 들 수 있다."), 2.f);
				return;
			}
			Tool->bPickedUp = true;
			HeldToolID = Tool->ID;
			RefreshTools();
		}
		return;
	}

	const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;

	const FName AttemptedToolID = HeldToolID;
	HeldToolID = NAME_None;
	if (AttemptedToolID == SpannerTag)
	{
		SetValveClosed(true);
		if (Dialogue)
		{
			Dialogue->StopPassiveDialogue();
			Dialogue->StartPassiveDialogue(TEXT("Basement"), TEXT("BOILER_PROPANE_SOLVED_01"), 4.f);
		}
		return;
	}
	RefreshTools();

	if (Dialogue)
	{
		const FName Node = AttemptedToolID.IsNone()
			? FName(TEXT("BOILER_PROPANE_NEED_TOOL_01"))
			: FName(TEXT("BOILER_PROPANE_WRONG_TOOL_01"));
		Dialogue->StartPassiveDialogue(TEXT("Basement"), Node, 2.f);
	}
}

FText ALCOPropaneLeakEvent::GetInteractionPrompt_Implementation(ULCOInteractComponent* Source, AActor* Interactor) const
{
	return Source == ValveHitbox.Get()
		? NSLOCTEXT("LCOPropaneLeak", "CloseValve", "밸브 잠그기")
		: NSLOCTEXT("LCOPropaneLeak", "PickUp", "줍기");
}

void ALCOPropaneLeakEvent::SetValveClosed(bool bPlaySound)
{
	const bool bWasCountingDown = Phase == EPhase::Countdown;
	Phase = EPhase::Solved;
	UGameInstance* GI = GetGameInstance();
	if (ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr)
	{
		Story->SetStateFlag(LCOStoryIDs::BasementGasStopped);
	}
	StopCountdownMusic(bPlaySound ? 0.45f : 0.f);
	StopFloorMist();
	SetActorTickEnabled(false);
	EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ClearCameraSway();
	SetHitboxEnabled(ValveHitbox.Get(), false);
	RefreshTools();
	if (bWasCountingDown)
	{
		SetShelfAvailable(true);
	}
	RefreshOutageGate();
	if (bPlaySound && ValveTurnSound && ValveHitbox.IsValid())
	{
		UGameplayStatics::PlaySoundAtLocation(this, ValveTurnSound, ValveHitbox->GetComponentLocation());
	}
	for (const TWeakObjectPtr<ALCOOpenableBase>& Entry : EntranceDoors)
	{
		if (ALCOOpenableBase* Door = Entry.Get())
		{
			Door->Tags.Remove(ScriptedDoorCloseTag);
			if (bPlaySound)
			{
				Door->Unlock();
			}
			else
			{
				Door->SetInitialState(Door->IsOpen(), false);
			}
		}
	}
	ClearOverlay();
}

void ALCOPropaneLeakEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Phase != EPhase::Countdown)
	{
		return;
	}

	const float PreviousTime = TimeRemaining;
	TimeRemaining = FMath::Max(0.f, TimeRemaining - DeltaSeconds);
	UpdateFloorMist();
	if (PreviousTime > DistressSeconds && TimeRemaining <= DistressSeconds && TimeRemaining > 0.f)
	{
		StopCountdownMusic(TimeRemaining);
	}
	const float Distress = 1.f - FMath::Clamp(TimeRemaining / DistressSeconds, 0.f, 1.f);
	const float Fade = 1.f - FMath::Square(FMath::Clamp(TimeRemaining / FadeSeconds, 0.f, 1.f));
	UpdateCameraSway(Distress * Distress);
	if (TimerText)
	{
		const int32 Seconds = FMath::CeilToInt(TimeRemaining);
		TimerText->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60)));
	}
	if (Blur)
	{
		const float Elapsed = FMath::Max(0.f, CountdownSeconds - TimeRemaining);
		const float SecondsIntoPulse = FMath::Fmod(Elapsed, MildBlurIntervalSeconds);
		const float PulseProgress = FMath::Clamp(SecondsIntoPulse / MildBlurDurationSeconds, 0.f, 1.f);
		const float MildBlur = Elapsed >= MildBlurIntervalSeconds && PulseProgress < 1.f
			? FMath::Sin(PI * PulseProgress) * 7.f : 0.f;
		const float BlurStrength = FMath::Max(MildBlur, FMath::Square(Distress) * 90.f);
		Blur->SetVisibility(BlurStrength > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		Blur->SetBlurStrength(BlurStrength);
	}
	if (Blackout)
	{
		Blackout->SetVisibility(Fade > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		Blackout->SetBorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, Fade)));
	}
	if (TimeRemaining <= 0.f)
	{
		Fail();
	}
}

void ALCOPropaneLeakEvent::UpdateCameraSway(float Strength)
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOGameSettingsSubsystem* Settings = Instance ? Instance->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
	if (Strength <= 0.f || (Settings && !Settings->IsCameraShakeEnabled()))
	{
		ClearCameraSway();
		return;
	}
	if (!CameraSway.IsValid())
	{
		APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
		if (Controller && Controller->PlayerCameraManager)
		{
			CameraSway = Cast<ULCOPropaneCameraSway>(
				Controller->PlayerCameraManager->AddNewCameraModifier(ULCOPropaneCameraSway::StaticClass()));
		}
	}
	if (ULCOPropaneCameraSway* Modifier = CameraSway.Get())
	{
		Modifier->Strength = Strength;
	}
}

void ALCOPropaneLeakEvent::ClearCameraSway()
{
	if (ULCOPropaneCameraSway* Modifier = CameraSway.Get())
	{
		Modifier->RemoveFromCamera();
	}
	CameraSway.Reset();
}

void ALCOPropaneLeakEvent::ShowTimer()
{
	ClearOverlay();
	if (UGameViewportClient* Viewport = FindViewport(GetWorld()))
	{
		Overlay = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot()
			[
				SAssignNew(Blur, SBackgroundBlur)
				.Visibility(EVisibility::Collapsed)
				.Padding(0.f)
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 32.f)
			[
				SAssignNew(TimerText, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 32))
				.ShadowOffset(FVector2D(1.f, 2.f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
			+ SOverlay::Slot()
			[
				SAssignNew(Blackout, SBorder)
				.Visibility(EVisibility::Collapsed)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor::Transparent)
			];
		Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 30);
	}
}

void ALCOPropaneLeakEvent::ClearOverlay()
{
	if (Overlay.IsValid())
	{
		if (UGameViewportClient* Viewport = FindViewport(GetWorld()))
		{
			Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
		}
	}
	Overlay.Reset();
	TimerText.Reset();
	Blur.Reset();
	Blackout.Reset();
}

void ALCOPropaneLeakEvent::Fail()
{
	Phase = EPhase::Failed;
	StopCountdownMusic();
	StopFloorMist();
	SetLeakEffectsEnabled(false);
	SetActorTickEnabled(false);
	SetHitboxEnabled(ValveHitbox.Get(), false);
	RefreshTools();
	ClearCameraSway();
	if (Blackout)
	{
		Blackout->SetVisibility(EVisibility::HitTestInvisible);
		Blackout->SetBorderBackgroundColor(FSlateColor(FLinearColor::Black));
	}
	if (Blur)
	{
		Blur->SetVisibility(EVisibility::Collapsed);
	}

	if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		Player->GetCharacterMovement()->StopMovementImmediately();
		Player->SetActorHiddenInGame(true);
		Player->SetActorEnableCollision(false);
	}
	APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	if (Controller)
	{
		LockedController = Controller;
		Controller->SetIgnoreMoveInput(true);
		Controller->SetIgnoreLookInput(true);
		if (ALCOPlayerController* LCOController = Cast<ALCOPlayerController>(Controller))
		{
			LCOController->SetActionRestricted(true, this);
		}
	}
	if (ALCOGameMode* GameMode = GetWorld()->GetAuthGameMode<ALCOGameMode>())
	{
		GameMode->ShowDeathScreen(LCOStoryIDs::BasementGas, DeathScreenMinimumSeconds);
		ClearOverlay();
	}
}

void ALCOPropaneLeakEvent::ReleaseDeathInput()
{
	if (APlayerController* Controller = LockedController.Get())
	{
		Controller->SetIgnoreMoveInput(false);
		Controller->SetIgnoreLookInput(false);
		if (ALCOPlayerController* LCOController = Cast<ALCOPlayerController>(Controller))
		{
			LCOController->SetActionRestricted(false, this);
		}
	}
	LockedController.Reset();
}

FLCOActorSaveState ALCOPropaneLeakEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsOpen = Phase == EPhase::Arrival || Phase == EPhase::Countdown || Phase == EPhase::Failed;
	State.bIsEnabled = Phase != EPhase::Solved;
	State.Items.Add({RemainingTimeKey, FMath::RoundToInt(TimeRemaining * 1000.f)});
	if (bCheckpointCaptured)
	{
		State.Items.Add({EntranceCheckpointKey, 1});
	}
	for (const FTool& Tool : Tools)
	{
		if (Tool.bPickedUp)
		{
			State.Items.Add({Tool.ID, Tool.ID == HeldToolID ? 2 : 1});
		}
	}
	return State;
}

void ALCOPropaneLeakEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bCheckpointCaptured = State.Items.ContainsByPredicate([](const FLCOSavedItem& Item)
		{ return Item.ItemID == EntranceCheckpointKey; });
	if (bCheckpointCaptured || State.bIsOpen)
	{
		EntranceCheckpoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	HeldToolID = NAME_None;
	for (FTool& Tool : Tools)
	{
		const FLCOSavedItem* Item = State.Items.FindByPredicate([&Tool](const FLCOSavedItem& Entry) { return Entry.ItemID == Tool.ID; });
		Tool.bPickedUp = Item && Item->Quantity > 0;
		if (Item && Item->Quantity == 2 && HeldToolID.IsNone())
		{
			HeldToolID = Tool.ID;
		}
	}
	// Older saves recorded the pickups but did not distinguish the tool in hand.
	if (State.bIsEnabled && HeldToolID != SpannerTag)
	{
		if (FTool* Spanner = Tools.FindByPredicate([](const FTool& Tool) { return Tool.ID == SpannerTag; }))
		{
			Spanner->bPickedUp = false;
		}
	}
	if (!State.bIsEnabled)
	{
		SetValveClosed(false);
	}
	else if (State.bIsOpen)
	{
		if (const FLCOSavedItem* SavedTime = State.Items.FindByPredicate([](const FLCOSavedItem& Item) { return Item.ItemID == RemainingTimeKey; }))
		{
			TimeRemaining = static_cast<float>(SavedTime->Quantity) / 1000.f;
		}
		Phase = EPhase::Arrival;
		RefreshOutageGate();
		SetHitboxEnabled(ValveHitbox.Get(), false);
		GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartCountdown);
	}
	else
	{
		RefreshTools();
	}
}

void ALCOPropaneLeakEvent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ALCOPowerOutageEvent* Outage = PowerOutage.Get())
	{
		Outage->OnOutageStateChanged.RemoveAll(this);
	}
	GetWorldTimerManager().ClearAllTimersForObject(this);
	StopCountdownMusic();
	ClearCameraSway();
	ClearOverlay();
	ReleaseDeathInput();
	Super::EndPlay(Reason);
}
