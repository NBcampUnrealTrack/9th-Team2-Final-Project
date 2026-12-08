#include "Game/LCOBellboyChaseEvent.h"
#include "LastCheckOut.h"
#include "Core/LCOAudio.h"
#include "Player/LCOPlayerCharacter.h"
#include "Game/LCOViewFocusComponent.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ALCOBellboyChaseEvent::ALCOBellboyChaseEvent()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(300.f, 300.f, 150.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->ShapeColor = FColor::Orange;
	TriggerBox->SetHiddenInGame(true);

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultChaseMusic(TEXT(
		"/Game/Audio/BGM/audioatlant-destruction-tension-horror-trailer-34sec-572725.audioatlant-destruction-tension-horror-trailer-34sec-572725"));
	ChaseMusic = DefaultChaseMusic.Object;
}

void ALCOBellboyChaseEvent::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	SetChaserActive(false);

	// 배치 실수 확인용
	if (!IsValid(Chaser))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOBellboyChase] %s: Chaser is empty"), *GetName());
	}
}

void ALCOBellboyChaseEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChaseMusic();
	GetWorldTimerManager().ClearAllTimersForObject(this);

	UnbindDialogueFinished();

	// 추격 중에 맵을 떠나면 잠금 없는 대화창도 닫음
	if (Phase == EPhase::Chasing)
	{
		if (ULCODialogueSubsystem* Dialogue = GetDialogue())
		{
			Dialogue->StopPassiveDialogue();
		}
	}

	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOBellboyChaseEvent::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (Phase != EPhase::Idle || bCompleted || !IsValid(Chaser) || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Condition not met"), *GetName());
		return;
	}

	BeginLookBack();
}

void ALCOBellboyChaseEvent::BeginLookBack()
{
	Phase = EPhase::LookBack;

	SetChaserActive(true);

	// 뒤에서 부스럭 → 그쪽으로 시점이 돌아감
	if (RustleSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, RustleSound, Chaser->GetActorLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
	}

	ViewFocus->StartFocus(Chaser, 0.f);

	if (LookBackTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(LookBackTimer, this, &ThisClass::BeginChase, LookBackTime, false);
	}
	else
	{
		BeginChase();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Look back (%.2f s)"), *GetName(), LookBackTime);
}

void ALCOBellboyChaseEvent::BeginChase()
{
	if (ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	Phase = EPhase::Chasing;
	ChaseElapsed = 0.f;
	SetStateFlag(StartedStateFlag);
	if (ChaseMusic && ChaseMusicVolume > 0.f)
	{
		ChaseMusicComponent = LCOAudio::SpawnGameplaySound2D(this, ChaseMusic, ChaseMusicVolume);
	}

	// 추격 중 대사: 잠금 없는 대화창
	if (!ChaseDialogueNode.IsNone())
	{
		ULCODialogueSubsystem* Dialogue = GetDialogue();
		const bool bStarted = Dialogue && Dialogue->StartPassiveDialogue(DialogueID, ChaseDialogueNode, PassiveLineSeconds);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Chase dialogue %s / %s (Started = %s)"),
			*GetName(), *DialogueID.ToString(), *ChaseDialogueNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));
	}

	if (ChaseFootstepSound)
	{
		GetWorldTimerManager().SetTimer(FootstepTimer, this, &ThisClass::PlayChaseFootstep, ChaseFootstepInterval, true, 0.f);
	}

	SetActorTickEnabled(true);

	OnChaseStarted();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Chase started (StateFlag = %s)"), *GetName(), *StartedStateFlag.ToString());
}

void ALCOBellboyChaseEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Phase == EPhase::Chasing)
	{
		TickChase(DeltaSeconds);
		return;
	}

	// 대화 뒤 화면에서 안 보이면 사라짐
	if (Phase == EPhase::WaitVanish)
	{
		if (!IsValid(Chaser) || !LCOScare::IsLocationInView(this, Chaser->GetActorLocation(), 0.f))
		{
			OutOfViewTime += DeltaSeconds;
			if (OutOfViewTime >= VanishOutOfViewTime)
			{
				Vanish();
			}
		}
		else
		{
			OutOfViewTime = 0.f;
		}
		return;
	}

	if (Phase == EPhase::WaitLookBack)
	{
		TickWaitLookBack(DeltaSeconds);
	}
}

