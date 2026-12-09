#include "Puzzle/LCOPuzzle_ShadowStatue.h"

#include "Interaction/LCOInteractComponent.h"
#include "Interaction/Reveal/LCORevealLightSubsystem.h"
#include "Components/SpotLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"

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

	if (!ShadowLight)
	{
		return;
	}

	const float Strength = bIsActive ? GetFlashlightStrength() : 0.f;
	const bool bLit = Strength >= RevealThreshold;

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

	float Best = 0.f;
	for (const ULCOInteractComponent* Statue : StatueComponents)
	{
		if (Statue)
		{
			Best = FMath::Max(Best, Reveal->GetRevealStrengthAt(Statue->Bounds.Origin, ELCORevealLightType::Flashlight));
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
}

bool ALCOPuzzle_ShadowStatue::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (Super::IsInteractionLocked_Implementation(SourceComponent, Interactor))
	{
		return true;
	}

	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < FailLockUntil;
}

void ALCOPuzzle_ShadowStatue::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	const bool bCorrect = InputID == AnomalyInputID && (!bRequireReveal || bHasRevealed);
	if (bCorrect)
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
