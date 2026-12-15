#include "Puzzle/LCOPuzzle_ShadowAlign.h"

#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOSwitch.h"
#include "Puzzle/LCOPuzzleViewComponent.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/ConstructorHelpers.h"

ALCOPuzzle_ShadowAlign::ALCOPuzzle_ShadowAlign()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	bResetOnFail = false;

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultRotateSound(TEXT("/Game/Audio/SFX/Puzzle/SFX_Chess_Place.SFX_Chess_Place"));
	if (DefaultRotateSound.Succeeded())
	{
		RotateSound = DefaultRotateSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		SoundAttenuation = DefaultAttenuation.Object;
	}
}

void ALCOPuzzle_ShadowAlign::BeginPlay()
{
	// 부모 BeginPlay에서 해결 상태 복원(HandleRestoredAsSolved)이 불릴 수 있으므로 먼저 준비
	CachePieces();
	CacheProjectionLight();
	SnapAll(false);

	if (ProjectionLamp)
	{
		ProjectionLamp->OnSwitchChanged.AddDynamic(this, &ThisClass::HandleProjectionLampChanged);
	}
	SetProjectionLightAlpha(IsProjectionLightOn() ? 1.f : 0.f);

	if (PieceStates.Num() > 0 && AreAllPiecesAligned())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ShadowAlign] %s: every piece starts aligned (nothing to solve)"), *GetName());
	}

	Super::BeginPlay();

	if (ULCOPuzzleViewComponent* View = FindComponentByClass<ULCOPuzzleViewComponent>())
	{
		View->OnViewEntered.AddDynamic(this, &ThisClass::HandleViewEntered);
		View->OnViewExited.AddDynamic(this, &ThisClass::HandleViewExited);
	}
}

void ALCOPuzzle_ShadowAlign::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreHiddenPlayer();

	if (ULCOPuzzleViewComponent* View = FindComponentByClass<ULCOPuzzleViewComponent>())
	{
		View->OnViewEntered.RemoveDynamic(this, &ThisClass::HandleViewEntered);
		View->OnViewExited.RemoveDynamic(this, &ThisClass::HandleViewExited);
	}

	if (ProjectionLamp)
	{
		ProjectionLamp->OnSwitchChanged.RemoveDynamic(this, &ThisClass::HandleProjectionLampChanged);
	}

	Super::EndPlay(EndPlayReason);
}

// ---------- 준비 ----------

void ALCOPuzzle_ShadowAlign::CachePieces()
{
	PieceStates.Reset();
	PieceStates.SetNum(Pieces.Num());

	TInlineComponentArray<ULCOInteractComponent*> InteractComponents(this);

	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		FLCOShadowPieceConfig& Config = Pieces[Index];
		Config.StepCount = FMath::Max(Config.StepCount, 2);
		Config.StartStep = FMath::Clamp(Config.StartStep, 0, Config.StepCount - 1);
		Config.TargetStep = FMath::Clamp(Config.TargetStep, 0, Config.StepCount - 1);

		// 판정 전용 박스가 아닌 조각 본체 (판정 박스는 같은 InputID로 입력만 전달)
		for (ULCOInteractComponent* Component : InteractComponents)
		{
			if (!Component->IsHitboxOnly() && Component->GetInputID() == Config.InputID)
			{
				PieceStates[Index].Component = Component;
				PieceStates[Index].BaseRotation = Component->GetRelativeRotation().Quaternion();
				break;
			}
		}

		if (!PieceStates[Index].Component.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ShadowAlign] %s: no LCOInteract with InputID %s"), *GetName(), *Config.InputID.ToString());
		}
	}
}

void ALCOPuzzle_ShadowAlign::CacheProjectionLight()
{
	ProjectionLight = nullptr;

	TInlineComponentArray<USpotLightComponent*> SpotLights(this);
	for (USpotLightComponent* SpotLight : SpotLights)
	{
		if (SpotLight->ComponentHasTag(ProjectionLightTag))
		{
			ProjectionLight = SpotLight;
			break;
		}
	}

	if (!ProjectionLight.IsValid() && SpotLights.Num() > 0)
	{
		ProjectionLight = SpotLights[0];
	}

	if (USpotLightComponent* SpotLight = ProjectionLight.Get())
	{
		ProjectionLightMaxIntensity = SpotLight->Intensity;
	}
}

