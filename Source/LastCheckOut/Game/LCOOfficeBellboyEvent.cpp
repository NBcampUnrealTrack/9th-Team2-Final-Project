#include "Game/LCOOfficeBellboyEvent.h"
#include "LastCheckOut.h"
#include "Core/LCOAudio.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Game/LCOGameMode.h"
#include "Game/LCOViewFocusComponent.h"
#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOOpenableBase.h"
#include "NPC/LCONPCBase.h"
#include "Player/LCOPlayerCharacter.h"
#include "Save/LCOSaveManager.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/LODSyncComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

// ---------- 화면 흔들림 ----------

bool ULCOOfficeChargeShake::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Elapsed += DeltaTime;
	KickAmount = FMath::FInterpTo(KickAmount, 0.f, DeltaTime, 9.f);
	const float Amount = Strength + KickAmount;
	if (Amount <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	// 빠르고 불규칙한 떨림 (노이즈 두 겹)
	const float T = Elapsed * 23.f;
	const FRotator Jitter(
		(FMath::PerlinNoise1D(T) * 2.2f + FMath::PerlinNoise1D(T * 2.7f + 11.f)) * Amount,
		(FMath::PerlinNoise1D(T + 37.f) * 1.8f + FMath::PerlinNoise1D(T * 3.1f + 5.f)) * Amount,
		FMath::PerlinNoise1D(T + 71.f) * 2.6f * Amount);
	InOutPOV.Rotation += Jitter;
	InOutPOV.Location += InOutPOV.Rotation.RotateVector(
		FVector(0.f, FMath::PerlinNoise1D(T + 13.f), FMath::PerlinNoise1D(T + 29.f)) * 3.f * Amount);
	return false;
}

void ULCOOfficeChargeShake::RemoveFromCamera()
{
	if (CameraOwner)
	{
		CameraOwner->RemoveCameraModifier(this);
	}
}

// ---------- 이벤트 ----------

ALCOOfficeBellboyEvent::ALCOOfficeBellboyEvent()
{
	PrimaryActorTick.bCanEverTick = true;

	RoomBox = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomBox"));
	SetRootComponent(RoomBox);
	RoomBox->SetBoxExtent(FVector(705.f, 500.f, 150.f));
	RoomBox->SetCollisionProfileName(TEXT("Trigger"));
	RoomBox->ShapeColor = FColor::Red;
	RoomBox->SetHiddenInGame(true);

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));

	FaceLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FaceLight"));
	FaceLight->SetupAttachment(RoomBox);
	FaceLight->SetMobility(EComponentMobility::Movable);
	FaceLight->SetUsingAbsoluteLocation(true);
	FaceLight->SetIntensityUnits(ELightUnits::Candelas);
	FaceLight->SetIntensity(0.f);
	FaceLight->SetAttenuationRadius(150.f);
	FaceLight->SetCastShadows(false);
	FaceLight->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<USoundBase> Footstep(TEXT("/Game/Audio/SFX/Footstep/SCue_Footstep_Wood.SCue_Footstep_Wood"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DoorClose(TEXT("/Game/Audio/SFX/Door/SFX_Metal_Door_Close.SFX_Metal_Door_Close"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DoorLock(TEXT("/Game/Audio/SFX/Door/SFX_Door_Unlock.SFX_Door_Unlock"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Slam(TEXT("/Game/Audio/SFX/Piano/SFX_Piano_Slam.SFX_Piano_Slam"));
	static ConstructorHelpers::FObjectFinder<USoundBase> CatchHit(TEXT("/Game/Audio/SFX/Ending/SFX_Ending_Impact.SFX_Ending_Impact"));
	FootstepSound = Footstep.Object;
	DoorLockSound = DoorLock.Object;
	ChargeStingerSound = Slam.Object;
	CatchSound = CatchHit.Object;
	EscapeSlamSound = DoorClose.Object;
}

void ALCOOfficeBellboyEvent::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(Bellboy))
	{
		HomeLocation = Bellboy->GetActorLocation();
		if (ULODSyncComponent* Sync = Bellboy->FindComponentByClass<ULODSyncComponent>())
		{
			// Map only the existing Hair component to its lower-detail cards. Face and body keep their mappings.
			if (FLODMappingData* Hair = Sync->CustomLODMapping.Find(TEXT("Hair")); Hair && !Hair->Mapping.IsEmpty())
			{
				Hair->Mapping.Init(3, Hair->Mapping.Num());
				Sync->RefreshSyncComponents();
			}
		}
	}
	else
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOOfficeBellboy] %s: Bellboy is not set"), *GetName());
	}

	if (bEscaped)
	{
		ApplyEscapedDoor(true);
	}
	if (bCompleted)
	{
		Finish();
		return;
	}

	ApproachDoor = FindDoor(PointWorld(DoorEntryPoint));
	SetBellboyActive(false);
}

void ALCOOfficeBellboyEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SequenceTimer);
	GetWorldTimerManager().ClearAllTimersForObject(this);
	ApplyEscapedDoor(false);
	if (ULCODialogueSubsystem* Dialogue = BoundDialogue.Get())
	{
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}
	BoundDialogue.Reset();
	ClearShake();
	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}
	Super::EndPlay(EndPlayReason);
}

void ALCOOfficeBellboyEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PhaseElapsed += DeltaSeconds;
	if (!IsValid(Bellboy))
	{
		return;
	}

	const bool bWatchingOrReturning = Phase == EPhase::Staring || Phase == EPhase::Returning;
	const float FirstExitDistance = FirstDoorApproachDistance + FMath::Max(0.f, LeaveMargin - ReturnMargin);
	const bool bShouldLeave = bWatchingOrReturning && (bEntrySeen
		? !IsPlayerInRoom(LeaveMargin)
		: !IsPlayerInRoom() && !IsNearOpenEntry(FirstExitDistance));
	switch (Phase)
	{
	case EPhase::Staring:
		if (bShouldLeave)
		{
			BeginLeave();
			break;
		}
		if (!bEntrySeen && IsPlayerInRoom())
		{
			BeginEntryTalk();
			break;
		}
		TickWatch(DeltaSeconds);
		if (ShouldStartRun())
		{
			BeginRun();
		}
		break;
	case EPhase::Leaving:
	case EPhase::Away:
		if (bEntrySeen ? IsPlayerInRoom(ReturnMargin) : IsNearOpenEntry(FirstDoorApproachDistance))
		{
			BeginReturn(Phase == EPhase::Away);
		}
		else if (Phase == EPhase::Leaving && MoveBellboyToward(PointWorld(AwayPoint), 15.f))
		{
			SetBellboyActive(false);
			Phase = EPhase::Away;
		}
		break;
	case EPhase::Returning:
		if (bShouldLeave)
		{
			BeginLeave();
		}
		else if (MoveBellboyToward(HomeLocation, 10.f))
		{
			ArriveHome();
		}
		break;
	case EPhase::EntryTalk:
		if (const ACharacter* Player = GetPlayer())
		{
			FaceBellboy(Player->GetActorLocation(), DeltaSeconds, StareTurnSpeed);
		}
		break;
	case EPhase::Running:
		if (MoveBellboyToward(PointWorld(RunEndPoint), 60.f) || PhaseElapsed >= MaxRunTime)
		{
			EndRun();
		}
		break;
	case EPhase::Waiting:
		// 10초 안에 방을 나가면 바로 문이 쾅 닫힘 (문짝에 걸리지 않게 문턱을 조금 지난 뒤)
		if (GetPlayer() && !IsPlayerInRoom(EscapeClearDistance))
		{
			PlayerEscaped();
		}
		break;
	case EPhase::Walking:
		if (MoveBellboyToward(PointWorld(DoorEntryPoint), 25.f) || PhaseElapsed >= 4.f)
		{
			ArriveDoor();
		}
		break;
	case EPhase::WalkIn:
		if (MoveBellboyToward(PointWorld(DoorInsidePoint), 20.f) || PhaseElapsed >= 3.f)
		{
			// 들어와서 문 쪽으로 돌아섬 → 문을 닫음
			GetWorldTimerManager().ClearTimer(StepTimer);
			StopBellboy();
			Phase = EPhase::ClosingDoor;
			PhaseElapsed = 0.f;
			GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::CloseDoor, CloseDelaySeconds, false);
		}
		break;
	case EPhase::ClosingDoor:
		FaceBellboy(ActiveDoor.IsValid() ? ActiveDoor->GetActorLocation() : PointWorld(DoorEntryPoint), DeltaSeconds, 6.f);
		break;
	case EPhase::Talking:
		if (const ACharacter* Player = GetPlayer())
		{
			FaceBellboy(Player->GetActorLocation(), DeltaSeconds, 4.f);
		}
		break;
	case EPhase::Dead:
		{
			// 카메라 바로 앞 (얼굴 높이를 카메라에 맞춤)
			FVector Face = CatchCameraLocation;
			const FVector Head = GetBellboyHead();
			const FVector Away = (FVector(Head.X, Head.Y, Face.Z) - Face).GetSafeNormal2D();
			const FVector GoalHead = Face + (Away.IsNearlyZero() ? Bellboy->GetActorForwardVector() : Away) * CatchFaceDistance;
			const FVector NewHead = FMath::VInterpTo(Head, GoalHead, DeltaSeconds, 14.f);
			Bellboy->SetActorLocation(Bellboy->GetActorLocation() + (NewHead - Head), false, nullptr, ETeleportType::TeleportPhysics);
			FaceBellboy(Face, DeltaSeconds, 30.f);

			// 얼굴 조명: 카메라와 얼굴 사이, 살짝 위
			if (FaceLight->IsVisible())
			{
				FaceLight->SetWorldLocation(FMath::Lerp(Face, NewHead, 0.35f) + FVector(0.f, 0.f, 12.f));
			}
		}
		break;
	case EPhase::Charging:
		TickCharge(DeltaSeconds);
		break;
	default:
		break;
	}
}

// ---------- 창밖에서 지켜보기 ----------

void ALCOOfficeBellboyEvent::TickWatch(float DeltaSeconds)
{
	ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	// 머리는 NPC 공통 시선(SetHeadLookTarget)이 따라가고, 몸은 천천히 따라 돎
	SetBellboyHeadLook(Player);
	if (BodyTurnSpeed > 0.f)
	{
		FaceBellboy(Player->GetActorLocation(), DeltaSeconds, BodyTurnSpeed);
	}
}

// ---------- 입장 ----------

bool ALCOOfficeBellboyEvent::IsNearOpenEntry(float Distance) const
{
	const ALCOOpenableBase* Entry = ApproachDoor.Get();
	const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetPlayer());
	if (!Entry || !Entry->IsOpen() || !Player)
	{
		return false;
	}

	const FVector EntryPoint = PointWorld(DoorEntryPoint);
	const FVector InsidePoint = PointWorld(DoorInsidePoint);
	const FVector Location = Player->GetActorLocation();
	return FMath::Abs(Location.Z - EntryPoint.Z) < 200.f
		&& FMath::PointDistToSegmentSquared(
			FVector(Location.X, Location.Y, 0.f),
			FVector(EntryPoint.X, EntryPoint.Y, 0.f),
			FVector(InsidePoint.X, InsidePoint.Y, 0.f)) <= FMath::Square(Distance);
}