void ALCOBellboyChaseEvent::TickChase(float DeltaSeconds)
{
	ACharacter* Player = GetPlayer();
	if (!IsValid(Chaser) || !Player)
	{
		return;
	}

	ChaseElapsed += DeltaSeconds;

	const float Distance = FVector::Dist2D(Chaser->GetActorLocation(), Player->GetActorLocation());
	if (Distance <= CatchDistance)
	{
		Catch();
		return;
	}

	// 너무 오래 걸리면 바로 뒤로 붙음
	if (MaxChaseTime > 0.f && ChaseElapsed >= MaxChaseTime)
	{
		TeleportBehindPlayer(CatchDistance * 0.9f);
		Catch();
		return;
	}

	// 너무 벌어졌고 안 보이면 뒤로 옮김
	if (Distance > MaxGapDistance && !LCOScare::IsLocationInView(this, Chaser->GetActorLocation(), 0.f))
	{
		TeleportBehindPlayer(CatchUpDistance);
	}

	// 플레이어 현재 속도 기준으로 조금 더 빠르게
	if (UCharacterMovementComponent* Movement = Chaser->GetCharacterMovement())
	{
		const float PlayerSpeed = Player->GetVelocity().Size2D();
		Movement->MaxWalkSpeed = FMath::Max(MinChaseSpeed, PlayerSpeed * SpeedMultiplier);
	}

	if (AAIController* AI = Cast<AAIController>(Chaser->GetController()))
	{
		AI->MoveToActor(Player, CatchDistance * 0.5f, false);
	}
}

void ALCOBellboyChaseEvent::Catch()
{
	Phase = EPhase::Caught;
	StopChaseMusic(0.6f);

	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(FootstepTimer);

	StopChaserMove();

	// 추격 중 대사(잠금 없는 대화창)는 닫고 다음 틱에 잡힘 대화
	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->StopPassiveDialogue();
	}

	// 서로 마주보게
	if (ACharacter* Player = GetPlayer())
	{
		FVector ToPlayer = Player->GetActorLocation() - Chaser->GetActorLocation();
		ToPlayer.Z = 0.f;
		if (!ToPlayer.IsNearlyZero())
		{
			Chaser->SetActorRotation(ToPlayer.Rotation());
		}
	}

	ViewFocus->StartFocus(Chaser, 0.f);

	SetStateFlag(CaughtStateFlag);

	OnCaught();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Caught (%.1f s, StateFlag = %s)"), *GetName(), ChaseElapsed, *CaughtStateFlag.ToString());

	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartCaughtDialogue);
}

void ALCOBellboyChaseEvent::StartCaughtDialogue()
{
	ULCODialogueSubsystem* Dialogue = GetDialogue();
	if (!Dialogue)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOBellboyChase] %s: DialogueSubsystem not found"), *GetName());
		Finish();
		return;
	}

	BindDialogueFinished();

	const bool bStarted = Dialogue->StartDialogue(DialogueID, CaughtDialogueNode, GetPlayer());

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: StartDialogue %s / %s (Started = %s)"),
		*GetName(), *DialogueID.ToString(), *CaughtDialogueNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));

	// 시작 자체가 안 되면 막히지 않게 종료
	if (!bStarted)
	{
		UnbindDialogueFinished();
		Finish();
	}
}

void ALCOBellboyChaseEvent::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID != DialogueID)
	{
		return;
	}

	if (Phase == EPhase::Caught)
	{
		UnbindDialogueFinished();

		// 중간에 끊기면 열쇠를 못 받으니 다시 시작 (같은 프레임에 다시 열지 않게 다음 틱)
		if (!bCompletedNormally)
		{
			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Dialogue aborted, retry"), *GetName());

			GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartCaughtDialogue);
			return;
		}

		Finish();
		return;
	}

	if (Phase == EPhase::VanishTalk)
	{
		EndVanish();
	}
}

void ALCOBellboyChaseEvent::Finish()
{
	bCompleted = true;

	if (ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	SetStateFlag(CompletedStateFlag);

	// 그 자리에 서 있다가 안 보이면 사라짐
	Phase = EPhase::WaitVanish;
	OutOfViewTime = 0.f;
	SetActorTickEnabled(true);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Completed (StateFlag = %s)"), *GetName(), *CompletedStateFlag.ToString());
}

void ALCOBellboyChaseEvent::Vanish()
{
	// 조용히 숨기기만 (위치는 그대로 → 나중에 돌아봤을 때 시점 기준)
	SetChaserActive(false);

	OnChaserVanished();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Chaser vanished"), *GetName());

	if (VanishDialogueNode.IsNone() || !IsValid(Chaser))
	{
		Phase = EPhase::Done;
		SetActorTickEnabled(false);
		return;
	}

	// 플레이어가 다시 돌아볼 때까지 대기
	VanishLocation = Chaser->GetActorLocation();
	LookBackViewTime = 0.f;
	Phase = EPhase::WaitLookBack;
}

void ALCOBellboyChaseEvent::TickWaitLookBack(float DeltaSeconds)
{
	// 다른 대화 중에는 판정하지 않음
	const ULCODialogueSubsystem* Dialogue = GetDialogue();
	if (Dialogue && Dialogue->IsDialogueActive())
	{
		LookBackViewTime = 0.f;
		return;
	}

	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager)
	{
		return;
	}

	float Angle = 180.f;
	float HalfFOV = 0.f;
	const bool bValid = LCOScare::GetCameraYawAngleTo(this, VanishLocation - CameraManager->GetCameraLocation(), Angle, HalfFOV);

	if (!bValid || Angle > LookBackMargin)
	{
		LookBackViewTime = 0.f;
		return;
	}

	LookBackViewTime += DeltaSeconds;
	if (LookBackViewTime < LookBackHoldTime)
	{
		return;
	}

	// 빈자리를 본 채로 고정하고 나레이션
	Phase = EPhase::VanishTalk;
	SetActorTickEnabled(false);
	ViewFocus->StartFocus(Chaser, 0.f);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Player looked back (%.1f deg)"), *GetName(), Angle);

	StartVanishDialogue();
}

