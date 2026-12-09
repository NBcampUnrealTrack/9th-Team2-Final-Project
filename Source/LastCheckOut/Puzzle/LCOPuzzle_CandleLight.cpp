#include "Puzzle/LCOPuzzle_CandleLight.h"

#include "Interaction/LCOInteractComponent.h"
#include "Puzzle/LCOPuzzleViewComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	const FName FlameColorParam(TEXT("FlameColor"));
	const FName ClueOpacityParam(TEXT("ClueOpacity"));
}

ALCOPuzzle_CandleLight::ALCOPuzzle_CandleLight()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// FailPuzzle에서 바로 리셋하면 오답 연출이 끊기므로, FailResetDelay 뒤에 직접 ResetPuzzle 호출
	bResetOnFail = false;

	NoLighterPrompt = NSLOCTEXT("LCOInteraction", "CandleNoLighterPrompt", "불을 붙일 것이 필요하다");
	AlreadyLitPrompt = NSLOCTEXT("LCOInteraction", "CandleAlreadyLitPrompt", "타고 있다");
}

void ALCOPuzzle_CandleLight::BeginPlay()
{
	// Super::BeginPlay에서 해결 상태로 복원(HandleRestoredAsSolved)될 수 있으므로 먼저 준비
	CacheStands();

	Super::BeginPlay();

	if (ULCOPuzzleViewComponent* View = FindComponentByClass<ULCOPuzzleViewComponent>())
	{
		View->OnViewEntered.AddDynamic(this, &ThisClass::HandleViewEntered);
		View->OnViewExited.AddDynamic(this, &ThisClass::HandleViewExited);
		SetWickCollisionEnabled(View->IsViewing());
	}
}

void ALCOPuzzle_CandleLight::HandleViewEntered()
{
	SetWickCollisionEnabled(true);
}

void ALCOPuzzle_CandleLight::HandleViewExited()
{
	SetWickCollisionEnabled(false);
}

void ALCOPuzzle_CandleLight::SetWickCollisionEnabled(bool bEnabled)
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Collider : WickColliders)
	{
		if (UPrimitiveComponent* Primitive = Collider.Get())
		{
			Primitive->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		}
	}
}

void ALCOPuzzle_CandleLight::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IgniteTimerHandle);
		World->GetTimerManager().ClearTimer(FailResetTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

// ---------- 준비 ----------

void ALCOPuzzle_CandleLight::CacheStands()
{
	Stands.Reset();

	TInlineComponentArray<ULCOInteractComponent*> InteractComponents(this);
	for (ULCOInteractComponent* Component : InteractComponents)
	{
		// 판정 전용 박스는 촛대가 아님 (같은 InputID로 입력만 전달)
		if (Component->IsHitboxOnly() || Component->GetInputID().IsNone())
		{
			continue;
		}

		FCandleStand& Stand = Stands.AddDefaulted_GetRef();
		Stand.InputID = Component->GetInputID();
		Stand.Mesh = Component;
		Stand.FlickerPhase = FMath::FRandRange(0.f, 6.2831853f);

		TArray<USceneComponent*> StandChildren;
		Component->GetChildrenComponents(true, StandChildren);

		TArray<USceneComponent*> Flames;
		for (USceneComponent* Child : StandChildren)
		{
			if (Child->ComponentHasTag(FlameTag))
			{
				Flames.Add(Child);
			}
			else if (Child->ComponentHasTag(SmokeTag))
			{
				Stand.Smokes.Add(Child);
			}
			else if (Child->ComponentHasTag(ClueTag))
			{
				Stand.Clues.Add(Child);
			}
			else if (Child->ComponentHasTag(LightTag))
			{
				if (UPointLightComponent* Light = Cast<UPointLightComponent>(Child))
				{
					Stand.Light = Light;
				}
			}
		}

		// 이름순 = 심지 점화 순서
		Flames.Sort([](const USceneComponent& A, const USceneComponent& B) { return A.GetName() < B.GetName(); });
		for (USceneComponent* Flame : Flames)
		{
			Stand.Flames.Add(Flame);

			// 임시 불꽃 메시가 상호작용 트레이스를 막지 않게
			if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Flame))
			{
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Primitive->SetCastShadow(false);
			}
		}

		if (UPointLightComponent* Light = Stand.Light.Get())
		{
			Stand.LightMaxIntensity = Light->Intensity;
			Stand.LightBaseColor = Light->GetLightColor();
		}

		if (Stand.Flames.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_CandleLight] %s: stand %s has no component tagged %s"), *GetName(), *Stand.InputID.ToString(), *FlameTag.ToString());
		}
	}

	// 초 판정 (촛대 컴포넌트 + 같은 InputID 판정 전용 박스). 확대 보기 밖에서는 충돌을 끔
	WickColliders.Reset();
	for (ULCOInteractComponent* Component : InteractComponents)
	{
		if (!Component->GetInputID().IsNone() && FindStand(Component->GetInputID()))
		{
			WickColliders.Add(Component);
		}
	}

	for (const FName& ID : CorrectOrder)
	{
		if (!FindStand(ID))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_CandleLight] %s: CorrectOrder has %s but no LCOInteract with that InputID"), *GetName(), *ID.ToString());
		}
	}
	if (CorrectOrder.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_CandleLight] %s: CorrectOrder is empty"), *GetName());
	}

	// 처음엔 모두 꺼진 상태
	for (FCandleStand& Stand : Stands)
	{
		ExtinguishStand(Stand, false);
		SetClueAlpha(Stand, 0.f);
	}
}