// ---------- 입력 ----------

void ALCOPuzzle_ShadowAlign::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	// 확대 보기(ULCOPuzzleViewComponent)의 마우스 클릭은 IsInteractionLocked를 거치지 않으므로 여기서도 막음
	if (IsAnyPieceMoving())
	{
		return;
	}

	const int32 Index = FindPieceIndex(InputID);
	if (Index == INDEX_NONE)
	{
		return;
	}

	FPieceState& State = PieceStates[Index];
	ULCOInteractComponent* Component = State.Component.Get();
	if (!Component)
	{
		return;
	}

	const FLCOShadowPieceConfig& Config = Pieces[Index];

	State.CurrentStep = (State.CurrentStep + 1) % Config.StepCount;

	// 각도는 이어서 누적 (315° → 360°로 돌고, 끝난 뒤 0°로 정리) → 반대로 한 바퀴 도는 일 없음
	State.StartAngle = State.CurrentAngle;
	State.TargetAngle = State.CurrentAngle + GetStepAngle(Index);
	State.Elapsed = 0.f;
	State.bMoving = true;

	if (RotateSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, RotateSound, Component->GetComponentLocation(), RotateVolume, 1.f, 0.f, SoundAttenuation);
	}

	OnPieceRotated(Config.InputID, State.CurrentStep, false);

	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ShadowAlign] %s: %s -> step %d/%d%s"), *GetName(), *Config.InputID.ToString(), State.CurrentStep, Config.StepCount, IsPieceIndexAligned(Index) ? TEXT(" (aligned)") : TEXT(""));

	bPendingSolveCheck = true;
	RefreshTickEnabled();
}

bool ALCOPuzzle_ShadowAlign::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return Super::IsInteractionLocked_Implementation(SourceComponent, Interactor) || IsAnyPieceMoving();
}

// ---------- 회전 ----------

void ALCOPuzzle_ShadowAlign::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	for (int32 Index = 0; Index < PieceStates.Num(); ++Index)
	{
		FPieceState& State = PieceStates[Index];
		if (!State.bMoving)
		{
			continue;
		}

		State.Elapsed += DeltaSeconds;
		const float T = FMath::Clamp(State.Elapsed / FMath::Max(RotateDuration, 0.05f), 0.f, 1.f);
		State.CurrentAngle = FMath::InterpEaseInOut(State.StartAngle, State.TargetAngle, T, 2.f);

		if (T >= 1.f)
		{
			// 같은 방향이 되는 0 ~ 360 범위 각도로 정리 (보이는 회전은 같음)
			State.CurrentAngle = State.CurrentStep * GetStepAngle(Index);
			State.bMoving = false;
		}

		ApplyPieceRotation(Index);
	}

	// 램프 켜기 / 끄기에 맞춰 투영 광원 페이드
	const float TargetLightAlpha = IsProjectionLightOn() ? 1.f : 0.f;
	if (!FMath::IsNearlyEqual(ProjectionLightAlpha, TargetLightAlpha))
	{
		SetProjectionLightAlpha(FMath::FInterpConstantTo(ProjectionLightAlpha, TargetLightAlpha, DeltaSeconds, LightFadeSpeed));
	}

	if (!IsAnyPieceMoving() && bPendingSolveCheck)
	{
		bPendingSolveCheck = false;
		TrySolve();
	}

	RefreshTickEnabled();
}

void ALCOPuzzle_ShadowAlign::ApplyPieceRotation(int32 Index)
{
	if (!PieceStates.IsValidIndex(Index) || !Pieces.IsValidIndex(Index))
	{
		return;
	}

	ULCOInteractComponent* Component = PieceStates[Index].Component.Get();
	if (!Component)
	{
		return;
	}

	const FVector& RawAxis = Pieces[Index].LocalRotateAxis;
	const FVector Axis = RawAxis.IsNearlyZero() ? FVector::UpVector : RawAxis.GetSafeNormal();
	const float Radians = FMath::DegreesToRadians(PieceStates[Index].CurrentAngle);

	// 조각 자신의 로컬 축 기준으로 회전 (BP에 놓인 각도 = 0번 스텝)
	Component->SetRelativeRotation(PieceStates[Index].BaseRotation * FQuat(Axis, Radians));
}