void ALCOOfficeBellboyEvent::BeginEntryTalk()
{
	bEntrySeen = true;
	if (UGameInstance* Instance = GetGameInstance())
	{
		if (ULCOSaveManager* Saves = Instance->GetSubsystem<ULCOSaveManager>())
		{
			Saves->SaveCheckpoint();
		}
	}

	Phase = EPhase::EntryTalk;
	ViewFocus->ZoomFOV = 0.f;
	ViewFocus->StartFocus(Bellboy, 0.f);
	// 창가에 도착하고 플레이어가 방에 들어온 뒤에만 첫 대사를 시작.
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartEntryTalk);
}

void ALCOOfficeBellboyEvent::StartEntryTalk()
{
	if (!StartTalk(EntryNode))
	{
		ViewFocus->StopFocus();
		Phase = EPhase::Staring;
	}
}

// ---------- 창가 쪽 라인 ----------

bool ALCOOfficeBellboyEvent::ShouldStartRun() const
{
	const ACharacter* Player = GetPlayer();
	if (!bEntrySeen || !Player || !IsPlayerInRoom())
	{
		return false;
	}
	// 라인을 넘어 창가 쪽으로 왔는지 (이 액터 기준 X)
	if (GetActorTransform().InverseTransformPosition(Player->GetActorLocation()).X > RunTriggerLine.X)
	{
		return false;
	}
	if (const ULCODialogueSubsystem* Dialogue = GetDialogue(); Dialogue && Dialogue->IsDialogueActive())
	{
		return false;
	}
	// 벨보이 쪽을 보고 있는지
	const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return false;
	}
	const FVector CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector Forward = Controller->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
	const FVector ToBellboy = (Bellboy->GetActorLocation() - CameraLocation).GetSafeNormal2D();
	return FVector::DotProduct(Forward, ToBellboy) >= FMath::Cos(FMath::DegreesToRadians(RunTriggerViewAngle));
}

// ---------- 방을 나가면 걸어가 사라지고, 돌아오면 걸어옴 ----------

void ALCOOfficeBellboyEvent::BeginLeave()
{
	SetBellboyHeadLook(nullptr);
	SetBellboyGhost(true);
	SetBellboySpeed(AwayWalkSpeed, 1.f);
	Phase = EPhase::Leaving;
	PhaseElapsed = 0.f;
}

void ALCOOfficeBellboyEvent::BeginReturn(bool bFromHidden)
{
	if (bFromHidden)
	{
		PlaceBellboy(PointWorld(AwayPoint));
		SetBellboyActive(true);
	}
	SetBellboyGhost(true);
	SetBellboySpeed(AwayWalkSpeed, 1.f);
	Phase = EPhase::Returning;
	PhaseElapsed = 0.f;
}

void ALCOOfficeBellboyEvent::ArriveHome()
{
	SetBellboyGhost(false);
	StopBellboy();
	Bellboy->SetActorLocation(HomeLocation, false, nullptr, ETeleportType::TeleportPhysics);
	SetBellboyHeadLook(GetPlayer());
	Phase = EPhase::Staring;
}

// ---------- 뛰어가서 사라짐 ----------

void ALCOOfficeBellboyEvent::BeginRun()
{
	if (!IsValid(Bellboy))
	{
		Finish();
		return;
	}

	// 사망 후 다시 하기는 여기서부터 (회의 테이블 앞)
	if (UGameInstance* Instance = GetGameInstance())
	{
		if (ULCOSaveManager* Saves = Instance->GetSubsystem<ULCOSaveManager>())
		{
			Saves->CaptureEndingCheckpoint();
		}
		if (ULCOStorySubsystem* Story = Instance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->SetStateFlag(LCOStoryIDs::OfficeBellboySeen);
		}
	}

	Phase = EPhase::Running;
	PhaseElapsed = 0.f;
	SetBellboyHeadLook(nullptr);
	SetBellboySpeed(RunSpeed, 1.f);
	ViewFocus->ZoomFOV = 0.f;
	ViewFocus->StartFocus(Bellboy, 0.f);

	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Run"), *GetName());
}

void ALCOOfficeBellboyEvent::EndRun()
{
	SetBellboyActive(false);
	ViewFocus->StopFocus();
	Phase = EPhase::RunTalk;
	if (!StartTalk(RunNode))
	{
		Phase = EPhase::Waiting;
		GetWorldTimerManager().SetTimer(EscapeTimer, this, &ThisClass::EscapeTimeUp, EscapeSeconds, false);
	}
}

// ---------- 10초 뒤: 복도에서 걸어와 문을 잠금 ----------

void ALCOOfficeBellboyEvent::EscapeTimeUp()
{
	if (!GetPlayer() || !IsValid(Bellboy))
	{
		Finish();
		return;
	}
	if (!IsPlayerInRoom())
	{
		PlayerEscaped();
		return;
	}

	ActiveDoor = FindDoor(PointWorld(DoorEntryPoint));

	// 이동 / 시점을 문 쪽으로 고정
	ViewFocus->TurnSpeed = 3.f;
	ViewFocus->ZoomFOV = 0.f;
	ViewFocus->StartFocus(ActiveDoor.IsValid() ? static_cast<AActor*>(ActiveDoor.Get()) : Bellboy.Get(), 0.f);

	// 문 오른쪽 복도에서 천천히 걸어옴 (복도 물건에 걸리지 않게 충돌 없이)
	PlaceBellboy(PointWorld(WalkStartPoint));
	SetBellboyActive(true);
	SetBellboyGhost(true);
	SetBellboySpeed(WalkSpeed, 1.f);

	Phase = EPhase::Walking;
	PhaseElapsed = 0.f;
	GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::PlayFootstep, WalkStepInterval, true, 0.15f);

	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Walking to door (%s)"), *GetName(), *GetNameSafe(ActiveDoor.Get()));
}

