#include "Game/LCOEndlessCorridorChase.h"
#include "LastCheckOut.h"
#include "Core/LCOAudio.h"
#include "Game/LCOScareDoor.h"
#include "Game/LCOViewFocusComponent.h"
#include "Player/LCOPlayerCharacter.h"
#include "AIController.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ALCOEndlessCorridorChase::ALCOEndlessCorridorChase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	StartTriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("StartTriggerBox"));
	StartTriggerBox->SetupAttachment(RootScene);
	StartTriggerBox->SetRelativeLocation(FVector(1600.f, 0.f, 120.f));
	StartTriggerBox->SetBoxExtent(FVector(60.f, 300.f, 150.f));
	StartTriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	StartTriggerBox->ShapeColor = FColor::Orange;
	StartTriggerBox->SetHiddenInGame(true);

	EscapeTriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("EscapeTriggerBox"));
	EscapeTriggerBox->SetupAttachment(RootScene);
	EscapeTriggerBox->SetRelativeLocation(FVector(5200.f, 0.f, 120.f));
	EscapeTriggerBox->SetBoxExtent(FVector(60.f, 80.f, 120.f));
	EscapeTriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	EscapeTriggerBox->ShapeColor = FColor::Green;
	EscapeTriggerBox->SetHiddenInGame(true);

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultChaseMusic(TEXT(
		"/Game/Audio/BGM/audioatlant-destruction-tension-horror-trailer-34sec-572725.audioatlant-destruction-tension-horror-trailer-34sec-572725"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultFootstep(TEXT("/Game/Audio/SFX/Scare/SFX_Scare_RunSteps.SFX_Scare_RunSteps"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultFlicker(TEXT("/Game/Audio/SFX/Switch/SFX_Switch_Click.SFX_Switch_Click"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultBlackout(TEXT("/Game/Audio/SFX/Puzzle/SFX_Fuse_PowerOn.SFX_Fuse_PowerOn"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultFrameImpact(TEXT("/Game/Audio/SFX/Door/SFX_Door_Close.SFX_Door_Close"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultDing(TEXT("/Game/Audio/SFX/Elevator/SFX_Elevator_Ding.SFX_Elevator_Ding"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultOpen(TEXT("/Game/Audio/SFX/Elevator/SFX_Elevator_DoorOpen.SFX_Elevator_DoorOpen"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultClose(TEXT("/Game/Audio/SFX/Elevator/SFX_Elevator_DoorClose.SFX_Elevator_DoorClose"));
	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));

	ChaseMusic = DefaultChaseMusic.Object;
	ChaseFootstepSound = DefaultFootstep.Object;
	FlickerSound = DefaultFlicker.Object;
	BlackoutSound = DefaultBlackout.Object;
	FrameImpactSound = DefaultFrameImpact.Object;
	ElevatorDingSound = DefaultDing.Object;
	ElevatorOpenSound = DefaultOpen.Object;
	ElevatorCloseSound = DefaultClose.Object;
	SoundAttenuation = DefaultAttenuation.Object;
}

// ============================================================
// 시작 / 종료
// ============================================================

void ALCOEndlessCorridorChase::BeginPlay()
{
	Super::BeginPlay();

	StartTriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleStartOverlap);
	EscapeTriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleEscapeOverlap);

	CacheInitialState();
	ApplyInitialState();

	// 배치 실수 확인용
	if (!IsValid(Chaser))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOEndlessCorridor] %s: Chaser is empty"), *GetName());
	}
}

void ALCOEndlessCorridorChase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	StopChaseMusic();

	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	if (bMoveInputIgnored)
	{
		if (const ACharacter* Player = GetPlayer())
		{
			if (APlayerController* PC = Player->GetController<APlayerController>())
			{
				PC->SetIgnoreMoveInput(false);
			}
		}
		bMoveInputIgnored = false;
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOEndlessCorridorChase::CacheInitialState()
{
	CeilingLightCaches.Reset();
	for (AActor* LightActor : CeilingLights)
	{
		if (!IsValid(LightActor))
		{
			continue;
		}

		TArray<ULightComponent*> Lights;
		LightActor->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* Light : Lights)
		{
			FLightCache& Cache = CeilingLightCaches.AddDefaulted_GetRef();
			Cache.Light = Light;
			Cache.Intensity = Light->Intensity;
			Cache.bVisible = Light->IsVisible();
		}
	}

	FrameCaches.Reset();
	for (AActor* Frame : FallingFrames)
	{
		if (!IsValid(Frame))
		{
			continue;
		}

		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Frame->GetRootComponent());
		if (!Body)
		{
			Body = Frame->FindComponentByClass<UPrimitiveComponent>();
		}
		if (!Body)
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOEndlessCorridor] %s: Frame %s has no primitive component"), *GetName(), *Frame->GetName());
			continue;
		}

		FFrameCache& Cache = FrameCaches.AddDefaulted_GetRef();
		Cache.Actor = Frame;
		Cache.Body = Body;
		Cache.ActorTransform = Frame->GetActorTransform();
		Cache.CollisionEnabled = Body->GetCollisionEnabled();
		Cache.PawnResponse = Body->GetCollisionResponseToChannel(ECC_Pawn);
		if (Body != Frame->GetRootComponent())
		{
			Cache.AttachParent = Body->GetAttachParent();
			Cache.AttachSocket = Body->GetAttachSocketName();
			Cache.BodyRelativeTransform = Body->GetRelativeTransform();
		}
	}

	DoorCaches.Reset();
	for (int32 Index = 0; Index < ElevatorDoorActors.Num(); ++Index)
	{
		AActor* Door = ElevatorDoorActors[Index];
		if (!IsValid(Door))
		{
			continue;
		}

		FDoorCache& Cache = DoorCaches.AddDefaulted_GetRef();
		Cache.Actor = Door;
		Cache.ClosedLocation = Door->GetActorLocation();
		Cache.bHideWhenOpen = !ElevatorDoorOpenOffsets.IsValidIndex(Index);
		Cache.OpenOffset = Cache.bHideWhenOpen ? FVector::ZeroVector : ElevatorDoorOpenOffsets[Index];
	}
}

void ALCOEndlessCorridorChase::ApplyInitialState()
{
	LoopCount = 0;

	StopFlicker();
	for (const FLightCache& Cache : CeilingLightCaches)
	{
		if (ULightComponent* Light = Cache.Light.Get())
		{
			Light->SetIntensity(Cache.Intensity);
			Light->SetVisibility(Cache.bVisible);
		}
	}

	SetLightActorsOn(EmergencyLights, false);

	RestoreFrames();

	for (ALCOScareDoor* Door : ScareDoors)
	{
		if (IsValid(Door))
		{
			Door->CloseImmediately();
		}
	}

	SetActorsRevealed(EndCapWallActors, true);
	SetActorsRevealed(ElevatorExitActors, false);
	SetElevatorDoorTarget(0.f, true);

	SetChaserActive(false);
}

// ============================================================
// 볼륨
// ============================================================

void ALCOEndlessCorridorChase::HandleStartOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (Phase != EPhase::Idle || !IsValid(Chaser) || OtherActor != GetPlayer())
	{
		return;
	}

	BeginChase();
}

void ALCOEndlessCorridorChase::HandleEscapeOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (Phase != EPhase::Escaping || OtherActor != GetPlayer())
	{
		return;
	}

	FinishEscape();
}

// ============================================================
// 추격
// ============================================================

void ALCOEndlessCorridorChase::BeginChase()
{
	ACharacter* Player = GetPlayer();
	if (!Player || !IsValid(Chaser))
	{
		return;
	}

	Phase = EPhase::Chasing;
	LoopCount = 0;

	// 플레이어 뒤쪽 (복도 -X 방향)에 등장, 발바닥 높이 맞춤
	const FVector Forward = GetActorForwardVector();
	FVector SpawnLocation = Player->GetActorLocation() - Forward * ChaserSpawnBackOffset;
	if (const UCapsuleComponent* PlayerCapsule = Player->GetCapsuleComponent())
	{
		if (const UCapsuleComponent* ChaserCapsule = Chaser->GetCapsuleComponent())
		{
			SpawnLocation.Z += ChaserCapsule->GetScaledCapsuleHalfHeight() - PlayerCapsule->GetScaledCapsuleHalfHeight();
		}
	}
	Chaser->SetActorLocationAndRotation(SpawnLocation, Forward.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	SetChaserActive(true);

	if (ChaseMusic && ChaseMusicVolume > 0.f)
	{
		ChaseMusicComponent = LCOAudio::SpawnGameplaySound2D(this, ChaseMusic, ChaseMusicVolume);
	}

	if (ChaseFootstepSound)
	{
		GetWorldTimerManager().SetTimer(FootstepTimer, this, &ThisClass::PlayChaseFootstep, ChaseFootstepInterval, true, 0.f);
	}

	RefreshTickEnabled();

	OnChaseStarted();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Chase started (Chaser at local X %.0f)"),
		*GetName(), GetLocalX(SpawnLocation));
}

void ALCOEndlessCorridorChase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Phase == EPhase::Chasing || Phase == EPhase::Escaping)
	{
		TickChase(DeltaSeconds);
	}
	else if (Phase == EPhase::Cleared && bChaserWaiting)
	{
		TickChaserWait(DeltaSeconds);
	}

	// 엘리베이터 문
	if (!FMath::IsNearlyEqual(DoorAlpha, DoorTargetAlpha))
	{
		const float Step = DeltaSeconds / FMath::Max(ElevatorDoorMoveTime, 0.01f);
		DoorAlpha = DoorTargetAlpha > DoorAlpha
			? FMath::Min(DoorAlpha + Step, DoorTargetAlpha)
			: FMath::Max(DoorAlpha - Step, DoorTargetAlpha);
		ApplyElevatorDoorAlpha();
	}

	RefreshTickEnabled();
}