void ALCOBellboyChaseEvent::StartVanishDialogue()
{
	ULCODialogueSubsystem* Dialogue = GetDialogue();
	if (!Dialogue)
	{
		EndVanish();
		return;
	}

	BindDialogueFinished();

	const bool bStarted = Dialogue->StartDialogue(DialogueID, VanishDialogueNode, GetPlayer());

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Vanish dialogue %s / %s (Started = %s)"),
		*GetName(), *DialogueID.ToString(), *VanishDialogueNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));

	if (!bStarted)
	{
		EndVanish();
	}
}

void ALCOBellboyChaseEvent::EndVanish()
{
	UnbindDialogueFinished();

	if (ViewFocus && ViewFocus->IsFocusing())
	{
		ViewFocus->StopFocus();
	}

	Phase = EPhase::Done;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Vanish focus released"), *GetName());
}

void ALCOBellboyChaseEvent::BindDialogueFinished()
{
	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
		BoundDialogue = Dialogue;
	}
}

void ALCOBellboyChaseEvent::UnbindDialogueFinished()
{
	if (ULCODialogueSubsystem* Dialogue = BoundDialogue.Get())
	{
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}
	BoundDialogue.Reset();
}

void ALCOBellboyChaseEvent::StopChaseMusic(float FadeOutSeconds)
{
	UAudioComponent* Audio = ChaseMusicComponent.Get();
	if (!Audio) return;

	if (FadeOutSeconds > 0.f)
	{
		Audio->FadeOut(FadeOutSeconds, 0.f);
	}
	else
	{
		ChaseMusicComponent.Reset();
		Audio->Stop();
	}
}

void ALCOBellboyChaseEvent::PlayChaseFootstep()
{
	if (Phase != EPhase::Chasing || !IsValid(Chaser) || !ChaseFootstepSound)
	{
		GetWorldTimerManager().ClearTimer(FootstepTimer);
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(this, ChaseFootstepSound, Chaser->GetActorLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
}

void ALCOBellboyChaseEvent::TeleportBehindPlayer(float Distance)
{
	ACharacter* Player = GetPlayer();
	if (!IsValid(Chaser) || !Player)
	{
		return;
	}

	// 플레이어 시점 반대쪽
	FVector Back = -Player->GetControlRotation().Vector();
	Back.Z = 0.f;
	Back = Back.GetSafeNormal();
	if (Back.IsNearlyZero())
	{
		Back = -Player->GetActorForwardVector();
	}

	FVector Target = Player->GetActorLocation() + Back * Distance;

	// 내비메시 위로 맞춤 (못 찾으면 그대로)
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation NavLocation;
		if (NavSys->ProjectPointToNavigation(Target, NavLocation, FVector(200.f, 200.f, 300.f)))
		{
			Target = NavLocation.Location;
		}
	}

	if (const UCapsuleComponent* Capsule = Chaser->GetCapsuleComponent())
	{
		Target.Z += Capsule->GetScaledCapsuleHalfHeight();
	}

	Chaser->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Teleport behind player (%.0f)"), *GetName(), Distance);
}

void ALCOBellboyChaseEvent::SetChaserActive(bool bActive)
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

void ALCOBellboyChaseEvent::StopChaserMove() const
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

void ALCOBellboyChaseEvent::SetStateFlag(FName Flag) const
{
	if (Flag.IsNone())
	{
		return;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	if (ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr)
	{
		Story->SetStateFlag(Flag);
	}
}

ACharacter* ALCOBellboyChaseEvent::GetPlayer() const
{
	return UGameplayStatics::GetPlayerCharacter(this, 0);
}

ULCODialogueSubsystem* ALCOBellboyChaseEvent::GetDialogue() const
{
	const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
}

FLCOActorSaveState ALCOBellboyChaseEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bCompleted;
	return State;
}

void ALCOBellboyChaseEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!State.bIsEnabled)
	{
		StopChaseMusic();
		bCompleted = true;
		Phase = EPhase::Done;
		SetChaserActive(false);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOBellboyChase] %s: Restored as completed"), *GetName());
	}
}
