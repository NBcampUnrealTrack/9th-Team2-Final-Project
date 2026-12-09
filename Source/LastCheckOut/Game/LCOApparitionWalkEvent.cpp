#include "Game/LCOApparitionWalkEvent.h"
#include "Core/LCOAudio.h"
#include "LastCheckOut.h"
#include "Core/LCOAchievementSubsystem.h"
#include "Game/LCOViewFocusComponent.h"
#include "Player/LCOPlayerCharacter.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Animation/AnimationAsset.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequenceActor.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "LevelSequencePlayer.h"
#include "TimerManager.h"

namespace
{
	const FName WaterWatcherTag(TEXT("WaterWatcher"));
	constexpr float WaterWatcherInnerDistance = 1800.f;
	constexpr float WaterWatcherOuterDistance = 2800.f;
	constexpr float WaterWatcherEmergenceRadius = 600.f;
	constexpr float WaterWatcherSubmergedOffset = -195.f;
	constexpr float WaterWatcherShoulderOffset = -140.f;
}

ALCOApparitionWalkEvent::ALCOApparitionWalkEvent()
{
	// 코드로 걷는 동안만 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(150.f, 150.f, 120.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->ShapeColor = FColor::Purple;
	TriggerBox->SetHiddenInGame(true);

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
	ViewFocus->TurnSpeed = 4.f;
}

void ALCOApparitionWalkEvent::BeginPlay()
{
	Super::BeginPlay();

	SetApparitionVisible(false);
	if (ActorHasTag(WaterWatcherTag))
	{
		TriggerBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (IsValid(ApparitionActor))
		{
			ApparitionActor->SetActorLocation(GetActorLocation() + FVector(0.f, 0.f, WaterWatcherSubmergedOffset));
			SetActorTickEnabled(true);
		}
		return;
	}

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	if (!IsValid(ApparitionActor) || (!IsValid(WalkSequence) && !WalkAnimation))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOApparitionWalk] %s: Apparition = %s, Sequence = %s, WalkAnimation = %s"),
			*GetName(), *GetNameSafe(ApparitionActor), *GetNameSafe(WalkSequence), *GetNameSafe(WalkAnimation));
	}
}

void ALCOApparitionWalkEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StartTimer);
	GetWorldTimerManager().ClearTimer(MaxTimer);
	GetWorldTimerManager().ClearTimer(FootstepTimer);

	if (IsValid(WalkSequence) && WalkSequence->GetSequencePlayer())
	{
		WalkSequence->GetSequencePlayer()->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
	}
	if (ULCODialogueSubsystem* Dialogue = BoundDialogue.Get())
	{
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOApparitionWalkEvent::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bHasTriggered || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOApparitionWalk] %s: Condition not met"), *GetName());
		return;
	}

	bHasTriggered = true;

	if (StartDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(StartTimer, this, &ThisClass::StartEvent, StartDelay, false);
	}
	else
	{
		StartEvent();
	}
}

void ALCOApparitionWalkEvent::StartEvent()
{
	SetApparitionVisible(true);

	// 걷는 동안 시점이 인물을 따라감 (Duration 0 = StopFocus까지 유지)
	ViewFocus->StartFocus(ApparitionActor, 0.f);

	ULevelSequencePlayer* Player = IsValid(WalkSequence) ? WalkSequence->GetSequencePlayer() : nullptr;
	if (Player)
	{
		Player->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleSequenceFinished);
		Player->Play();
	}
	else
	{
		StartCodeWalk();
	}

	GetWorldTimerManager().SetTimer(MaxTimer, this, &ThisClass::Vanish, IsValid(ApparitionActor) ? MaxDuration : 0.5f, false);

	PlayEventSound(AppearSound, bAppearSound2D);

	if (FootstepSound)
	{
		PlayFootstep();
		GetWorldTimerManager().SetTimer(FootstepTimer, this, &ThisClass::PlayFootstep, FootstepInterval, true);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOApparitionWalk] %s: Start (Mode = %s)"), *GetName(), Player ? TEXT("Sequence") : TEXT("Code"));

	OnApparitionStarted();
}