void ALCOEndlessCorridorChase::TickChase(float DeltaSeconds)
{
	ACharacter* Player = GetPlayer();
	if (!IsValid(Chaser) || !Player)
	{
		return;
	}

	// 루프 지점 통과
	if (Phase == EPhase::Chasing && GetLocalX(Player->GetActorLocation()) >= LoopTriggerX)
	{
		if (LoopCount < RequiredLoops)
		{
			PerformLoopTeleport();
		}
		else
		{
			RevealElevator();
		}
	}

	const float Distance = FVector::Dist2D(Chaser->GetActorLocation(), Player->GetActorLocation());
	if (Distance <= CatchDistance)
	{
		HandleCaught();
		return;
	}

	// 거리별 3단 속도: 멀면 따라붙고, 가까우면 살짝 느려져 긴장 유지
	if (UCharacterMovementComponent* Movement = Chaser->GetCharacterMovement())
	{
		float Speed = BaseChaseSpeed;
		if (Distance > FarDistanceThreshold)
		{
			Speed = FarCatchUpSpeed;
		}
		else if (Distance < CloseDistanceThreshold)
		{
			Speed = CloseTensionSpeed;
		}
		Movement->MaxWalkSpeed = Speed;
	}

	// 일직선 복도라 경로 탐색 없이 곧장 이동
	if (AAIController* AI = Cast<AAIController>(Chaser->GetController()))
	{
		AI->MoveToActor(Player, CatchDistance * 0.5f, false, /*bUsePathfinding=*/false);
	}
}