void ALCOOfficeBellboyEvent::ArriveDoor()
{
	GetWorldTimerManager().ClearTimer(StepTimer);
	StopBellboy();
	const FVector EntryLocation = PointWorld(DoorEntryPoint);
	if (FVector::Dist2D(Bellboy->GetActorLocation(), EntryLocation) > 80.f)
	{
		PlaceBellboy(EntryLocation);
	}
	FaceBellboy(PointWorld(DoorInsidePoint), 0.f, 0.f);

	Phase = EPhase::OpeningDoor;
	PhaseElapsed = 0.f;
	ALCOOpenableBase* EntryDoor = ActiveDoor.Get();
	if (EntryDoor && !EntryDoor->IsOpen())
	{
		// 닫혀 있으면 (잠겨 있어도) 천천히 열고 들어옴
		EntryDoor->Unlock();
		EntryDoor->Open();
		GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::BeginWalkIn, DoorOpenWaitSeconds, false);
	}
	else
	{
		GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::BeginWalkIn, 0.35f, false);
	}
}

void ALCOOfficeBellboyEvent::BeginWalkIn()
{
	Phase = EPhase::WalkIn;
	PhaseElapsed = 0.f;
	SetBellboySpeed(WalkSpeed, 1.f);
	// 문간에 나타나면 시점이 벨보이를 따라감
	ViewFocus->StartFocus(Bellboy, 0.f);
	GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::PlayFootstep, WalkStepInterval, true, 0.f);
}

void ALCOOfficeBellboyEvent::CloseDoor()
{
	if (ALCOOpenableBase* EntryDoor = ActiveDoor.Get())
	{
		EntryDoor->Unlock();
		EntryDoor->Close();
	}
	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::LockDoor, LockDelaySeconds, false);
}

void ALCOOfficeBellboyEvent::LockDoor()
{
	if (ALCOOpenableBase* EntryDoor = ActiveDoor.Get())
	{
		EntryDoor->Lock();
	}
	PlayDoorSound(DoorLockSound, 1.5f);
	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::SayCaughtLine, TalkDelaySeconds, false);
}

void ALCOOfficeBellboyEvent::SayCaughtLine()
{
	Phase = EPhase::Talking;
	PhaseElapsed = 0.f;
	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->StartPassiveDialogue(DialogueID, CaughtNode, CaughtLineSeconds);
	}
	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::BeginCharge, CaughtLineSeconds + 0.2f, false);
}

// ---------- 돌진 ----------

void ALCOOfficeBellboyEvent::BeginCharge()
{
	const ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}

	// 문 안쪽 → 가운데 통로(이 액터의 Y줄) → 플레이어
	const FVector Inside = PointWorld(DoorInsidePoint);
	const FVector Center = GetActorLocation();
	const FVector PlayerLocation = Player->GetActorLocation();
	ChargePath.Reset();
	if (FMath::Abs(PlayerLocation.Y - Center.Y) > 90.f || FMath::Abs(Inside.Y - Center.Y) > 90.f)
	{
		ChargePath.Add(FVector(Inside.X - 80.f, Center.Y, Inside.Z));
		ChargePath.Add(FVector(PlayerLocation.X, Center.Y, Inside.Z));
	}

	Phase = EPhase::Charging;
	PhaseElapsed = 0.f;
	// 충돌 없이 직접 이동 (구석에서 책상 / 벽에 끼어 튕겨 나가지 않게)
	SetBellboyGhost(true);
	SetBellboySpeed(ChargeSpeed, ChargeAnimRate);

	if (ChargeStingerSound)
	{
		LCOAudio::PlayGameplaySound2D(this, ChargeStingerSound, 1.f);
	}
	SetShake(0.1f, 1.f);
	StartFlicker();

	ViewFocus->TurnSpeed = 10.f;
	ViewFocus->ZoomSpeed = 4.f;
	ViewFocus->ZoomFOV = ChargeZoomFOV;
	ViewFocus->StartFocus(Bellboy, 0.f);
	GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::PlayFootstep, ChargeStepInterval, true, 0.f);

	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Charge (%d waypoints) from %s to player %s"), *GetName(), ChargePath.Num(),
		*Bellboy->GetActorLocation().ToCompactString(), *PlayerLocation.ToCompactString());
}

void ALCOOfficeBellboyEvent::TickCharge(float DeltaSeconds)
{
	ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}

	const FVector PlayerLocation = Player->GetActorLocation();
	const float Distance = FVector::Dist2D(Bellboy->GetActorLocation(), PlayerLocation);
	if (Distance <= CatchDistance)
	{
		Catch();
		return;
	}

	// 가까워질수록 더 흔들림
	SetShake(FMath::GetMappedRangeValueClamped(FVector2f(900.f, 150.f), FVector2f(0.1f, 0.5f), Distance));

	// 다음 지점을 지나쳤으면 건너뜀 (플레이어가 더 가까우면 곧장)
	while (ChargePath.Num() > 0
		&& (FVector::Dist2D(Bellboy->GetActorLocation(), ChargePath[0]) <= 60.f || Distance < FVector::Dist2D(Bellboy->GetActorLocation(), ChargePath[0])))
	{
		ChargePath.RemoveAt(0);
	}
	MoveBellboyToward(ChargePath.Num() > 0 ? ChargePath[0] : PlayerLocation, 0.f);

	// 안전장치: 너무 오래 걸리면 바로 잡음
	if (PhaseElapsed >= 3.5f)
	{
		Catch();
	}
}