ALCOPuzzle_CandleLight::FCandleStand* ALCOPuzzle_CandleLight::FindStand(FName InputID)
{
	return Stands.FindByPredicate([InputID](const FCandleStand& Stand) { return Stand.InputID == InputID; });
}

const ALCOPuzzle_CandleLight::FCandleStand* ALCOPuzzle_CandleLight::FindStand(FName InputID) const
{
	return Stands.FindByPredicate([InputID](const FCandleStand& Stand) { return Stand.InputID == InputID; });
}

bool ALCOPuzzle_CandleLight::HasLighter(AActor* Interactor) const
{
	if (RequiredLighterItemID.IsNone())
	{
		return true;
	}

	const UInventoryComponent* Inventory = IsValid(Interactor) ? Interactor->FindComponentByClass<UInventoryComponent>() : nullptr;
	return Inventory && Inventory->HasItem(RequiredLighterItemID);
}

bool ALCOPuzzle_CandleLight::IsStandLit(FName InputID) const
{
	return LitStands.Contains(InputID) || (bIsIgniting && IgnitingStandID == InputID);
}

// ---------- 상호작용 ----------

bool ALCOPuzzle_CandleLight::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return Super::IsInteractionLocked_Implementation(SourceComponent, Interactor) || bIsIgniting || bIsFailing;
}

FText ALCOPuzzle_CandleLight::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (!bIsActive)
	{
		return Super::GetInteractionPrompt_Implementation(SourceComponent, Interactor);
	}

	const FName InputID = SourceComponent ? SourceComponent->GetInputID() : NAME_None;
	if (IsStandLit(InputID))
	{
		return AlreadyLitPrompt;
	}
	if (Interactor && !HasLighter(Interactor))
	{
		return NoLighterPrompt;
	}

	// 그 외에는 촛대 컴포넌트의 기본 문구 (예: "불 붙이기")
	return FText::GetEmpty();
}

void ALCOPuzzle_CandleLight::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	// 확대 보기(ULCOPuzzleViewComponent)의 마우스 클릭은 IsInteractionLocked를 거치지 않으므로 여기서도 막음
	if (bIsIgniting || bIsFailing)
	{
		return;
	}

	FCandleStand* Stand = FindStand(InputID);
	if (!Stand)
	{
		return;
	}

	// 라이터 없음: 비활성화(Deactivate)는 활성 상태가 저장되므로 쓰지 않고 안내만
	if (!HasLighter(Interactor))
	{
		OnMissingLighter(InputID);
		return;
	}

	// 이미 타는 촛대는 무시
	if (IsStandLit(InputID))
	{
		return;
	}

	const int32 Step = LitStands.Num();
	if (CorrectOrder.IsValidIndex(Step) && CorrectOrder[Step] == InputID)
	{
		StartIgnite(*Stand);
	}
	else
	{
		TriggerWrong(*Stand);
	}
}