void ALCOEndlessCorridorChase::PerformLoopTeleport()
{
	ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}

	const FVector Delta = -GetActorForwardVector() * SegmentLength;

	Player->SetActorLocation(Player->GetActorLocation() + Delta, false, nullptr, ETeleportType::TeleportPhysics);

	if (IsValid(Chaser))
	{
		Chaser->SetActorLocation(Chaser->GetActorLocation() + Delta, false, nullptr, ETeleportType::TeleportPhysics);

		// 이전 경로 지점이 남지 않게 다음 틱에 새로 요청
		if (AAIController* AI = Cast<AAIController>(Chaser->GetController()))
		{
			AI->StopMovement();
		}
	}

	// 이미 떨어진 액자는 같이 옮겨서 바닥에 그대로 있는 것처럼
	for (const FFrameCache& Cache : FrameCaches)
	{
		if (!Cache.bFallen)
		{
			continue;
		}
		if (UPrimitiveComponent* Body = Cache.Body.Get())
		{
			Body->SetWorldLocation(Body->GetComponentLocation() + Delta, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	// 모션 블러 / TSR 기록이 끌려오지 않게 카메라 컷
	if (const APlayerController* PC = Player->GetController<APlayerController>())
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
	}

	++LoopCount;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Loop %d / %d (player local X %.0f)"),
		*GetName(), LoopCount, RequiredLoops, GetLocalX(Player->GetActorLocation()));

	ApplyLoopStage(LoopCount);
	OnLoopStageChanged(LoopCount);
}

