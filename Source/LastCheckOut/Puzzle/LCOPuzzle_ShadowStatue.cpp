#include "Puzzle/LCOPuzzle_ShadowStatue.h"

#include "Interaction/LCOInteractComponent.h"
#include "Interaction/Reveal/LCORevealLightSubsystem.h"
#include "Components/SpotLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

ALCOPuzzle_ShadowStatue::ALCOPuzzle_ShadowStatue()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// 손전등 감지는 매 프레임까지 필요 없음
	PrimaryActorTick.TickInterval = 0.03f;
}

void ALCOPuzzle_ShadowStatue::BeginPlay()
{
	// Super::BeginPlay에서 해결 상태로 복원(HandleRestoredAsSolved)될 수 있으므로 컴포넌트를 먼저 준비
	CacheComponents();
	ApplyAnomalyShadow();
	SetLightIntensity(0.f);

	Super::BeginPlay();
}

void ALCOPuzzle_ShadowStatue::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestorePlayerFlashlight();
	Super::EndPlay(EndPlayReason);
}

void ALCOPuzzle_ShadowStatue::CacheComponents()
{
	StatueComponents.Reset();
	AnomalyShadowMeshes.Reset();
	AnomalyStatue = nullptr;
	ShadowLight = nullptr;

	TInlineComponentArray<ULCOInteractComponent*> InteractComponents(this);
	for (ULCOInteractComponent* Component : InteractComponents)
	{
		if (Component->IsHitboxOnly())
		{
			continue;
		}
		StatueComponents.Add(Component);
		if (Component->GetInputID() == AnomalyInputID)
		{
			AnomalyStatue = Component;
		}
	}

	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive->ComponentHasTag(AnomalyShadowTag))
		{
			AnomalyShadowMeshes.Add(Primitive);
		}
	}

	TInlineComponentArray<USpotLightComponent*> Spots(this);
	for (USpotLightComponent* Spot : Spots)
	{
		if (Spot->ComponentHasTag(ShadowLightTag))
		{
			ShadowLight = Spot;
			break;
		}
	}
	if (!ShadowLight && Spots.Num() > 0)
	{
		ShadowLight = Spots[0];
	}

	if (ShadowLight)
	{
		ShadowLightMaxIntensity = ShadowLight->Intensity;
	}

	if (!AnomalyStatue)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ShadowStatue] %s: no LCOInteract with AnomalyInputID %s"), *GetName(), *AnomalyInputID.ToString());
	}
	if (AnomalyShadowMeshes.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ShadowStatue] %s: no component tagged %s"), *GetName(), *AnomalyShadowTag.ToString());
	}
	if (!ShadowLight)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ShadowStatue] %s: no SpotLight component"), *GetName());
	}
}