void ALCOApparitionWalkEvent::StartCodeWalk()
{
	if (!IsValid(ApparitionActor))
	{
		return;
	}

	if (WalkAnimation)
	{
		if (USkeletalMeshComponent* Mesh = FindWalkMesh())
		{
			Mesh->PlayAnimation(WalkAnimation, true);
		}
	}

	WalkTargetWorld = GetActorTransform().TransformPosition(WalkEndPoint);
	bWalking = true;
	SetActorTickEnabled(true);
}

USkeletalMeshComponent* ALCOApparitionWalkEvent::FindWalkMesh() const
{
	TArray<USkeletalMeshComponent*> Meshes;
	ApparitionActor->GetComponents<USkeletalMeshComponent>(Meshes);

	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetFName() == WalkMeshComponentName)
		{
			return Mesh;
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Warning, TEXT("[LCOApparitionWalk] %s: Mesh '%s' not found"), *GetName(), *WalkMeshComponentName.ToString());
	return Meshes.Num() > 0 ? Meshes[0] : nullptr;
}

void ALCOApparitionWalkEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (ActorHasTag(WaterWatcherTag))
	{
		TickWaterWatcher(DeltaSeconds);
		return;
	}

	if (!bWalking || !IsValid(ApparitionActor))
	{
		SetActorTickEnabled(false);
		return;
	}

	const FVector Location = ApparitionActor->GetActorLocation();
	const FVector Target(WalkTargetWorld.X, WalkTargetWorld.Y, Location.Z);
	const FVector ToTarget = Target - Location;
	const float Distance = ToTarget.Size();
	const float Step = WalkSpeed * DeltaSeconds;

	if (Distance <= Step)
	{
		ApparitionActor->SetActorLocation(Target);
		Vanish();
		return;
	}

	const FVector Direction = ToTarget / Distance;
	ApparitionActor->SetActorLocation(Location + Direction * Step);

	FRotator Rotation = ApparitionActor->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, Direction.Rotation().Yaw, TurnRate * DeltaSeconds);
	ApparitionActor->SetActorRotation(Rotation);
}

void ALCOApparitionWalkEvent::TickWaterWatcher(float DeltaSeconds)
{
	if (!IsValid(ApparitionActor))
	{
		SetActorTickEnabled(false);
		return;
	}

	const FVector Surface = GetActorLocation();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector ToPlayer = Player ? Player->GetActorLocation() - Surface : FVector::ZeroVector;
	const double DistanceSquared = ToPlayer.SizeSquared2D();
	const bool bInRange = DistanceSquared > FMath::Square(WaterWatcherInnerDistance)
		&& DistanceSquared <= FMath::Square(WaterWatcherOuterDistance)
		&& Condition.IsMet(this);
	if (!bInRange && WaterWatcherRise <= 0.f)
	{
		return;
	}

	// Choose the near side upon emergence and keep that spot until fully submerged.
	if (WaterWatcherRise <= 0.f)
	{
		WaterWatcherSurfacePoint = Surface + ToPlayer.GetSafeNormal2D() * WaterWatcherEmergenceRadius;
	}

	const float TargetRise = bInRange ? 1.f : 0.f;
	const float TransitionSpeed = bInRange ? 0.5f : 1.25f;
	WaterWatcherRise = FMath::FInterpConstantTo(WaterWatcherRise, TargetRise, DeltaSeconds, TransitionSpeed);
	const float Offset = FMath::Lerp(WaterWatcherSubmergedOffset, WaterWatcherShoulderOffset,
		FMath::SmoothStep(0.f, 1.f, WaterWatcherRise));
	ApparitionActor->SetActorLocation(WaterWatcherSurfacePoint + FVector(0.f, 0.f, Offset));
	ApparitionActor->SetActorHiddenInGame(WaterWatcherRise <= 0.f);

	if (bInRange)
	{
		FRotator Rotation = ApparitionActor->GetActorRotation();
		const FVector WatchDirection = Player->GetActorLocation() - WaterWatcherSurfacePoint;
		Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, WatchDirection.Rotation().Yaw, TurnRate * DeltaSeconds);
		ApparitionActor->SetActorRotation(Rotation);
	}
}