void ALCOEndlessCorridorChase::ApplyLoopStage(int32 Stage)
{
	switch (Stage)
	{
	case 1:
		StartFlicker();
		break;
	case 2:
		StartFrameFall();
		break;
	case 3:
		StartBlackout();
		break;
	default:
		break;
	}
}

// ============================================================
// 단계 1: 깜빡임
// ============================================================

void ALCOEndlessCorridorChase::StartFlicker()
{
	bFlickerLightOn = true;
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::FlickerStep, 0.15f, false);
}

void ALCOEndlessCorridorChase::StopFlicker()
{
	GetWorldTimerManager().ClearTimer(FlickerTimer);

	if (!bFlickerLightOn)
	{
		bFlickerLightOn = true;
		SetCeilingLightAlpha(1.f);
	}
}

void ALCOEndlessCorridorChase::FlickerStep()
{
	bFlickerLightOn = !bFlickerLightOn;
	SetCeilingLightAlpha(bFlickerLightOn ? 1.f : FlickerDimRatio);

	if (!bFlickerLightOn && FlickerSound)
	{
		LCOAudio::PlayGameplaySound2D(this, FlickerSound, FlickerVolume, FMath::FRandRange(0.9f, 1.1f));
	}

	OnLightFlickerToggle(bFlickerLightOn);

	const FVector2D& Range = bFlickerLightOn ? FlickerOnTimeRange : FlickerOffTimeRange;
	const float NextDelay = FMath::Max(0.01f, FMath::FRandRange(FMath::Min(Range.X, Range.Y), FMath::Max(Range.X, Range.Y)));
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::FlickerStep, NextDelay, false);
}

void ALCOEndlessCorridorChase::SetCeilingLightAlpha(float Alpha)
{
	for (const FLightCache& Cache : CeilingLightCaches)
	{
		if (ULightComponent* Light = Cache.Light.Get())
		{
			Light->SetIntensity(Cache.Intensity * Alpha);
		}
	}
}

// ============================================================
// 단계 2: 액자 낙하
// ============================================================

void ALCOEndlessCorridorChase::StartFrameFall()
{
	const ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}

	const float PlayerX = GetLocalX(Player->GetActorLocation());

	// 플레이어 앞쪽 액자를 가까운 순서로
	TArray<TPair<float, int32>> Candidates;
	for (int32 Index = 0; Index < FrameCaches.Num(); ++Index)
	{
		const FFrameCache& Cache = FrameCaches[Index];
		const UPrimitiveComponent* Body = Cache.Body.Get();
		if (Cache.bFallen || !Body)
		{
			continue;
		}

		const float Ahead = GetLocalX(Body->GetComponentLocation()) - PlayerX;
		if (Ahead >= FrameFallMinAhead && Ahead <= FrameFallMaxAhead)
		{
			Candidates.Emplace(Ahead, Index);
		}
	}
	Candidates.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });

	for (int32 Order = 0; Order < Candidates.Num(); ++Order)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle,
			FTimerDelegate::CreateUObject(this, &ThisClass::DropFrameAt, Candidates[Order].Value),
			0.1f + FrameFallInterval * Order, false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Frame fall (%d frames)"), *GetName(), Candidates.Num());
}