void ALCOOfficeBellboyEvent::Catch()
{
	Phase = EPhase::Dead;
	PhaseElapsed = 0.f;
	GetWorldTimerManager().ClearTimer(StepTimer);
	StopBellboy();
	SetBellboyGhost(true);
	SetBellboySpeed(0.f, 0.6f);

	// 얼굴이 카메라 바로 앞으로 들이닥침: 먼저 카메라 앞 CatchStartDistance에 세우고 Tick에서 CatchFaceDistance까지 보간
	// (구석 / 벽 너머 등 어디서 잡혀도 항상 화면 앞에 나오게)
	FVector CameraForward = FVector::ForwardVector;
	CatchCameraLocation = GetPlayer() ? GetPlayer()->GetActorLocation() : Bellboy->GetActorLocation();
	if (const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (Controller->PlayerCameraManager)
		{
			CatchCameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
			CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
		}
	}
	FVector Direction = (Bellboy->GetActorLocation() - CatchCameraLocation).GetSafeNormal2D();
	if (Direction.IsNearlyZero() || FVector::DotProduct(Direction, CameraForward) < 0.5f)
	{
		Direction = CameraForward.IsNearlyZero() ? FVector::ForwardVector : CameraForward;
	}
	Bellboy->SetActorRotation((-Direction).Rotation());
	const FVector HeadOffset = GetBellboyHead() - Bellboy->GetActorLocation();
	Bellboy->SetActorLocation(CatchCameraLocation + Direction * CatchStartDistance - HeadOffset, false, nullptr, ETeleportType::TeleportPhysics);

	ViewFocus->TurnSpeed = 30.f;
	ViewFocus->ZoomSpeed = CatchZoomSpeed;
	ViewFocus->ZoomFOV = CatchZoomFOV;

	if (FaceLightIntensity > 0.f)
	{
		FaceLight->SetLightColor(FaceLightColor);
		FaceLight->SetIntensity(FaceLightIntensity);
		FaceLight->SetWorldLocation(FMath::Lerp(CatchCameraLocation, GetBellboyHead(), 0.35f) + FVector(0.f, 0.f, 12.f));
		FaceLight->SetVisibility(true);
	}
	ViewFocus->StartFocus(Bellboy, 0.f);

	if (CatchSound)
	{
		LCOAudio::PlayGameplaySound2D(this, CatchSound, 1.6f);
	}
	SetShake(0.7f, 3.f);
	StopFlicker(!bLightsOffOnCatch);
	if (bLightsOffOnCatch)
	{
		for (const FFlickerLight& Entry : FlickerLights)
		{
			if (ULightComponent* Light = Entry.Light.Get())
			{
				Light->SetIntensity(0.f);
			}
		}
	}

	GetWorldTimerManager().SetTimer(SequenceTimer, [this]()
	{
		SetActorTickEnabled(false);
		if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (Controller->PlayerCameraManager)
			{
				Controller->PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeSeconds, FLinearColor::Black, true, true);
			}
		}
		GetWorldTimerManager().SetTimer(EndingTimer, this, &ThisClass::ShowDeathScreen, FMath::Max(FadeSeconds, 0.01f), false);
	}, FMath::Max(CatchHoldSeconds, 0.01f), false);

	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Caught (camera %s, bellboy %s, head offset %s)"), *GetName(),
		*CatchCameraLocation.ToCompactString(), *Bellboy->GetActorLocation().ToCompactString(), *HeadOffset.ToCompactString());
}

void ALCOOfficeBellboyEvent::ShowDeathScreen()
{
	ClearShake();
	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->StopPassiveDialogue();
	}
	if (ALCOGameMode* GameMode = GetWorld()->GetAuthGameMode<ALCOGameMode>())
	{
		GameMode->ShowDeathScreen(LCOStoryIDs::OfficeBellboy, HoldBlackSeconds);
	}
}

// ---------- 탈출: 문이 쾅 닫힘 ----------

void ALCOOfficeBellboyEvent::SlamDoorOnEscape()
{
	ActiveDoor = FindDoor(PointWorld(DoorEntryPoint));
	bool bWasOpen = false;
	if (ALCOOpenableBase* EntryDoor = ActiveDoor.Get())
	{
		bWasOpen = EntryDoor->IsOpen();
		if (bWasOpen)
		{
			// 닫히는 소리는 문 BP가 다 닫힌 순간에 냄
			EntryDoor->Unlock();
			EntryDoor->Close();
		}
	}
	if (bLockDoorOnEscape)
	{
		bEscaped = true;
		ApplyEscapedDoor(true);
	}
	if (!bWasOpen)
	{
		// 문이 이미 닫혀 있으면 안쪽에서 무언가 부딪힌 것처럼 쾅
		PlayDoorSound(EscapeSlamSound, 1.6f);
		SetShake(0.f, 1.2f);
	}
	if (bLockDoorOnEscape)
	{
		FTimerHandle LockTimer;
		GetWorldTimerManager().SetTimer(LockTimer, this, &ThisClass::PlayEscapeLockSound, FMath::Max(bWasOpen ? EscapeLockSoundDelay : 0.4f, 0.01f), false);
	}

	if (!EscapeNode.IsNone())
	{
		GetWorldTimerManager().SetTimer(EscapeLineTimer, this, &ThisClass::SayEscapeLine, FMath::Max(EscapeLineDelay, 0.01f), false);
	}
}

void ALCOOfficeBellboyEvent::PlayEscapeLockSound()
{
	PlayDoorSound(DoorLockSound, 1.4f);
}