// ---------- 정답 점화 ----------

void ALCOPuzzle_CandleLight::StartIgnite(FCandleStand& Stand)
{
	bIsIgniting = true;
	IgnitingStandID = Stand.InputID;
	Stand.bWrong = false;
	ApplyFlameColor(Stand, NormalFlameColor);

	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_CandleLight] %s: ignite %s (%d/%d)"), *GetName(), *Stand.InputID.ToString(), LitStands.Num() + 1, CorrectOrder.Num());

	if (Stand.Flames.IsEmpty())
	{
		FinishStand(Stand, false);
		return;
	}

	IgniteNextWick();
}

void ALCOPuzzle_CandleLight::IgniteNextWick()
{
	FCandleStand* Stand = FindStand(IgnitingStandID);
	if (!Stand || !bIsIgniting)
	{
		return;
	}

	SetWickLit(*Stand, Stand->LitWicks, true, false);
	RefreshFireState(false);

	if (Stand->LitWicks >= Stand->Flames.Num())
	{
		FinishStand(*Stand, false);
		return;
	}

	GetWorldTimerManager().SetTimer(IgniteTimerHandle, this, &ALCOPuzzle_CandleLight::IgniteNextWick, WickIgniteInterval, false);
}

void ALCOPuzzle_CandleLight::FinishStand(FCandleStand& Stand, bool bInstant)
{
	bIsIgniting = false;
	IgnitingStandID = NAME_None;
	LitStands.AddUnique(Stand.InputID);

	// 이 촛대가 가리키는 다음 단서
	if (!Stand.Clues.IsEmpty())
	{
		if (bInstant)
		{
			SetClueAlpha(Stand, 1.f);
		}
		else
		{
			Stand.bClueRevealing = true;
			SetClueAlpha(Stand, FMath::Max(Stand.ClueAlpha, 0.001f));
		}
	}

	RefreshFireState(bInstant);
	OnStandLit(Stand.InputID, LitStands.Num(), bInstant);

	// 마지막 촛대의 점화가 끝난 시점에 해결 (입력 시점에 부르면 해결 뒤에도 점화 타이머가 돎)
	if (!bInstant && !CorrectOrder.IsEmpty() && LitStands.Num() >= CorrectOrder.Num())
	{
		SolvePuzzle();
	}
}

// ---------- 오답 ----------

void ALCOPuzzle_CandleLight::TriggerWrong(FCandleStand& Stand)
{
	bIsFailing = true;
	Stand.bWrong = true;

	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_CandleLight] %s: wrong stand %s (expected %s)"), *GetName(), *Stand.InputID.ToString(),
		CorrectOrder.IsValidIndex(LitStands.Num()) ? *CorrectOrder[LitStands.Num()].ToString() : TEXT("-"));

	// 틀린 촛대만 연쇄 없이 한 번에 푸른 불꽃
	ApplyFlameColor(Stand, WrongFlameColor);
	for (int32 Index = 0; Index < Stand.Flames.Num(); ++Index)
	{
		// 실제로 켜지는 순간이므로 bInstant = false (BP 점화음 유지)
		SetWickLit(Stand, Index, true, false);
	}
	RefreshFireState(false);

	OnWrongStandTriggered(Stand.InputID);

	// OnPuzzleFailed(BP)는 여기서 바로 불림. 소등 연출은 OnAllCandlesExtinguished에서
	FailPuzzle();

	GetWorldTimerManager().SetTimer(FailResetTimerHandle, this, &ALCOPuzzle_CandleLight::HandleFailResetTimer, FMath::Max(FailResetDelay, 0.01f), false);
}

void ALCOPuzzle_CandleLight::HandleFailResetTimer()
{
	for (FCandleStand& Stand : Stands)
	{
		ExtinguishStand(Stand, true);
	}

	OnAllCandlesExtinguished();
	ResetPuzzle();
}