void ALCOEndlessCorridorChase::DropFrameAt(int32 CacheIndex)
{
	if (!FrameCaches.IsValidIndex(CacheIndex))
	{
		return;
	}

	FFrameCache& Cache = FrameCaches[CacheIndex];
	UPrimitiveComponent* Body = Cache.Body.Get();
	if (Cache.bFallen || !Body)
	{
		return;
	}

	Cache.bFallen = true;

	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->SetSimulatePhysics(true);

	if (Body->IsSimulatingPhysics())
	{
		// 벽에서 복도 가운데 쪽으로 살짝 밀어냄
		const FVector Location = Body->GetComponentLocation();
		const float LocalY = GetActorTransform().InverseTransformPosition(Location).Y;
		const FVector Inward = GetActorRightVector() * (LocalY > 0.f ? -1.f : 1.f);
		Body->AddImpulse(Inward * FramePushImpulse, NAME_None, true);
		Body->AddAngularImpulseInDegrees(FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 0.f), NAME_None, true);
	}
	else
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOEndlessCorridor] %s: Frame %s can't simulate physics (no collision?)"),
			*GetName(), Cache.Actor.IsValid() ? *Cache.Actor->GetName() : TEXT("None"));
	}

	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle,
		FTimerDelegate::CreateUObject(this, &ThisClass::PlayFrameImpactAt, CacheIndex), FMath::Max(FrameImpactDelay, 0.01f), false);
}

void ALCOEndlessCorridorChase::PlayFrameImpactAt(int32 CacheIndex)
{
	if (!FrameCaches.IsValidIndex(CacheIndex))
	{
		return;
	}

	const UPrimitiveComponent* Body = FrameCaches[CacheIndex].Body.Get();
	if (!Body)
	{
		return;
	}

	const FVector Location = Body->GetComponentLocation();

	if (FrameImpactSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FrameImpactSound, Location, 1.f, FMath::FRandRange(0.9f, 1.1f), 0.f, SoundAttenuation);
	}

	if (FrameImpactShake && FrameImpactShakeScale > 0.f)
	{
		if (APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			CameraManager->StartCameraShake(FrameImpactShake, FrameImpactShakeScale);
		}
	}
}

void ALCOEndlessCorridorChase::RestoreFrames()
{
	for (FFrameCache& Cache : FrameCaches)
	{
		AActor* Frame = Cache.Actor.Get();
		UPrimitiveComponent* Body = Cache.Body.Get();
		if (!Frame || !Body)
		{
			continue;
		}

		if (Body->IsSimulatingPhysics())
		{
			Body->SetSimulatePhysics(false);
		}
		Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);

		// 물리로 떨어지면서 부모에서 떨어진 컴포넌트는 다시 붙임
		if (USceneComponent* Parent = Cache.AttachParent.Get())
		{
			if (Body->GetAttachParent() != Parent)
			{
				Body->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, Cache.AttachSocket);
			}
			Body->SetRelativeTransform(Cache.BodyRelativeTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}

		Frame->SetActorTransform(Cache.ActorTransform, false, nullptr, ETeleportType::TeleportPhysics);

		if (Cache.bFallen)
		{
			Body->SetCollisionEnabled(Cache.CollisionEnabled);
			Body->SetCollisionResponseToChannel(ECC_Pawn, Cache.PawnResponse);
		}
		Cache.bFallen = false;
	}
}

// ============================================================
// 단계 3: 정전 + 비상등 + 문
// ============================================================

void ALCOEndlessCorridorChase::StartBlackout()
{
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	bFlickerLightOn = false;

	for (const FLightCache& Cache : CeilingLightCaches)
	{
		if (ULightComponent* Light = Cache.Light.Get())
		{
			Light->SetVisibility(false);
		}
	}
	OnLightFlickerToggle(false);

	if (BlackoutSound)
	{
		LCOAudio::PlayGameplaySound2D(this, BlackoutSound);
	}

	SetLightActorsOn(EmergencyLights, true);

	for (int32 Index = 0; Index < ScareDoors.Num(); ++Index)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle,
			FTimerDelegate::CreateUObject(this, &ThisClass::PlayScareDoorAt, Index),
			0.4f + ScareDoorInterval * Index, false);
	}

	OnBlackoutStarted();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Blackout (%d doors)"), *GetName(), ScareDoors.Num());
}

