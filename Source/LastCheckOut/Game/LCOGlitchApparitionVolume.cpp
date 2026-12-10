#include "Game/LCOGlitchApparitionVolume.h"
#include "Core/LCOAudio.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PrimitiveComponent.h"
#include "Sound/SoundBase.h"
#include "Game/LCOViewFocusComponent.h"
#include "UI/LCOMonologueSubsystem.h"
#include "TimerManager.h"

ALCOGlitchApparitionVolume::ALCOGlitchApparitionVolume()
{
	// 인물이 나타난 뒤 ~ 글리치가 끝날 때까지만 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Cyan;                   // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임

	GlitchPostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("GlitchPostProcess"));
	GlitchPostProcess->SetupAttachment(TriggerBox);
	GlitchPostProcess->bUnbound = true;     // 위치와 상관없이 화면 전체
	GlitchPostProcess->bEnabled = false;
	GlitchPostProcess->BlendWeight = 0.f;
	GlitchPostProcess->Priority = 10.f;     // 맵의 다른 포스트 프로세스보다 위

	AppearPostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("AppearPostProcess"));
	AppearPostProcess->SetupAttachment(TriggerBox);
	AppearPostProcess->bUnbound = true;
	AppearPostProcess->bEnabled = false;
	AppearPostProcess->BlendWeight = 1.f;
	AppearPostProcess->Priority = 11.f;

	// 얼어붙기 + 살짝 줌인 (회전 없음)
	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
	ViewFocus->bTurnToTarget = false;
	ViewFocus->ZoomFOV = 10.f;
	ViewFocus->ZoomSpeed = 2.f;
}

void ALCOGlitchApparitionVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	LCOScare::SetActorsVisible(ApparitionActors, false);

	if (GlitchMaterial)
	{
		// 형체만 / 화면 전체 여부와 Stencil 번호를 머티리얼 파라미터로 전달
		GlitchMID = UMaterialInstanceDynamic::Create(GlitchMaterial, this);
		GlitchMID->SetScalarParameterValue(TEXT("GlitchStencil"), static_cast<float>(GlitchStencilValue));
		GlitchMID->SetScalarParameterValue(TEXT("GlitchOnlyMask"), bGlitchOnlyApparition ? 1.f : 0.f);
		SetEffectParams(0.f, 0.f, 0.f);
		GlitchPostProcess->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, GlitchMID));
	}

	if (AppearEffectMaterial)
	{
		AppearMID = UMaterialInstanceDynamic::Create(AppearEffectMaterial, this);
		AppearMID->SetScalarParameterValue(TEXT("EffectStrength"), 0.f);
		AppearMID->SetScalarParameterValue(TEXT("ZoomStrength"), 0.f);
		AppearMID->SetScalarParameterValue(TEXT("ScanProgress"), 1.f);   // 스캔 파동은 쓰지 않음
		AppearPostProcess->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, AppearMID));
	}

	// 배치 실수 확인용
	if (ApparitionActors.IsEmpty() || !GlitchMaterial)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOGlitchApparition] %s: ApparitionActors = %d, GlitchMaterial = %s"),
			*GetName(), ApparitionActors.Num(), *GetNameSafe(GlitchMaterial));
	}
}

void ALCOGlitchApparitionVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bHasTriggered || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Condition not met"), *GetName());
		return;
	}

	ShowApparition();
}

void ALCOGlitchApparitionVolume::ShowApparition()
{
	bHasTriggered = true;
	Phase = EGlitchPhase::Shown;
	PhaseElapsed = 0.f;
	bSeen = !bWaitUntilSeen;

	LCOScare::SetActorsVisible(ApparitionActors, true);
	SetActorTickEnabled(true);

	StartAppearEffect();

	// 보는 것과 상관없이 시간을 세면 나타난 순간을 본 순간으로 처리
	if (bSeen)
	{
		HandleSeen();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Apparition shown (WaitUntilSeen = %s, AppearEffect = %.2f s)"),
		*GetName(), bWaitUntilSeen ? TEXT("true") : TEXT("false"), bAppearEffectActive ? AppearEffectDuration : 0.f);

	OnApparitionShown();
}

void ALCOGlitchApparitionVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 나타날 때 흔들림 (글리치가 시작돼도 끝날 때까지 이어짐)
	if (bAppearEffectActive)
	{
		bAppearEffectActive = UpdateAppearEffect(DeltaSeconds);
	}

	switch (Phase)
	{
	case EGlitchPhase::Shown:
	{
		// 아직 못 봤으면 볼 때까지 대기
		if (!bSeen)
		{
			if (!IsAnyApparitionInView())
			{
				return;
			}

			bSeen = true;
			PhaseElapsed = 0.f;

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Apparition seen"), *GetName());
			HandleSeen();
			OnApparitionSeen();
		}

		PhaseElapsed += DeltaSeconds;
		if (PhaseElapsed >= VisibleTime)
		{
			StartGlitch();
		}
		break;
	}

	case EGlitchPhase::Glitching:
	{
		PhaseElapsed += DeltaSeconds;

		// 켜질 때 / 꺼질 때 부드럽게
		float Weight = 1.f;
		if (GlitchFadeTime > 0.f)
		{
			const float FadeIn = PhaseElapsed / GlitchFadeTime;
			const float FadeOut = (GlitchDuration - PhaseElapsed) / GlitchFadeTime;
			Weight = FMath::Clamp(FMath::Min(FadeIn, FadeOut), 0.f, 1.f);
		}
		SetGlitchWeight(Weight);

		// 인물 깜빡임
		if (FlickerInterval > 0.f)
		{
			FlickerElapsed += DeltaSeconds;
			if (FlickerElapsed >= FlickerInterval)
			{
				FlickerElapsed = 0.f;
				bFlickerVisible = !bFlickerVisible;
				LCOScare::SetActorsVisible(ApparitionActors, bFlickerVisible);
			}
		}

		if (PhaseElapsed >= GlitchDuration)
		{
			FinishGlitch();
		}
		break;
	}

	case EGlitchPhase::Idle:
	case EGlitchPhase::Done:
	default:
		SetActorTickEnabled(false);
		break;
	}
}