void ALCOApparitionWalkEvent::HandleSequenceFinished()
{
	Vanish();
}

void ALCOApparitionWalkEvent::Vanish()
{
	if (bVanished)
	{
		return;
	}
	bVanished = true;
	bWalking = false;
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(MaxTimer);
	GetWorldTimerManager().ClearTimer(FootstepTimer);

	PlayEventSound(VanishSound, bVanishSound2D);
	SetApparitionVisible(false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOApparitionWalk] %s: Vanished"), *GetName());

	OnApparitionVanished();

	if (!FinishedStateFlag.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		if (ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			Story->SetStateFlag(FinishedStateFlag);
		}
	}

	if (!AchievementID.IsNone())
	{
		if (ULCOAchievementSubsystem* Achievements = ULCOAchievementSubsystem::Get(this))
		{
			Achievements->Unlock(AchievementID);
		}
	}

	// 사라진 뒤 대사가 있으면 끝날 때까지 잠금 유지
	ULCODialogueSubsystem* Dialogue = AfterDialogueID.IsNone() ? nullptr : GetDialogue();
	if (Dialogue)
	{
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
		BoundDialogue = Dialogue;
		if (Dialogue->StartDialogue(AfterDialogueID, AfterDialogueNode, UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			return;
		}
	}

	Finish();
}

void ALCOApparitionWalkEvent::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID == AfterDialogueID)
	{
		Finish();
	}
}

void ALCOApparitionWalkEvent::Finish()
{
	if (ULCODialogueSubsystem* Dialogue = BoundDialogue.Get())
	{
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}
	BoundDialogue.Reset();

	if (ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}
}

void ALCOApparitionWalkEvent::SetApparitionVisible(bool bVisible) const
{
	if (IsValid(ApparitionActor))
	{
		ApparitionActor->SetActorHiddenInGame(!bVisible);
		ApparitionActor->SetActorEnableCollision(bVisible);
	}
}

void ALCOApparitionWalkEvent::PlayFootstep()
{
	if (!FootstepSound || !IsValid(ApparitionActor) || bVanished)
	{
		GetWorldTimerManager().ClearTimer(FootstepTimer);
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, ApparitionActor->GetActorLocation(),
		FRotator::ZeroRotator, FootstepVolume, 1.f, 0.f, SoundAttenuation);
}

void ALCOApparitionWalkEvent::PlayEventSound(USoundBase* Sound, bool b2D) const
{
	if (!Sound)
	{
		return;
	}

	if (b2D || !IsValid(ApparitionActor))
	{
		LCOAudio::PlayGameplaySound2D(this, Sound);
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, ApparitionActor->GetActorLocation(),
			FRotator::ZeroRotator, 1.f, 1.f, 0.f, SoundAttenuation);
	}
}

ULCODialogueSubsystem* ALCOApparitionWalkEvent::GetDialogue() const
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
}

FLCOActorSaveState ALCOApparitionWalkEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	return State;
}

void ALCOApparitionWalkEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (ActorHasTag(WaterWatcherTag))
	{
		return;
	}

	if (!State.bIsEnabled)
	{
		bHasTriggered = true;
		bVanished = true;
		SetApparitionVisible(false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOApparitionWalk] %s LoadActorState (Triggered = %s)"),
		*GetName(), bHasTriggered ? TEXT("true") : TEXT("false"));
}