void ALCOEndlessCorridorChase::PlayScareDoorAt(int32 DoorIndex)
{
	if (Phase != EPhase::Chasing && Phase != EPhase::Escaping)
	{
		return;
	}

	if (ScareDoors.IsValidIndex(DoorIndex) && IsValid(ScareDoors[DoorIndex]) && !ScareDoors[DoorIndex]->IsPlayingScare())
	{
		ScareDoors[DoorIndex]->PlayScare();
	}
}

// ============================================================
// 단계 4: 엘리베이터
// ============================================================

void ALCOEndlessCorridorChase::RevealElevator()
{
	Phase = EPhase::Escaping;

	SetActorsRevealed(EndCapWallActors, false);
	SetActorsRevealed(ElevatorExitActors, true);

	// 멀리 있어도 들리게 2D
	if (ElevatorDingSound)
	{
		LCOAudio::PlayGameplaySound2D(this, ElevatorDingSound);
	}

	GetWorldTimerManager().SetTimer(ElevatorOpenTimer, this, &ThisClass::OpenElevatorDoors, FMath::Max(ElevatorOpenDelay, 0.01f), false);

	OnElevatorRevealed();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Elevator revealed"), *GetName());
}

void ALCOEndlessCorridorChase::OpenElevatorDoors()
{
	if (Phase != EPhase::Escaping)
	{
		return;
	}

	if (ElevatorOpenSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ElevatorOpenSound, EscapeTriggerBox->GetComponentLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
	}

	SetElevatorDoorTarget(1.f, false);
}

void ALCOEndlessCorridorChase::SetElevatorDoorTarget(float NewTarget, bool bInstant)
{
	DoorTargetAlpha = FMath::Clamp(NewTarget, 0.f, 1.f);
	if (bInstant)
	{
		DoorAlpha = DoorTargetAlpha;
		ApplyElevatorDoorAlpha();
	}
	RefreshTickEnabled();
}

void ALCOEndlessCorridorChase::ApplyElevatorDoorAlpha()
{
	const float Eased = FMath::SmoothStep(0.f, 1.f, DoorAlpha);

	for (const FDoorCache& Cache : DoorCaches)
	{
		AActor* Door = Cache.Actor.Get();
		if (!Door)
		{
			continue;
		}

		if (Cache.bHideWhenOpen)
		{
			const bool bOpen = DoorAlpha > 0.5f;
			Door->SetActorHiddenInGame(bOpen);
			Door->SetActorEnableCollision(!bOpen);
		}
		else
		{
			Door->SetActorLocation(Cache.ClosedLocation + Cache.OpenOffset * Eased);
		}
	}
}

void ALCOEndlessCorridorChase::FinishEscape()
{
	Phase = EPhase::Cleared;

	GetWorldTimerManager().ClearTimer(FootstepTimer);
	GetWorldTimerManager().ClearTimer(ElevatorOpenTimer);
	StopChaseMusic(0.8f);

	// 사라지지 않고 엘리베이터 앞에 멈춰 서서 바라봄
	BeginChaserWait();

	if (ElevatorCloseSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ElevatorCloseSound, EscapeTriggerBox->GetComponentLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
	}

	SetElevatorDoorTarget(0.f, false);

	OnPlayerEscaped();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Escaped"), *GetName());
}