void ALCOPuzzle_ShadowAlign::SnapAll(bool bToTarget)
{
	bPendingSolveCheck = false;

	for (int32 Index = 0; Index < PieceStates.Num(); ++Index)
	{
		const FLCOShadowPieceConfig& Config = Pieces[Index];
		FPieceState& State = PieceStates[Index];

		State.CurrentStep = bToTarget ? Config.TargetStep : Config.StartStep;
		State.CurrentAngle = State.CurrentStep * GetStepAngle(Index);
		State.StartAngle = State.CurrentAngle;
		State.TargetAngle = State.CurrentAngle;
		State.Elapsed = 0.f;
		State.bMoving = false;

		ApplyPieceRotation(Index);

		if (State.Component.IsValid() && HasActorBegunPlay())
		{
			OnPieceRotated(Config.InputID, State.CurrentStep, true);
		}
	}

	RefreshTickEnabled();
}

float ALCOPuzzle_ShadowAlign::GetStepAngle(int32 Index) const
{
	return Pieces.IsValidIndex(Index) ? 360.f / FMath::Max(Pieces[Index].StepCount, 2) : 0.f;
}

// ---------- 판정 ----------

void ALCOPuzzle_ShadowAlign::TrySolve()
{
	if (bIsSolved || !bIsActive || IsAnyPieceMoving() || !AreAllPiecesAligned())
	{
		return;
	}

	if (!IsProjectionLightOn())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ShadowAlign] %s: aligned but projection lamp is off"), *GetName());
		return;
	}

	OnSilhouetteMatched();

	if (SolvedSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SolvedSound, GetActorLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
	}

	SolvePuzzle();
}

bool ALCOPuzzle_ShadowAlign::IsPieceIndexAligned(int32 Index) const
{
	if (!Pieces.IsValidIndex(Index) || !PieceStates.IsValidIndex(Index))
	{
		return false;
	}

	const FLCOShadowPieceConfig& Config = Pieces[Index];
	const int32 Step = PieceStates[Index].CurrentStep;
	if (Step == Config.TargetStep)
	{
		return true;
	}

	if (Config.bAllowOpposite180 && Config.StepCount % 2 == 0)
	{
		return Step == (Config.TargetStep + Config.StepCount / 2) % Config.StepCount;
	}

	return false;
}

bool ALCOPuzzle_ShadowAlign::AreAllPiecesAligned() const
{
	if (PieceStates.Num() == 0)
	{
		return false;
	}

	for (int32 Index = 0; Index < PieceStates.Num(); ++Index)
	{
		if (!IsPieceIndexAligned(Index))
		{
			return false;
		}
	}
	return true;
}

bool ALCOPuzzle_ShadowAlign::IsPieceAligned(FName InputID) const
{
	return IsPieceIndexAligned(FindPieceIndex(InputID));
}

int32 ALCOPuzzle_ShadowAlign::GetPieceStep(FName InputID) const
{
	const int32 Index = FindPieceIndex(InputID);
	return PieceStates.IsValidIndex(Index) ? PieceStates[Index].CurrentStep : -1;
}

int32 ALCOPuzzle_ShadowAlign::FindPieceIndex(FName InputID) const
{
	if (InputID.IsNone())
	{
		return INDEX_NONE;
	}

	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		if (Pieces[Index].InputID == InputID && PieceStates.IsValidIndex(Index))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool ALCOPuzzle_ShadowAlign::IsAnyPieceMoving() const
{
	for (const FPieceState& State : PieceStates)
	{
		if (State.bMoving)
		{
			return true;
		}
	}
	return false;
}

// ---------- 투영 광원 ----------

bool ALCOPuzzle_ShadowAlign::IsProjectionLightOn() const
{
	return !ProjectionLamp || ProjectionLamp->IsOn();
}

void ALCOPuzzle_ShadowAlign::HandleProjectionLampChanged(ALCOSwitch* Switch, bool bLampOn)
{
	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ShadowAlign] %s: projection lamp %s"), *GetName(), bLampOn ? TEXT("on") : TEXT("off"));

	// 정답 각도로 맞춰 둔 채 램프를 켜면 그때 해결
	if (bLampOn)
	{
		bPendingSolveCheck = true;
	}

	RefreshTickEnabled();
}

