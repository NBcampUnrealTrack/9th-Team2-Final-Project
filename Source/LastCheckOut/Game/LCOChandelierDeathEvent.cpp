#include "Game/LCOChandelierDeathEvent.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Game/LCOGameMode.h"
#include "Game/LCOViewFocusComponent.h"
#include "Story/LCOStorySubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Save/LCOSaveManager.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

ALCOChandelierDeathEvent::ALCOChandelierDeathEvent()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	ChandelierMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChandelierMesh"));
	SetRootComponent(ChandelierMesh);
	ChandelierMesh->SetMobility(EComponentMobility::Movable);
	ChandelierMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	CheckpointBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CheckpointBox"));
	CheckpointBox->SetupAttachment(ChandelierMesh);
	CheckpointBox->SetRelativeLocation(FVector(-800.f, 0.f, -500.f));
	CheckpointBox->SetBoxExtent(FVector(100.f, 300.f, 120.f));
	CheckpointBox->SetCollisionProfileName(TEXT("Trigger"));
	CheckpointBox->ShapeColor = FColor::Green;
	CheckpointBox->SetHiddenInGame(true);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(ChandelierMesh);
	TriggerBox->SetRelativeLocation(FVector(0.f, 0.f, -500.f));
	TriggerBox->SetBoxExtent(FVector(150.f, 150.f, 120.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->ShapeColor = FColor::Red;
	TriggerBox->SetHiddenInGame(true);

	RespawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("RespawnPoint"));
	RespawnPoint->SetupAttachment(ChandelierMesh);
	RespawnPoint->SetRelativeLocation(FVector(-800.f, 0.f, -500.f));

#if WITH_EDITORONLY_DATA
	RespawnArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("RespawnArrow"));
	if (RespawnArrow)
	{
		RespawnArrow->SetupAttachment(RespawnPoint);
		RespawnArrow->ArrowColor = FColor::Cyan;
		RespawnArrow->ArrowSize = 2.f;
		RespawnArrow->SetHiddenInGame(true);
	}
#endif

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
	ViewFocus->TurnSpeed = 2.5f;
}

void ALCOChandelierDeathEvent::BeginPlay()
{
	Super::BeginPlay();

	CheckpointBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleCheckpointOverlap);
	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleTriggerOverlap);

	// 이미 한 번 죽었으면 (불러온 플래그가 이미 적용된 경우) 바로 떨어진 상태
	if (IsDone())
	{
		ApplyFallenState();
	}

	// 배치 실수 확인용
	if (!ChandelierMesh->GetStaticMesh())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOChandelierDeath] %s: Chandelier mesh is empty"), *GetName());
	}
}

void ALCOChandelierDeathEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);

	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOChandelierDeathEvent::HandleCheckpointOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(OtherActor);
	if (!Player || bHasEntryTransform || bTriggered || IsDone())
	{
		return;
	}

	bHasEntryTransform = true;
	EntryLocation = Player->GetActorLocation();
	const FRotator ViewRotation = Player->GetController() ? Player->GetController()->GetControlRotation() : Player->GetActorRotation();
	EntryRotation = FRotator(0.f, ViewRotation.Yaw, 0.f);

	// 사무실 벨보이 / 지하 가스와 같은 구역 진입 자동 저장
	bool bSaved = false;
	if (ULCOSaveManager* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOSaveManager>() : nullptr)
	{
		bSaved = Saves->SaveCheckpoint();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Entry checkpoint (Saved = %s, %s)"),
		*GetName(), bSaved ? TEXT("true") : TEXT("false"), *EntryLocation.ToString());
}

void ALCOChandelierDeathEvent::HandleTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bTriggered || Phase != EPhase::Idle || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	// 불러온 뒤 플래그가 늦게 적용된 경우도 여기서 막음
	if (IsDone())
	{
		ApplyFallenState();
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Condition not met"), *GetName());
		return;
	}

	BeginEvent();
}

void ALCOChandelierDeathEvent::BeginEvent()
{
	bTriggered = true;
	Phase = EPhase::Focus;

	// 엔딩 직전으로 돌아가기 지점 (플래그를 켠 상태, 입구 위치)
	CaptureRetryCheckpoint();

	// 두 볼륨은 더 쓰지 않음 (시점 대상 크기 계산에서도 빠지게 다음 틱에 제거)
	RemoveVolumes();

	StartRotation = ChandelierMesh->GetComponentRotation();

	PlaySoundAtChandelier(CreakSound);
	// ViewFocus는 잠금만 사용
	bTurnToChandelier = ViewFocus->bTurnToTarget;
	ViewFocus->bTurnToTarget = false;
	ViewFocus->StartFocus(this, 0.f);
	SetActorTickEnabled(true);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Triggered -> Focus (%.1fs)"), *GetName(), FocusTurnTime);

	if (FocusTurnTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::BeginSway, FocusTurnTime, false);
	}
	else
	{
		BeginSway();
	}
}