void ALCOEndlessCorridorChase::BeginChaserWait()
{
	if (!IsValid(Chaser))
	{
		return;
	}

	StopChaserMove();

	ChaserWaitTarget = GetActorTransform().TransformPosition(ChaserWaitLocation);
	ChaserWaitTarget.Z = Chaser->GetActorLocation().Z;
	bChaserWaiting = true;
	ChaserWaitElapsed = 0.f;
	bChaserWaitArrived = FVector::Dist2D(Chaser->GetActorLocation(), ChaserWaitTarget) <= 30.f;

	if (!bChaserWaitArrived)
	{
		if (UCharacterMovementComponent* Movement = Chaser->GetCharacterMovement())
		{
			Movement->MaxWalkSpeed = ChaserWaitWalkSpeed;
		}
		if (AAIController* AI = Cast<AAIController>(Chaser->GetController()))
		{
			AI->MoveToLocation(ChaserWaitTarget, 15.f, false, /*bUsePathfinding=*/false);
		}
	}

	RefreshTickEnabled();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Chaser waits at local X %.0f"), *GetName(), ChaserWaitLocation.X);
}

void ALCOEndlessCorridorChase::TickChaserWait(float DeltaSeconds)
{
	const ACharacter* Player = GetPlayer();
	if (!IsValid(Chaser) || !Player)
	{
		return;
	}

	if (!bChaserWaitArrived)
	{
		ChaserWaitElapsed += DeltaSeconds;

		// 막혀서 못 가면 그 자리에서 멈춤 (출발 직후 속도 0은 무시)
		const bool bNear = FVector::Dist2D(Chaser->GetActorLocation(), ChaserWaitTarget) <= 30.f;
		const bool bStopped = ChaserWaitElapsed > 0.5f && Chaser->GetVelocity().Size2D() < 5.f;
		if (!bNear && !bStopped)
		{
			return;
		}

		bChaserWaitArrived = true;
		StopChaserMove();
	}

	// 멈춘 뒤에는 플레이어 쪽으로 천천히 몸을 돌림 (이동 중이 아니라 이동 컴포넌트가 회전을 덮어쓰지 않음)
	FVector ToPlayer = Player->GetActorLocation() - Chaser->GetActorLocation();
	ToPlayer.Z = 0.f;
	if (!ToPlayer.IsNearlyZero())
	{
		const FRotator Current = Chaser->GetActorRotation();
		const FRotator Target(0.f, ToPlayer.Rotation().Yaw, 0.f);
		Chaser->SetActorRotation(FMath::RInterpTo(Current, Target, DeltaSeconds, ChaserFaceTurnSpeed));
	}
}

// ============================================================
// 잡힘 → 처음부터
// ============================================================

void ALCOEndlessCorridorChase::HandleCaught()
{
	Phase = EPhase::CaughtResetting;

	GetWorldTimerManager().ClearTimer(FootstepTimer);
	StopChaserMove();

	ACharacter* Player = GetPlayer();
	APlayerController* PC = Player ? Player->GetController<APlayerController>() : nullptr;
	if (PC)
	{
		if (!bMoveInputIgnored)
		{
			PC->SetIgnoreMoveInput(true);
			bMoveInputIgnored = true;
		}

		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, CaughtFadeDuration, FLinearColor::Black, true, true);
		}
	}

	if (bFocusChaserOnCaught && ViewFocus && IsValid(Chaser))
	{
		ViewFocus->StartFocus(Chaser, 0.f);
	}

	OnPlayerCaught();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Caught at loop %d"), *GetName(), LoopCount);

	GetWorldTimerManager().SetTimer(ResetTimer, this, &ThisClass::ResetAfterCaught, FMath::Max(CaughtResetDelay, 0.01f), false);
}

void ALCOEndlessCorridorChase::ResetAfterCaught()
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	StopChaseMusic();

	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	bChaserWaiting = false;
	bChaserWaitArrived = false;
	ApplyInitialState();

	ACharacter* Player = GetPlayer();
	if (Player)
	{
		Player->SetActorLocation(GetActorTransform().TransformPosition(PlayerStartLocation), false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Movement = Player->GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
		}

		if (ALCOPlayerCharacter* LCOPlayer = Cast<ALCOPlayerCharacter>(Player))
		{
			LCOPlayer->SetStamina(LCOPlayer->GetMaxStamina());
		}

		if (APlayerController* PC = Player->GetController<APlayerController>())
		{
			PC->SetControlRotation(GetActorRotation());

			if (bMoveInputIgnored)
			{
				PC->SetIgnoreMoveInput(false);
				bMoveInputIgnored = false;
			}

			if (PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->SetGameCameraCutThisFrame();
				PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, CaughtFadeDuration, FLinearColor::Black, true, false);
			}
		}
	}

	Phase = EPhase::Idle;
	RefreshTickEnabled();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOEndlessCorridor] %s: Reset to start"), *GetName());

	// 시작 볼륨 안에서 되살아났으면 바로 다시 시작
	if (Player && IsValid(Chaser) && StartTriggerBox->IsOverlappingActor(Player))
	{
		BeginChase();
	}
}