void ALCOOfficeBellboyEvent::SayEscapeLine()
{
	ClearShake();
	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		if (Dialogue->IsDialogueActive())
		{
			GetWorldTimerManager().SetTimer(EscapeLineTimer, this, &ThisClass::SayEscapeLine, 0.2f, false);
			return;
		}
		Dialogue->StartPassiveDialogueWithInputLock(DialogueID, EscapeNode, EscapeLineSeconds, ELCOPassiveDialogueInputLock::Gameplay);
	}
}

void ALCOOfficeBellboyEvent::ApplyEscapedDoor(bool bBind)
{
	ALCOOpenableBase* EntryDoor = ActiveDoor.IsValid() ? ActiveDoor.Get() : FindDoor(PointWorld(DoorEntryPoint));
	if (!EntryDoor)
	{
		return;
	}
	ActiveDoor = EntryDoor;

	if (bBind)
	{
		// 열쇠로도 열리지 않음
		EntryDoor->SetRequiredItem(NAME_None, false);
		if (EntryDoor->IsOpen())
		{
			EntryDoor->Close();
		}
		EntryDoor->Lock();
	}

	TArray<ULCOInteractComponent*> Components;
	EntryDoor->GetComponents(Components);
	for (ULCOInteractComponent* Component : Components)
	{
		if (bBind)
		{
			Component->OnInteracted.AddUniqueDynamic(this, &ThisClass::HandleLockedDoorInteracted);
		}
		else
		{
			Component->OnInteracted.RemoveDynamic(this, &ThisClass::HandleLockedDoorInteracted);
		}
	}
}

void ALCOOfficeBellboyEvent::HandleLockedDoorInteracted(ULCOInteractComponent* Component, AActor* Interactor)
{
	const ALCOOpenableBase* EntryDoor = ActiveDoor.Get();
	if (!bEscaped || !EntryDoor || !EntryDoor->IsLocked() || DoorLockedNode.IsNone()
		|| !Cast<ALCOPlayerCharacter>(Interactor) || GetWorldTimerManager().IsTimerActive(EscapeLineTimer))
	{
		return;
	}

	UGameInstance* Instance = GetGameInstance();
	ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story || Story->HasStateFlag(LCOStoryIDs::OfficeWrongKeyLineShown))
	{
		return;
	}

	if (ULCODialogueSubsystem* Dialogue = GetDialogue();
		Dialogue && !Dialogue->IsDialogueActive()
		&& Dialogue->StartPassiveDialogueWithInputLock(DialogueID, DoorLockedNode, DoorLockedLineSeconds, ELCOPassiveDialogueInputLock::Movement))
	{
		Story->SetStateFlag(LCOStoryIDs::OfficeWrongKeyLineShown);
	}
}

// ---------- 조명 깜빡임 ----------

void ALCOOfficeBellboyEvent::StartFlicker()
{
	StopFlicker(true);
	if (!bFlickerLights)
	{
		return;
	}

	// 방 안 조명 (다른 레벨 인스턴스의 조명도 위치로 찾음)
	const FTransform BoxTransform = RoomBox->GetComponentTransform();
	const FVector Extent = RoomBox->GetUnscaledBoxExtent();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TArray<ULightComponent*> Lights;
		It->GetComponents(Lights);
		for (ULightComponent* Light : Lights)
		{
			if (!Light || Light == FaceLight || Light->Mobility == EComponentMobility::Static || !Light->IsVisible())
			{
				continue;
			}
			const FVector Local = BoxTransform.InverseTransformPosition(Light->GetComponentLocation());
			if (FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y
				&& Local.Z >= -Extent.Z && Local.Z <= Extent.Z + FlickerExtraHeight)
			{
				FlickerLights.Add({Light, Light->Intensity});
			}
		}
	}
	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Flicker %d lights"), *GetName(), FlickerLights.Num());
	StepFlicker();
}

void ALCOOfficeBellboyEvent::StepFlicker()
{
	for (const FFlickerLight& Entry : FlickerLights)
	{
		if (ULightComponent* Light = Entry.Light.Get())
		{
			const bool bOn = FMath::FRand() < FlickerOnChance;
			Light->SetIntensity(bOn ? Entry.Intensity * FMath::FRandRange(0.6f, 1.f) : Entry.Intensity * FMath::FRandRange(0.f, 0.08f));
		}
	}
	const float Next = FMath::FRandRange(FMath::Min(FlickerInterval.X, FlickerInterval.Y), FMath::Max(FlickerInterval.X, FlickerInterval.Y));
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::StepFlicker, FMath::Max(Next, 0.01f), false);
}

void ALCOOfficeBellboyEvent::StopFlicker(bool bRestore)
{
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	if (bRestore)
	{
		for (const FFlickerLight& Entry : FlickerLights)
		{
			if (ULightComponent* Light = Entry.Light.Get())
			{
				Light->SetIntensity(Entry.Intensity);
			}
		}
		FlickerLights.Reset();
	}
}

void ALCOOfficeBellboyEvent::Finish()
{
	bCompleted = true;
	Phase = EPhase::Done;
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(EscapeTimer);
	GetWorldTimerManager().ClearTimer(StepTimer);
	GetWorldTimerManager().ClearTimer(SequenceTimer);
	SetBellboyActive(false);
	ClearShake();
	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}
}

void ALCOOfficeBellboyEvent::PlayFootstep()
{
	if (!FootstepSound || !IsValid(Bellboy))
	{
		return;
	}
	const bool bCharging = Phase == EPhase::Charging;
	UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, Bellboy->GetActorLocation() - FVector(0.f, 0.f, 80.f),
		bCharging ? 1.9f : 1.5f, bCharging ? FMath::FRandRange(0.95f, 1.15f) : FMath::FRandRange(0.8f, 0.9f));
	if (bCharging)
	{
		SetShake(Shake.IsValid() ? Shake->Strength : 0.f, 0.35f);
	}
}