void ALCOGlitchApparitionVolume::StartGlitch()
{
	Phase = EGlitchPhase::Glitching;
	PhaseElapsed = 0.f;
	FlickerElapsed = 0.f;
	bFlickerVisible = true;

	// 글리치 + 노이즈
	SetEffectParams(0.f, 1.f, VanishNoiseStrength);

	GlitchPostProcess->bEnabled = GlitchMaterial != nullptr;
	SetGlitchWeight(GlitchFadeTime > 0.f ? 0.f : 1.f);
	SetApparitionStencil(bGlitchOnlyApparition);

	if (GlitchSound)
	{
		LCOAudio::PlayGameplaySound2D(this, GlitchSound);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Glitch started (Duration = %.2f)"), *GetName(), GlitchDuration);

	OnGlitchStarted();
}

void ALCOGlitchApparitionVolume::FinishGlitch()
{
	Phase = EGlitchPhase::Done;
	SetActorTickEnabled(false);

	SetGlitchWeight(0.f);
	GlitchPostProcess->bEnabled = false;
	StopAppearEffect();
	SetApparitionStencil(false);
	LCOScare::SetActorsVisible(ApparitionActors, false);

	ViewFocus->StopFocus();

	if (bMonologueAfterVanish)
	{
		ScheduleMonologue();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Glitch finished, apparition hidden"), *GetName());

	OnGlitchFinished();
}

void ALCOGlitchApparitionVolume::HandleSeen()
{
	if (bFreezeOnSeen)
	{
		// 사라질 때(FinishGlitch)까지 유지
		ViewFocus->StartFocus(nullptr, 0.f);
	}

	if (!bMonologueAfterVanish)
	{
		ScheduleMonologue();
	}
}

void ALCOGlitchApparitionVolume::ScheduleMonologue()
{
	if (MonologueKeys.IsEmpty())
	{
		return;
	}

	if (MonologueDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(MonologueTimer, this, &ThisClass::ShowMonologue, MonologueDelay, false);
	}
	else
	{
		ShowMonologue();
	}
}

void ALCOGlitchApparitionVolume::ShowMonologue()
{
	// 여러 줄이면 독백 UI가 순서대로 이어서 표시
	for (const FName& MonologueKey : MonologueKeys)
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, MonologueKey);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Monologue (Keys = %d)"), *GetName(), MonologueKeys.Num());
}

bool ALCOGlitchApparitionVolume::IsAnyApparitionInView() const
{
	for (const AActor* Actor : ApparitionActors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		// 발밑이 아니라 몸 가운데 기준
		FVector Origin;
		FVector Extent;
		Actor->GetActorBounds(false, Origin, Extent);

		if (LCOScare::IsLocationInView(this, Origin, SeenMargin))
		{
			return true;
		}
	}

	return false;
}

void ALCOGlitchApparitionVolume::SetGlitchWeight(float Weight)
{
	GlitchPostProcess->BlendWeight = Weight;
}

void ALCOGlitchApparitionVolume::SetEffectParams(float Wobble, float Glitch, float Noise)
{
	if (!GlitchMID)
	{
		return;
	}

	GlitchMID->SetScalarParameterValue(TEXT("WobbleAmount"), Wobble);
	GlitchMID->SetScalarParameterValue(TEXT("GlitchAmount"), Glitch);
	GlitchMID->SetScalarParameterValue(TEXT("NoiseAmount"), Noise);
}

void ALCOGlitchApparitionVolume::StartAppearEffect()
{
	AppearElapsed = 0.f;
	bAppearEffectActive = AppearMID != nullptr;
	AppearPostProcess->bEnabled = bAppearEffectActive;
}

bool ALCOGlitchApparitionVolume::UpdateAppearEffect(float DeltaSeconds)
{
	AppearElapsed += DeltaSeconds;
	const float T = FMath::Clamp(AppearElapsed / AppearEffectDuration, 0.f, 1.f);

	// Tab 능력과 같은 흐름: 켜짐(줌인) → 출렁임 → 꺼짐
	constexpr float EnterEnd = 0.2f;
	constexpr float WaveEnd = 0.6f;
	constexpr float WaveAmplitude = 0.5f;

	float Strength = AppearEffectStrength;
	float Zoom = 1.f;
	if (T < EnterEnd)
	{
		const float Alpha = T / EnterEnd;
		Strength = AppearEffectStrength * Alpha;
		Zoom = Alpha;
	}
	else if (T < WaveEnd)
	{
		const float WaveAlpha = (T - EnterEnd) / (WaveEnd - EnterEnd);
		Zoom = 1.f - WaveAmplitude * FMath::Square(FMath::Sin(UE_PI * WaveAlpha));
	}
	else
	{
		const float Alpha = (T - WaveEnd) / (1.f - WaveEnd);
		const float EaseOut = 1.f - FMath::Square(1.f - Alpha);
		Strength = AppearEffectStrength * (1.f - EaseOut);
		Zoom = 1.f - EaseOut;
	}

	AppearMID->SetScalarParameterValue(TEXT("EffectStrength"), Strength);
	AppearMID->SetScalarParameterValue(TEXT("ZoomStrength"), Zoom);

	if (T < 1.f)
	{
		return true;
	}

	StopAppearEffect();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Appear effect finished (%.2f s)"), *GetName(), AppearElapsed);
	return false;
}

void ALCOGlitchApparitionVolume::StopAppearEffect()
{
	bAppearEffectActive = false;
	AppearPostProcess->bEnabled = false;

	if (AppearMID)
	{
		AppearMID->SetScalarParameterValue(TEXT("EffectStrength"), 0.f);
		AppearMID->SetScalarParameterValue(TEXT("ZoomStrength"), 0.f);
	}
}

void ALCOGlitchApparitionVolume::SetApparitionStencil(bool bEnable)
{
	if (!bEnable)
	{
		// 원래 값으로 복구
		for (const FStencilBackup& Backup : StencilBackups)
		{
			if (UPrimitiveComponent* Component = Backup.Component.Get())
			{
				Component->SetRenderCustomDepth(Backup.bRenderCustomDepth);
				Component->SetCustomDepthStencilValue(Backup.StencilValue);
			}
		}
		StencilBackups.Reset();
		return;
	}

	StencilBackups.Reset();
	for (AActor* Actor : ApparitionActors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		TArray<UPrimitiveComponent*> Primitives;
		Actor->GetComponents<UPrimitiveComponent>(Primitives);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			FStencilBackup& Backup = StencilBackups.AddDefaulted_GetRef();
			Backup.Component = Primitive;
			Backup.bRenderCustomDepth = Primitive->bRenderCustomDepth;
			Backup.StencilValue = Primitive->CustomDepthStencilValue;

			Primitive->SetRenderCustomDepth(true);
			Primitive->SetCustomDepthStencilValue(GlitchStencilValue);
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s: Apparition stencil = %d (Components = %d)"),
		*GetName(), GlitchStencilValue, StencilBackups.Num());
}

FLCOActorSaveState ALCOGlitchApparitionVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	return State;
}

void ALCOGlitchApparitionVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 이미 발생한 연출이면 끝난 상태로 (인물 숨김 = 시작 상태와 같음)
	if (!State.bIsEnabled)
	{
		bHasTriggered = true;
		Phase = EGlitchPhase::Done;
		SetActorTickEnabled(false);
		GlitchPostProcess->bEnabled = false;
		StopAppearEffect();
		SetApparitionStencil(false);
		LCOScare::SetActorsVisible(ApparitionActors, false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOGlitchApparition] %s LoadActorState (Triggered = %s)"),
		*GetName(), bHasTriggered ? TEXT("true") : TEXT("false"));
}