void ALCOPuzzle_CandleLight::OnPuzzleReset_Implementation()
{
	Super::OnPuzzleReset_Implementation();

	GetWorldTimerManager().ClearTimer(IgniteTimerHandle);
	GetWorldTimerManager().ClearTimer(FailResetTimerHandle);

	bIsIgniting = false;
	bIsFailing = false;
	IgnitingStandID = NAME_None;
	LitStands.Reset();

	for (FCandleStand& Stand : Stands)
	{
		// 이미 꺼졌으면 연기 없이 상태만 정리
		ExtinguishStand(Stand, false);
		SetClueAlpha(Stand, 0.f);
	}

	RefreshFireState(false);
}

// ---------- 세이브 복원 ----------

void ALCOPuzzle_CandleLight::HandleRestoredAsSolved()
{
	GetWorldTimerManager().ClearTimer(IgniteTimerHandle);
	GetWorldTimerManager().ClearTimer(FailResetTimerHandle);
	bIsIgniting = false;
	bIsFailing = false;
	IgnitingStandID = NAME_None;
	LitStands.Reset();

	// 복원 알림은 플레이 도중(오답 대기 중 등)에 늦게 올 수도 있으므로 먼저 전부 정리
	for (FCandleStand& Stand : Stands)
	{
		ExtinguishStand(Stand, false);
		SetClueAlpha(Stand, 0.f);
	}

	// 정답 촛대 전부를 연출 없이 최종 상태로
	for (const FName& ID : CorrectOrder)
	{
		FCandleStand* Stand = FindStand(ID);
		if (!Stand)
		{
			continue;
		}

		Stand->bWrong = false;
		ApplyFlameColor(*Stand, NormalFlameColor);
		for (int32 Index = 0; Index < Stand->Flames.Num(); ++Index)
		{
			SetWickLit(*Stand, Index, true, true);
		}
		FinishStand(*Stand, true);
	}
}

// ---------- 표현 ----------

void ALCOPuzzle_CandleLight::SetWickLit(FCandleStand& Stand, int32 WickIndex, bool bLit, bool bInstant)
{
	if (!Stand.Flames.IsValidIndex(WickIndex))
	{
		return;
	}

	USceneComponent* Flame = Stand.Flames[WickIndex].Get();
	if (Flame)
	{
		if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(Flame))
		{
			if (bLit)
			{
				Niagara->Activate(true);
			}
			else
			{
				Niagara->DeactivateImmediate();
			}
		}
		else
		{
			Flame->SetVisibility(bLit);
		}
	}

	if (bLit)
	{
		Stand.LitWicks = FMath::Max(Stand.LitWicks, WickIndex + 1);
		OnWickIgnited(Stand.InputID, WickIndex, bInstant);
	}

	UpdateStandLight(Stand, 1.f);
}

void ALCOPuzzle_CandleLight::ExtinguishStand(FCandleStand& Stand, bool bWithSmoke)
{
	const bool bWasLit = Stand.LitWicks > 0;

	for (const TWeakObjectPtr<USceneComponent>& FlamePtr : Stand.Flames)
	{
		if (USceneComponent* Flame = FlamePtr.Get())
		{
			if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(Flame))
			{
				Niagara->DeactivateImmediate();
			}
			else
			{
				Flame->SetVisibility(false);
			}
		}
	}

	if (bWithSmoke && bWasLit)
	{
		for (const TWeakObjectPtr<USceneComponent>& SmokePtr : Stand.Smokes)
		{
			if (UNiagaraComponent* Smoke = Cast<UNiagaraComponent>(SmokePtr.Get()))
			{
				Smoke->Activate(true);
			}
		}
	}

	Stand.LitWicks = 0;
	Stand.bWrong = false;
	ApplyFlameColor(Stand, NormalFlameColor);
	UpdateStandLight(Stand, 1.f);
}

void ALCOPuzzle_CandleLight::ApplyFlameColor(FCandleStand& Stand, const FLinearColor& Color)
{
	for (const TWeakObjectPtr<USceneComponent>& FlamePtr : Stand.Flames)
	{
		USceneComponent* Flame = FlamePtr.Get();
		if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(Flame))
		{
			Niagara->SetVariableLinearColor(FlameColorParam, Color);
		}
		else if (UMeshComponent* FlameMesh = Cast<UMeshComponent>(Flame))
		{
			// 파라미터가 없는 머티리얼이면 아무 일도 안 일어남
			FlameMesh->SetVectorParameterValueOnMaterials(FlameColorParam, FVector(Color.R, Color.G, Color.B));
		}
	}

	if (UPointLightComponent* Light = Stand.Light.Get())
	{
		Light->SetLightColor(Color.Equals(NormalFlameColor) ? Stand.LightBaseColor : Color);
	}
}