void ALCOPuzzle_ShadowAlign::SetProjectionLightAlpha(float Alpha)
{
	ProjectionLightAlpha = FMath::Clamp(Alpha, 0.f, 1.f);

	USpotLightComponent* SpotLight = ProjectionLight.Get();
	if (!SpotLight)
	{
		return;
	}

	// 거의 꺼졌으면 아예 끄기 (그림자 계산 비용 절약)
	const bool bVisible = ProjectionLightAlpha > 0.01f;
	if (SpotLight->IsVisible() != bVisible)
	{
		SpotLight->SetVisibility(bVisible);
	}
	SpotLight->SetIntensity(ProjectionLightMaxIntensity * ProjectionLightAlpha);
}

void ALCOPuzzle_ShadowAlign::RefreshTickEnabled()
{
	const bool bLightFading = !FMath::IsNearlyEqual(ProjectionLightAlpha, IsProjectionLightOn() ? 1.f : 0.f);
	SetActorTickEnabled(IsAnyPieceMoving() || bLightFading || bPendingSolveCheck);
}

// ---------- 확대 보기 ----------

void ALCOPuzzle_ShadowAlign::HandleViewEntered()
{
	if (!bHidePlayerWhileViewing)
	{
		return;
	}

	// 나가는 중(숨김 해제 대기)에 다시 들어오면 해제를 취소하고 계속 숨겨 둔다.
	GetWorldTimerManager().ClearTimer(UnhidePlayerTimer);
	if (HiddenPlayerPawn.IsValid())
	{
		return;
	}

	// 1인 게임: 보기를 시작한 플레이어 = 0번 플레이어
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Pawn && !Pawn->IsHidden())
	{
		Pawn->SetActorHiddenInGame(true);
		HiddenPlayerPawn = Pawn;
	}
}

void ALCOPuzzle_ShadowAlign::HandleViewExited()
{
	if (!HiddenPlayerPawn.IsValid())
	{
		return;
	}

	// 카메라가 플레이어에게 다 돌아온 뒤에 보이게 한다. 바로 풀면 복귀하는 동안 카메라가 몸 안을 지나며 보인다.
	// ViewBlendTime은 protected라 리플렉션으로 읽는다. (PuzzleView 파일은 수정하지 않음)
	float BlendTime = 0.f;
	if (const ULCOPuzzleViewComponent* View = FindComponentByClass<ULCOPuzzleViewComponent>())
	{
		if (const FFloatProperty* Prop = FindFProperty<FFloatProperty>(ULCOPuzzleViewComponent::StaticClass(), TEXT("ViewBlendTime")))
		{
			BlendTime = Prop->GetPropertyValue_InContainer(View);
		}
	}
	const float Delay = BlendTime + UnhidePlayerExtraDelay;
	if (Delay <= KINDA_SMALL_NUMBER)
	{
		RestoreHiddenPlayer();
		return;
	}

	GetWorldTimerManager().SetTimer(UnhidePlayerTimer, this, &ThisClass::RestoreHiddenPlayer, Delay, false);
}

void ALCOPuzzle_ShadowAlign::RestoreHiddenPlayer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UnhidePlayerTimer);
	}

	if (APawn* Pawn = HiddenPlayerPawn.Get())
	{
		Pawn->SetActorHiddenInGame(false);
	}
	HiddenPlayerPawn.Reset();
}

// ---------- 리셋 / 복원 ----------

void ALCOPuzzle_ShadowAlign::OnPuzzleReset_Implementation()
{
	Super::OnPuzzleReset_Implementation();

	SnapAll(false);
}

void ALCOPuzzle_ShadowAlign::HandleRestoredAsSolved()
{
	// 연출 없이 정답 각도로 즉시 맞춤
	SnapAll(true);
}
