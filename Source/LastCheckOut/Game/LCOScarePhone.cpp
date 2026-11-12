#include "Game/LCOScarePhone.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/ArrowComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

ALCOScarePhone::ALCOScarePhone()
{
	// 플레이어가 출구 앞에 있을 때만 Tick (방향 검사)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(Root);
	TriggerBox->SetBoxExtent(FVector(80.f, 80.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Orange;                 // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임

	ExitArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("ExitArrow"));
	ExitArrow->SetupAttachment(TriggerBox);
	ExitArrow->ArrowSize = 2.f;
	ExitArrow->SetHiddenInGame(true);

	RingAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RingAudio"));
	RingAudio->SetupAttachment(Root);
	RingAudio->bAutoActivate = false;
}

void ALCOScarePhone::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	TriggerBox->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);
	RingAudio->OnAudioFinished.AddDynamic(this, &ThisClass::HandleRingAudioFinished);

	if (RingSound)
	{
		RingAudio->SetSound(RingSound);
	}
	else
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOScarePhone] %s: RingSound is not set"), *GetName());
	}
}

void ALCOScarePhone::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (Phase != EPhonePhase::Waiting || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	bPlayerInside = true;
	SetActorTickEnabled(true);
}

void ALCOScarePhone::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (!Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	bPlayerInside = false;
	SetActorTickEnabled(false);
}

void ALCOScarePhone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bPlayerInside || bRingScheduled || Phase != EPhonePhase::Waiting)
	{
		SetActorTickEnabled(false);
		return;
	}

	float Angle = 0.f;
	float HalfFOV = 0.f;
	if (!LCOScare::GetCameraYawAngleTo(this, ExitArrow->GetForwardVector(), Angle, HalfFOV) || Angle > ExitLookAngle)
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		return;
	}

	// 출구를 바라봄 → RingStartDelay 후 벨
	bRingScheduled = true;
	SetActorTickEnabled(false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScarePhone] %s: Exit seen (Angle = %.1f), ring in %.2fs"), *GetName(), Angle, RingStartDelay);

	if (RingStartDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(RingDelayTimer, this, &ThisClass::StartRinging, RingStartDelay, false);
	}
	else
	{
		StartRinging();
	}
}

void ALCOScarePhone::StartRinging()
{
	if (Phase != EPhonePhase::Waiting)
	{
		return;
	}

	Phase = EPhonePhase::Ringing;
	bRingScheduled = false;
	SetActorTickEnabled(false);

	RingAudio->Play();

	if (MaxRingTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(RingTimeoutTimer, this, &ThisClass::HandleRingTimeout, MaxRingTime, false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScarePhone] %s: Ringing (Sound = %s)"), *GetName(), *GetNameSafe(RingSound));

	OnRingStarted();
}

void ALCOScarePhone::HandleRingAudioFinished()
{
	if (Phase == EPhonePhase::Ringing)
	{
		RingAudio->Play();
	}
}

void ALCOScarePhone::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	if (Phase != EPhonePhase::Ringing)
	{
		return;
	}

	StopRinging();

	if (HangUpSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, HangUpSound, RingAudio->GetComponentLocation());
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScarePhone] %s: Answered (Hang up)"), *GetName());

	OnAnswered();
}

void ALCOScarePhone::HandleRingTimeout()
{
	if (Phase != EPhonePhase::Ringing)
	{
		return;
	}

	StopRinging();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScarePhone] %s: Ring timed out"), *GetName());

	OnRingTimedOut();
}

void ALCOScarePhone::StopRinging()
{
	Phase = EPhonePhase::Done;
	GetWorldTimerManager().ClearTimer(RingTimeoutTimer);
	RingAudio->Stop();
}

bool ALCOScarePhone::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return Phase != EPhonePhase::Ringing;
}

FText ALCOScarePhone::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return AnswerPrompt;
}

FLCOActorSaveState ALCOScarePhone::SaveActorState_Implementation() const
{
	// 울리는 중에 저장해도 발생한 것으로 기록 (다시 울리지 않음)
	FLCOActorSaveState State;
	State.bIsEnabled = Phase == EPhonePhase::Waiting && !bRingScheduled;
	return State;
}

void ALCOScarePhone::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!State.bIsEnabled)
	{
		GetWorldTimerManager().ClearTimer(RingDelayTimer);
		bRingScheduled = false;
		StopRinging();
		SetActorTickEnabled(false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScarePhone] %s LoadActorState (Triggered = %s)"),
		*GetName(), State.bIsEnabled ? TEXT("false") : TEXT("true"));
}