void ALCOOfficeBellboyEvent::StopBellboy()
{
	if (UCharacterMovementComponent* Movement = Bellboy->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void ALCOOfficeBellboyEvent::PlayDoorSound(USoundBase* Sound, float Volume) const
{
	if (!Sound)
	{
		return;
	}
	const FVector Location = ActiveDoor.IsValid() ? ActiveDoor->GetActorLocation() : PointWorld(DoorEntryPoint);
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume);
}

FVector ALCOOfficeBellboyEvent::GetBellboyHead() const
{
	if (const USkeletalMeshComponent* Mesh = Bellboy->GetMesh(); Mesh && Mesh->DoesSocketExist(TEXT("head")))
	{
		return Mesh->GetSocketLocation(TEXT("head"));
	}
	return Bellboy->GetActorLocation() + FVector(0.f, 0.f, Bellboy->BaseEyeHeight);
}

void ALCOOfficeBellboyEvent::SetBellboyHeadLook(AActor* Target)
{
	if (ALCONPCBase* NPC = Cast<ALCONPCBase>(Bellboy.Get()))
	{
		if (Target)
		{
			NPC->SetHeadLookTarget(Target);
		}
		else
		{
			NPC->ClearHeadLookTarget();
		}
	}
}

// ---------- 대화 ----------

bool ALCOOfficeBellboyEvent::StartTalk(FName Node)
{
	ULCODialogueSubsystem* Dialogue = GetDialogue();
	if (!Dialogue || Node.IsNone())
	{
		return false;
	}
	BoundDialogue = Dialogue;
	Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	return Dialogue->StartDialogue(DialogueID, Node, GetPlayer());
}

void ALCOOfficeBellboyEvent::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID != DialogueID)
	{
		return;
	}

	switch (Phase)
	{
	case EPhase::EntryTalk:
		ViewFocus->StopFocus();
		Phase = EPhase::Staring;
		break;
	case EPhase::RunTalk:
		Phase = EPhase::Waiting;
		GetWorldTimerManager().SetTimer(EscapeTimer, this, &ThisClass::EscapeTimeUp, EscapeSeconds, false);
		break;
	default:
		break;
	}
}

// ---------- 도우미 ----------

void ALCOOfficeBellboyEvent::SetBellboyActive(bool bActive)
{
	if (!IsValid(Bellboy))
	{
		return;
	}

	Bellboy->SetActorHiddenInGame(!bActive);
	Bellboy->SetActorEnableCollision(bActive);
	Bellboy->SetActorTickEnabled(bActive);
	bGhost = false;
	if (UCharacterMovementComponent* Movement = Bellboy->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		if (bActive)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
		else
		{
			Movement->DisableMovement();
		}
	}
	if (bActive && !Bellboy->GetController())
	{
		Bellboy->SpawnDefaultController();
	}
	if (bActive)
	{
		// NPC 공통 로직이 문을 스스로 열고 닫거나 속도를 바꾸지 않게 (문은 이 이벤트가 직접 다룸)
		for (const TCHAR* Name : {TEXT("bAutoOpenDoors"), TEXT("bAutoCloseDoorsBehind")})
		{
			if (const FBoolProperty* Property = FindFProperty<FBoolProperty>(Bellboy->GetClass(), Name))
			{
				Property->SetPropertyValue_InContainer(Bellboy.Get(), false);
			}
		}
	}
	if (!bActive)
	{
		SetBellboySpeed(0.f, 1.f);
		if (AAIController* AI = Cast<AAIController>(Bellboy->GetController()))
		{
			AI->StopMovement();
		}
	}
}

void ALCOOfficeBellboyEvent::SetBellboyGhost(bool bInGhost)
{
	// 고스트: 충돌 / 물리 이동을 끄고 이 액터가 위치를 직접 옮김 (MoveBellboyToward)
	// 물리 이동은 벽 / 책상에 끼었을 때 밀려나 방 밖으로 튕겨 나갈 수 있음
	bGhost = bInGhost;
	Bellboy->SetActorEnableCollision(!bInGhost);
	if (AAIController* AI = Cast<AAIController>(Bellboy->GetController()))
	{
		AI->StopMovement();
	}
	if (UCharacterMovementComponent* Movement = Bellboy->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->SetMovementMode(bInGhost ? MOVE_None : MOVE_Walking);
	}
}

void ALCOOfficeBellboyEvent::SetBellboySpeed(float Speed, float AnimRate)
{
	if (!IsValid(Bellboy))
	{
		return;
	}
	if (Speed > 0.f)
	{
		BellboySpeed = Speed;
	}
	if (UCharacterMovementComponent* Movement = Bellboy->GetCharacterMovement())
	{
		if (Speed > 0.f)
		{
			Movement->MaxWalkSpeed = Speed;
			Movement->MaxFlySpeed = Speed;
			Movement->MaxAcceleration = FMath::Max(Movement->MaxAcceleration, Speed * 6.f);
		}
	}
	if (USkeletalMeshComponent* Mesh = Bellboy->GetMesh())
	{
		Mesh->GlobalAnimRateScale = AnimRate;
	}
}

bool ALCOOfficeBellboyEvent::MoveBellboyToward(const FVector& Target, float AcceptRadius, bool bFaceMove)
{
	FVector ToTarget = Target - Bellboy->GetActorLocation();
	ToTarget.Z = 0.f;
	if (ToTarget.Size() <= FMath::Max(AcceptRadius, 1.f))
	{
		return true;
	}
	const FVector Direction = ToTarget.GetSafeNormal();
	if (bFaceMove)
	{
		Bellboy->SetActorRotation(Direction.Rotation());
	}
	if (bGhost)
	{
		// 직접 이동 (높이 그대로). 애니메이션은 속도를 보고 걷거나 뛰므로 속도도 같이 넣어 줌
		const float Step = FMath::Min(ToTarget.Size(), BellboySpeed * GetWorld()->GetDeltaSeconds());
		Bellboy->SetActorLocation(Bellboy->GetActorLocation() + Direction * Step, false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Movement = Bellboy->GetCharacterMovement())
		{
			Movement->Velocity = Direction * BellboySpeed;
		}
		return false;
	}
	Bellboy->AddMovementInput(Direction, 1.f, true);
	return false;
}