void ALCOChandelierDeathEvent::CaptureRetryCheckpoint()
{
	UGameInstance* Instance = GetGameInstance();
	if (!Instance)
	{
		return;
	}

	if (ULCOStorySubsystem* Story = Instance->GetSubsystem<ULCOStorySubsystem>())
	{
		Story->SetStateFlag(LCOStoryIDs::ChandelierDeathDone);
	}

	ULCOSaveManager* Saves = Instance->GetSubsystem<ULCOSaveManager>();
	if (!Saves)
	{
		return;
	}

	const FVector Location = bHasEntryTransform ? EntryLocation : RespawnPoint->GetComponentLocation();
	const FRotator Rotation = bHasEntryTransform ? EntryRotation : FRotator(0.f, RespawnPoint->GetComponentRotation().Yaw, 0.f);
	Saves->CaptureEndingCheckpointAt(Location, Rotation);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Retry checkpoint at %s (%s)"),
		*GetName(), *Location.ToString(), bHasEntryTransform ? TEXT("Entry") : TEXT("RespawnPoint"));
}

void ALCOChandelierDeathEvent::RemoveVolumes()
{
	if (CheckpointBox)
	{
		CheckpointBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (TriggerBox)
	{
		TriggerBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// 겹침 알림 안에서 바로 지우지 않음
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (CheckpointBox)
		{
			CheckpointBox->DestroyComponent();
			CheckpointBox = nullptr;
		}
		if (TriggerBox)
		{
			TriggerBox->DestroyComponent();
			TriggerBox = nullptr;
		}
	}));
}

void ALCOChandelierDeathEvent::BeginSway()
{
	Phase = EPhase::Sway;
	PhaseElapsed = 0.f;
	SetActorTickEnabled(true);

	if (SwayTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::BeginFall, SwayTime, false);
	}
	else
	{
		BeginFall();
	}
}

void ALCOChandelierDeathEvent::BeginFall()
{
	Phase = EPhase::Fall;
	PhaseElapsed = 0.f;
	FallSpeed = 0.f;
	ChandelierMesh->SetWorldRotation(StartRotation);

	PlaySoundAtChandelier(SnapSound);
	PlaySoundAtChandelier(FallSound);

	OnFallStarted();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Fall"), *GetName());
}

void ALCOChandelierDeathEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	PhaseElapsed += DeltaSeconds;

	if (Phase == EPhase::Focus || Phase == EPhase::Sway || Phase == EPhase::Fall)
	{
		TurnViewToChandelier(DeltaSeconds);
	}

	if (Phase == EPhase::Sway)
	{
		const float SwayRoll = SwayAngle * FMath::Sin(PhaseElapsed * SwayFrequency * 2.f * PI);
		ChandelierMesh->SetWorldRotation(StartRotation + FRotator(0.f, 0.f, SwayRoll));
		return;
	}

	if (Phase != EPhase::Fall)
	{
		return;
	}

	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager)
	{
		Blackout();
		return;
	}

	const FVector CameraLocation = CameraManager->GetCameraLocation();
	const FBoxSphereBounds MeshBounds = ChandelierMesh->Bounds;
	const FVector ToCamera = CameraLocation - MeshBounds.Origin;
	const float SurfaceDistance = ToCamera.Size() - MeshBounds.SphereRadius * 0.5f;

	if (SurfaceDistance <= BlackoutDistance || PhaseElapsed >= MaxFallTime)
	{
		Blackout();
		return;
	}

	// 카메라 쪽으로 가속하며 떨어짐 (암전 거리를 넘어가지 않게)
	FallSpeed += FallAcceleration * DeltaSeconds;
	const float MoveStep = FMath::Min(FallSpeed * DeltaSeconds, FMath::Max(SurfaceDistance - BlackoutDistance, 0.f) + 1.f);
	ChandelierMesh->AddWorldOffset(ToCamera.GetSafeNormal() * MoveStep);
	ChandelierMesh->AddWorldRotation(FRotator(0.f, FallSpinSpeed * DeltaSeconds, 0.f));
}