void ALCOPuzzle_ShadowStatue::ApplyAnomalyShadow()
{
	bAnomalyCleared = false;

	if (AnomalyStatue)
	{
		AnomalyStatue->SetCastShadow(false);
	}

	for (UPrimitiveComponent* Mesh : AnomalyShadowMeshes)
	{
		// 보이지 않지만 그림자는 그림
		Mesh->SetHiddenInGame(true);
		Mesh->SetCastShadow(true);
		Mesh->SetCastHiddenShadow(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ALCOPuzzle_ShadowStatue::ClearAnomalyShadow(bool bInstant)
{
	if (bAnomalyCleared)
	{
		return;
	}
	bAnomalyCleared = true;

	for (UPrimitiveComponent* Mesh : AnomalyShadowMeshes)
	{
		Mesh->SetCastHiddenShadow(false);
		Mesh->SetCastShadow(false);
	}

	if (AnomalyStatue)
	{
		AnomalyStatue->SetCastShadow(true);
	}

	OnAnomalyShadowCleared(bInstant);
}

void ALCOPuzzle_ShadowStatue::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Strength = bIsActive ? GetFlashlightStrength() : 0.f;
	const bool bLit = Strength >= RevealThreshold;
	bLitNow = bLit;

	if (!ShadowLight)
	{
		return;
	}

	// 해결 후에도 조명은 손전등에 반응 (정상 그림자 3개가 보임). 첫 발견 이벤트는 해결 전에만
	if (bLit && !bHasRevealed && !bIsSolved)
	{
		bHasRevealed = true;
		UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ShadowStatue] %s: shadow revealed"), *GetName());
		OnShadowFirstRevealed();
	}

	const float TargetAlpha = bLit ? (bScaleLightWithReveal ? Strength : 1.f) : 0.f;
	const float NewAlpha = FMath::FInterpTo(CurrentLightAlpha, TargetAlpha, DeltaSeconds, LightFadeSpeed);
	if (!FMath::IsNearlyEqual(NewAlpha, CurrentLightAlpha, KINDA_SMALL_NUMBER))
	{
		SetLightIntensity(NewAlpha);
	}
}

float ALCOPuzzle_ShadowStatue::GetFlashlightStrength() const
{
	const UWorld* World = GetWorld();
	const ULCORevealLightSubsystem* Reveal = World ? World->GetSubsystem<ULCORevealLightSubsystem>() : nullptr;
	if (!Reveal)
	{
		return 0.f;
	}

	const FLCORevealLightState& Light = Reveal->GetActiveRevealLight();
	const bool bFlashlight = Light.bActive && Light.LightType == ELCORevealLightType::Flashlight && Light.Range > 0.f;

	float Best = 0.f;
	for (const ULCOInteractComponent* Statue : StatueComponents)
	{
		if (!Statue)
		{
			continue;
		}

		const FVector Center = Statue->Bounds.Origin;

		// 1) 원뿔 안에 동상이 들어왔는지 (흔적 머티리얼과 같은 계산)
		Best = FMath::Max(Best, Reveal->GetRevealStrengthAt(Center, ELCORevealLightType::Flashlight));

		// 2) 손전등 중심선이 동상 가까이를 지나가는지 (가까이서 동상 사이 / 뒤 벽을 비출 때)
		if (bFlashlight && AimRadius > 0.f)
		{
			const FVector ToStatue = Center - Light.Position;
			const float Along = FVector::DotProduct(ToStatue, Light.Direction);
			if (Along > 0.f && Along < Light.Range)
			{
				const float AxisDistance = (ToStatue - Light.Direction * Along).Size();
				const float AimMask = 1.f - FMath::SmoothStep(AimRadius * 0.6f, AimRadius, AxisDistance);
				const float DistanceMask = 1.f - Along / Light.Range;
				Best = FMath::Max(Best, AimMask * DistanceMask);
			}
		}
	}
	return Best;
}

void ALCOPuzzle_ShadowStatue::SetLightIntensity(float Alpha)
{
	CurrentLightAlpha = Alpha;
	if (!ShadowLight)
	{
		return;
	}

	// 거의 꺼졌으면 아예 끄기 (그림자 계산 비용 절약)
	const bool bVisible = Alpha > 0.01f;
	if (ShadowLight->IsVisible() != bVisible)
	{
		ShadowLight->SetVisibility(bVisible);
	}
	ShadowLight->SetIntensity(ShadowLightMaxIntensity * Alpha);

	UpdatePlayerFlashlightDim(Alpha);
}

void ALCOPuzzle_ShadowStatue::UpdatePlayerFlashlightDim(float Alpha)
{
	if (!bDimPlayerFlashlight || Alpha <= 0.01f)
	{
		RestorePlayerFlashlight();
		return;
	}

	// 손전등 감지(ULCORevealLightSubsystem)와 같은 방식으로 플레이어 손전등을 찾음
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	USpotLightComponent* Flashlight = Pawn ? Pawn->FindComponentByClass<USpotLightComponent>() : nullptr;
	if (!Flashlight)
	{
		RestorePlayerFlashlight();
		return;
	}

	// 다른 손전등으로 바뀌었으면 이전 것부터 복구
	if (DimmedFlashlight.Get() != Flashlight)
	{
		RestorePlayerFlashlight();
		DimmedFlashlight = Flashlight;
		DimmedFlashlightOriginalIntensity = Flashlight->Intensity;
	}

	// 0이 되면 손전등 감지가 끊겨 그림자 조명도 꺼지므로 아주 작은 값은 남김
	const float MinRatio = 0.001f;
	const float Ratio = FMath::Max(FMath::Lerp(1.f, PlayerFlashlightDimRatio, FMath::Clamp(Alpha, 0.f, 1.f)), MinRatio);
	Flashlight->SetIntensity(DimmedFlashlightOriginalIntensity * Ratio);
}

void ALCOPuzzle_ShadowStatue::RestorePlayerFlashlight()
{
	if (USpotLightComponent* Flashlight = DimmedFlashlight.Get())
	{
		Flashlight->SetIntensity(DimmedFlashlightOriginalIntensity);
	}
	DimmedFlashlight.Reset();
}

bool ALCOPuzzle_ShadowStatue::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (Super::IsInteractionLocked_Implementation(SourceComponent, Interactor))
	{
		return true;
	}

	// 손전등이 비추지 않을 때(그림자가 안 보일 때)는 그냥 장식처럼 보이게 잠금
	if (bInteractOnlyWhileLit && !bLitNow)
	{
		return true;
	}

	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < FailLockUntil;
}

void ALCOPuzzle_ShadowStatue::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	if (InputID == AnomalyInputID)
	{
		ClearAnomalyShadow(false);
		SolvePuzzle();
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		FailLockUntil = World->GetTimeSeconds() + FailCooldown;
	}

	OnWrongStatueSelected(InputID, GetFailCount() + 1);
	FailPuzzle();
}

void ALCOPuzzle_ShadowStatue::HandleRestoredAsSolved()
{
	ClearAnomalyShadow(true);
}