void ALCOOfficeBellboyEvent::FaceBellboy(const FVector& Target, float DeltaSeconds, float Speed)
{
	if (!IsValid(Bellboy))
	{
		return;
	}
	FVector ToTarget = Target - Bellboy->GetActorLocation();
	ToTarget.Z = 0.f;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const FRotator Goal = ToTarget.Rotation();
	Bellboy->SetActorRotation(Speed > 0.f
		? FMath::RInterpTo(Bellboy->GetActorRotation(), Goal, DeltaSeconds, Speed)
		: Goal);
}

void ALCOOfficeBellboyEvent::PlaceBellboy(const FVector& FootLocation)
{
	if (!IsValid(Bellboy))
	{
		return;
	}
	FVector Location = FootLocation;
	if (const UCapsuleComponent* Capsule = Bellboy->GetCapsuleComponent())
	{
		Location.Z += Capsule->GetScaledCapsuleHalfHeight();
	}
	Bellboy->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
}

void ALCOOfficeBellboyEvent::SetShake(float Strength, float KickAmount)
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOGameSettingsSubsystem* Settings = Instance ? Instance->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
	if (ShakeScale <= 0.f || (Settings && !Settings->IsCameraShakeEnabled()))
	{
		return;
	}
	if (!Shake.IsValid())
	{
		APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
		if (Controller && Controller->PlayerCameraManager)
		{
			Shake = Cast<ULCOOfficeChargeShake>(
				Controller->PlayerCameraManager->AddNewCameraModifier(ULCOOfficeChargeShake::StaticClass()));
		}
	}
	if (ULCOOfficeChargeShake* Modifier = Shake.Get())
	{
		Modifier->Strength = Strength * ShakeScale;
		Modifier->Kick(KickAmount * ShakeScale);
	}
}

void ALCOOfficeBellboyEvent::ClearShake()
{
	if (ULCOOfficeChargeShake* Modifier = Shake.Get())
	{
		Modifier->RemoveFromCamera();
	}
	Shake.Reset();
}

FVector ALCOOfficeBellboyEvent::PointWorld(const FVector& Relative) const
{
	return GetActorTransform().TransformPosition(Relative);
}

ALCOOpenableBase* ALCOOfficeBellboyEvent::FindDoor(const FVector& EntryLocation) const
{
	if (IsValid(Door))
	{
		return Door;
	}

	// Door가 비어 있으면 문 앞 위치에서 가장 가까운 문
	ALCOOpenableBase* Nearest = nullptr;
	float NearestDistSq = FMath::Square(DoorSearchRadius);
	for (TActorIterator<ALCOOpenableBase> It(GetWorld()); It; ++It)
	{
		const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), EntryLocation);
		if (DistSq < NearestDistSq && FMath::Abs(It->GetActorLocation().Z - EntryLocation.Z) < 200.f)
		{
			NearestDistSq = DistSq;
			Nearest = *It;
		}
	}
	return Nearest;
}

void ALCOOfficeBellboyEvent::PlayerEscaped()
{
	if (UGameInstance* Instance = GetGameInstance())
	{
		if (ULCOStorySubsystem* Story = Instance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->SetStateFlag(LCOStoryIDs::OfficeBellboyEscaped);
		}
	}
	UE_LOG(LogLCOCore, Log, TEXT("[LCOOfficeBellboy] %s: Player escaped"), *GetName());
	Finish();
	SlamDoorOnEscape();
}

bool ALCOOfficeBellboyEvent::IsPlayerInRoom(float Margin) const
{
	const ACharacter* Player = GetPlayer();
	if (!Player)
	{
		return false;
	}
	const FVector Local = RoomBox->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation());
	const FVector Extent = RoomBox->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X + Margin && FMath::Abs(Local.Y) <= Extent.Y + Margin && FMath::Abs(Local.Z) <= Extent.Z + Margin;
}

ACharacter* ALCOOfficeBellboyEvent::GetPlayer() const
{
	return UGameplayStatics::GetPlayerCharacter(this, 0);
}

ULCODialogueSubsystem* ALCOOfficeBellboyEvent::GetDialogue() const
{
	const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
}

// ---------- 저장 ----------

FLCOActorSaveState ALCOOfficeBellboyEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bCompleted;
	State.bIsOpen = bEntrySeen;
	State.bIsLocked = bEscaped;
	return State;
}

void ALCOOfficeBellboyEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bEntrySeen = State.bIsOpen;
	bEscaped = State.bIsLocked;
	if (bEscaped && HasActorBegunPlay())
	{
		ApplyEscapedDoor(true);
	}
	if (!State.bIsEnabled)
	{
		// Older saves recorded event completion and the encounter, but had no escape flag.
		if (UGameInstance* Instance = GetGameInstance())
		{
			if (ULCOStorySubsystem* Story = Instance->GetSubsystem<ULCOStorySubsystem>();
				Story && (bEscaped || (bEntrySeen && Story->HasStateFlag(LCOStoryIDs::OfficeBellboySeen))))
			{
				Story->SetStateFlag(LCOStoryIDs::OfficeBellboyEscaped);
			}
		}
		Finish();
	}
}