void ALCOChandelierDeathEvent::Blackout()
{
	Phase = EPhase::Blackout;
	SetActorTickEnabled(false);

	// 바로 검은 화면
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->StartCameraFade(1.f, 1.f, 0.1f, FLinearColor::Black, false, true);

		if (CrashCameraShake)
		{
			PlayerController->PlayerCameraManager->StartCameraShake(CrashCameraShake);
		}
	}

	if (CrashSound)
	{
		UGameplayStatics::PlaySound2D(this, CrashSound);
	}

	OnBlackout();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Blackout (%.1fs)"), *GetName(), BlackoutHoldTime);

	if (BlackoutHoldTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::ShowEnding, BlackoutHoldTime, false);
	}
	else
	{
		ShowEnding();
	}
}

void ALCOChandelierDeathEvent::ShowEnding()
{
	// 입구 자동 저장이 끝나지 않았으면 기다림 (사무실 벨보이와 같은 처리)
	const UGameInstance* Instance = GetGameInstance();
	const ULCOSaveManager* Saves = Instance ? Instance->GetSubsystem<ULCOSaveManager>() : nullptr;
	if (Saves && Saves->IsSaving())
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::ShowEnding, 0.2f, false);
		return;
	}

	Phase = EPhase::Done;

	if (ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Show ending route (%s)"), *GetName(), *LCOStoryIDs::Chandelier.ToString());

	if (ALCOGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ALCOGameMode>() : nullptr)
	{
		if (!GameMode->ShowEndingRoute(LCOStoryIDs::Chandelier))
		{
			GameMode->ReturnToMainMenu();
		}
	}
}

void ALCOChandelierDeathEvent::ApplyFallenState()
{
	if (bFallenApplied)
	{
		return;
	}
	bFallenApplied = true;
	bTriggered = true;
	Phase = EPhase::Done;

	if (CheckpointBox)
	{
		CheckpointBox->DestroyComponent();
		CheckpointBox = nullptr;
	}
	if (TriggerBox)
	{
		TriggerBox->DestroyComponent();
		TriggerBox = nullptr;
	}

	SetChandelierLightsVisible(false);

	if (!bLeaveOnFloor)
	{
		ChandelierMesh->SetVisibility(false, true);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Restored as fallen (hidden)"), *GetName());
		return;
	}

	// 바로 아래 바닥에 내려놓음 (메시 아랫면이 바닥에 닿게)
	const FVector TraceStart = ChandelierMesh->GetComponentLocation();
	const FVector TraceEnd = TraceStart - FVector(0.f, 0.f, 5000.f);
	FHitResult FloorHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ChandelierFloor), false, this);
	if (GetWorld()->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		const FBoxSphereBounds MeshBounds = ChandelierMesh->Bounds;
		const float PivotToBottom = TraceStart.Z - (MeshBounds.Origin.Z - MeshBounds.BoxExtent.Z);
		ChandelierMesh->SetWorldLocation(FVector(TraceStart.X, TraceStart.Y, FloorHit.ImpactPoint.Z + PivotToBottom));
		ChandelierMesh->AddWorldRotation(FloorRotationOffset);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOChandelierDeath] %s: Restored as fallen (on floor)"), *GetName());
}

void ALCOChandelierDeathEvent::SetChandelierLightsVisible(bool bVisible) const
{
	TArray<USceneComponent*> ChildComponents;
	ChandelierMesh->GetChildrenComponents(true, ChildComponents);
	for (USceneComponent* ChildComponent : ChildComponents)
	{
		if (ULightComponent* Light = Cast<ULightComponent>(ChildComponent))
		{
			Light->SetVisibility(bVisible);
		}
	}
}

bool ALCOChandelierDeathEvent::IsDone() const
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return Story && Story->HasStateFlag(LCOStoryIDs::ChandelierDeathDone);
}

void ALCOChandelierDeathEvent::PlaySoundAtChandelier(USoundBase* Sound) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, ChandelierMesh->GetComponentLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
	}
}

void ALCOChandelierDeathEvent::TurnViewToChandelier(float DeltaSeconds) const
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!bTurnToChandelier || !PlayerController || !PlayerController->PlayerCameraManager)
	{
		return;
	}

	const FVector CameraLocation = PlayerController->PlayerCameraManager->GetCameraLocation();
	const FRotator DesiredRotation = (ChandelierMesh->Bounds.Origin - CameraLocation).Rotation();
	PlayerController->SetControlRotation(FMath::RInterpTo(PlayerController->GetControlRotation(), DesiredRotation, DeltaSeconds, ViewFocus->TurnSpeed));
}

FLCOActorSaveState ALCOChandelierDeathEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bTriggered;
	return State;
}

void ALCOChandelierDeathEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!State.bIsEnabled)
	{
		ApplyFallenState();
	}
}