void ALCOPuzzle_CandleLight::UpdateStandLight(FCandleStand& Stand, float FlickerScale)
{
	UPointLightComponent* Light = Stand.Light.Get();
	if (!Light)
	{
		return;
	}

	// 켜진 심지 수만큼 단계적으로 밝아짐
	const float Fraction = Stand.Flames.IsEmpty() ? (Stand.LitWicks > 0 ? 1.f : 0.f) : float(Stand.LitWicks) / float(Stand.Flames.Num());
	const bool bVisible = Fraction > 0.f;
	if (Light->IsVisible() != bVisible)
	{
		Light->SetVisibility(bVisible);
	}
	Light->SetIntensity(Stand.LightMaxIntensity * Fraction * FlickerScale);
}

void ALCOPuzzle_CandleLight::SetClueAlpha(FCandleStand& Stand, float Alpha)
{
	Stand.ClueAlpha = FMath::Clamp(Alpha, 0.f, 1.f);
	if (Stand.ClueAlpha >= 1.f || Stand.ClueAlpha <= 0.f)
	{
		Stand.bClueRevealing = false;
	}

	const bool bVisible = Stand.ClueAlpha > 0.f;
	for (const TWeakObjectPtr<USceneComponent>& CluePtr : Stand.Clues)
	{
		USceneComponent* Clue = CluePtr.Get();
		if (!Clue)
		{
			continue;
		}

		Clue->SetVisibility(bVisible);

		if (UDecalComponent* Decal = Cast<UDecalComponent>(Clue))
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial());
			if (!MID && Decal->GetDecalMaterial())
			{
				MID = Decal->CreateDynamicMaterialInstance();
			}
			if (MID)
			{
				MID->SetScalarParameterValue(ClueOpacityParam, Stand.ClueAlpha);
			}
		}
		else if (UMeshComponent* ClueMesh = Cast<UMeshComponent>(Clue))
		{
			ClueMesh->SetScalarParameterValueOnMaterials(ClueOpacityParam, Stand.ClueAlpha);
		}
	}
}

void ALCOPuzzle_CandleLight::RefreshFireState(bool bInstant)
{
	bool bAnyLit = false;
	bool bAnyRevealing = false;
	for (const FCandleStand& Stand : Stands)
	{
		bAnyLit |= Stand.LitWicks > 0;
		bAnyRevealing |= Stand.bClueRevealing;
	}

	// 켜진 불(일렁임)이나 단서 페이드가 있을 때만 Tick
	SetActorTickEnabled(bAnyLit || bAnyRevealing);

	if (bAnyLit != bFirePlaying)
	{
		bFirePlaying = bAnyLit;
		OnAmbientFireAudioChanged(bFirePlaying, bInstant);
	}
}

void ALCOPuzzle_CandleLight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	bool bAnyRevealing = false;
	bool bAnyLit = false;

	for (FCandleStand& Stand : Stands)
	{
		if (Stand.LitWicks > 0)
		{
			bAnyLit = true;

			// 저주파 sin 두 개 합성 + 촛대별 위상 (진폭이 크면 Lumen GI가 끓어 보임)
			const float W = 6.2831853f * FlickerSpeed;
			const float Noise = 0.65f * FMath::Sin(W * Time + Stand.FlickerPhase)
				+ 0.35f * FMath::Sin(W * 2.37f * Time + Stand.FlickerPhase * 1.7f);
			UpdateStandLight(Stand, 1.f + FlickerAmplitude * Noise);
		}

		if (Stand.bClueRevealing)
		{
			const float Step = ClueFadeTime > 0.f ? DeltaSeconds / ClueFadeTime : 1.f;
			SetClueAlpha(Stand, Stand.ClueAlpha + Step);
			bAnyRevealing |= Stand.bClueRevealing;
		}
	}

	if (!bAnyLit && !bAnyRevealing)
	{
		SetActorTickEnabled(false);
	}
}