// ============================================================
// 도우미
// ============================================================

void ALCOEndlessCorridorChase::SetChaserActive(bool bActive)
{
	if (!IsValid(Chaser))
	{
		return;
	}

	Chaser->SetActorHiddenInGame(!bActive);
	Chaser->SetActorEnableCollision(bActive);
	Chaser->SetActorTickEnabled(bActive);

	if (UCharacterMovementComponent* Movement = Chaser->GetCharacterMovement())
	{
		if (bActive)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
		else
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
	}

	// AI 컨트롤러가 없으면 생성 (Auto Possess AI 설정을 빠뜨린 경우)
	if (bActive && !Chaser->GetController())
	{
		Chaser->SpawnDefaultController();
	}

	if (!bActive)
	{
		StopChaserMove();
	}
}

void ALCOEndlessCorridorChase::StopChaserMove() const
{
	if (!IsValid(Chaser))
	{
		return;
	}

	if (AAIController* AI = Cast<AAIController>(Chaser->GetController()))
	{
		AI->StopMovement();
	}

	if (UCharacterMovementComponent* Movement = Chaser->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void ALCOEndlessCorridorChase::StopChaseMusic(float FadeOutSeconds)
{
	UAudioComponent* Audio = ChaseMusicComponent;
	ChaseMusicComponent = nullptr;

	if (!IsValid(Audio))
	{
		return;
	}

	if (FadeOutSeconds > 0.f)
	{
		Audio->FadeOut(FadeOutSeconds, 0.f);
	}
	else
	{
		Audio->Stop();
	}
}

void ALCOEndlessCorridorChase::PlayChaseFootstep()
{
	if ((Phase != EPhase::Chasing && Phase != EPhase::Escaping) || !IsValid(Chaser) || !ChaseFootstepSound)
	{
		GetWorldTimerManager().ClearTimer(FootstepTimer);
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(this, ChaseFootstepSound, Chaser->GetActorLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
}

void ALCOEndlessCorridorChase::RefreshTickEnabled()
{
	const bool bNeedTick = Phase == EPhase::Chasing || Phase == EPhase::Escaping
		|| (Phase == EPhase::Cleared && bChaserWaiting && IsValid(Chaser))
		|| !FMath::IsNearlyEqual(DoorAlpha, DoorTargetAlpha);
	if (IsActorTickEnabled() != bNeedTick)
	{
		SetActorTickEnabled(bNeedTick);
	}
}

ACharacter* ALCOEndlessCorridorChase::GetPlayer() const
{
	return UGameplayStatics::GetPlayerCharacter(this, 0);
}

float ALCOEndlessCorridorChase::GetLocalX(const FVector& WorldLocation) const
{
	return GetActorTransform().InverseTransformPosition(WorldLocation).X;
}

void ALCOEndlessCorridorChase::SetActorsRevealed(const TArray<TObjectPtr<AActor>>& Actors, bool bRevealed)
{
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			Actor->SetActorHiddenInGame(!bRevealed);
			Actor->SetActorEnableCollision(bRevealed);
		}
	}
}

void ALCOEndlessCorridorChase::SetLightActorsOn(const TArray<TObjectPtr<AActor>>& Actors, bool bOn)
{
	for (AActor* Actor : Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		Actor->SetActorHiddenInGame(!bOn);

		TArray<ULightComponent*> Lights;
		Actor->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* Light : Lights)
		{
			Light->SetCastShadows(false);
			Light->SetVisibility(bOn);
		}
	}
}
