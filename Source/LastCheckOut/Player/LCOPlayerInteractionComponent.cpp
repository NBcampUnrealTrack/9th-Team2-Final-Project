#include "Player/LCOPlayerInteractionComponent.h"
#include "Player/LCOPlayerController.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Core/LCOAchievementSubsystem.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/World.h"
#include "Game/LCOPropaneLeakEvent.h"
#include "Interaction/LCOElevator.h"
#include "Interaction/LCOElevatorLanding.h"
#include "Interaction/LCOInteractComponent.h"
#include "Item/LCOFieldItem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	bool AllowsPadAssist(const ULCOInteractComponent& Component)
	{
		const AActor* Target = Component.GetInteractionTarget();
		if (!Target || Target->IsHidden())
		{
			return false;
		}
		if (const ALCOElevator* Elevator = Cast<ALCOElevator>(Target))
		{
			return Elevator->FindFloorIndex(Component.GetInputID()) != INDEX_NONE;
		}
		if (const ALCOPropaneLeakEvent* GasEvent = Cast<ALCOPropaneLeakEvent>(Target))
		{
			return GasEvent->CanAssistToolPickup(Component);
		}
		return Target->IsA<ALCOElevatorLanding>() || Target->IsA<ALCOFieldItem>();
	}
}

ULCOPlayerInteractionComponent::ULCOPlayerInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void ULCOPlayerInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateFocus();
}

void ULCOPlayerInteractionComponent::UpdateFocus()
{
	if (IsInteractionBlocked())
	{
		SetFocus(nullptr);
		return;
	}

	ULCOInteractComponent* Hit = TraceForInteractable();

	// 상호작용 불가 대상(해결된 퍼즐, 비활성화 등)은 포커스하지 않음
	if (Hit && !Hit->CanInteract(GetOwner()))
	{
		Hit = nullptr;
	}

	SetFocus(Hit);
}

void ULCOPlayerInteractionComponent::SetFocus(ULCOInteractComponent* NewFocus)
{
	if (NewFocus == FocusedComponent)
	{
		return;
	}

	if (IsValid(FocusedComponent))
	{
		FocusedComponent->SetFocused(false);
	}

	FocusedComponent = NewFocus;

	if (IsValid(FocusedComponent))
	{
		FocusedComponent->SetFocused(true);
	}

	OnFocusChanged.Broadcast(FocusedComponent);
}

void ULCOPlayerInteractionComponent::SetInteractionBlocked(FName Reason, bool bBlocked)
{
	if (bBlocked)
	{
		BlockReasons.Add(Reason);
		SetFocus(nullptr);
	}
	else
	{
		BlockReasons.Remove(Reason);
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCOInteraction] Blocked: %s (%s)"), bBlocked ? TEXT("true") : TEXT("false"), *Reason.ToString());
}

bool ULCOPlayerInteractionComponent::TryInteract()
{
	if (IsInteractionBlocked() || !IsValid(FocusedComponent))
	{
		return false;
	}

	ULCOInteractComponent* Interacted = FocusedComponent;
	const bool bSuccess = Interacted->Interact(GetOwner());
	
	if (bSuccess)
	{
		NotifyAchievement(Interacted);
		RefreshFocus();
	}

	return bSuccess;
}

void ULCOPlayerInteractionComponent::NotifyAchievement(const ULCOInteractComponent* Interacted) const
{
	ULCOAchievementSubsystem* Achievements = ULCOAchievementSubsystem::Get(this);
	if (!Achievements || !IsValid(Interacted))
	{
		return;
	}

	// 칸 컴포넌트 주인과 실제 전달 대상이 다르면 둘 다 확인 (태그를 어느 쪽에 달아도 되게)
	AActor* Owner = Interacted->GetOwner();
	AActor* Target = Interacted->GetInteractionTarget();
	Achievements->HandleActorInteracted(Owner);
	if (Target != Owner)
	{
		Achievements->HandleActorInteracted(Target);
	}
}

void ULCOPlayerInteractionComponent::RefreshFocus()
{
	if (IsInteractionBlocked())
	{
		SetFocus(nullptr);
		return;
	}
	OnFocusChanged.Broadcast(IsValid(FocusedComponent) ? FocusedComponent.Get() : nullptr);
}

ULCOInteractComponent* ULCOPlayerInteractionComponent::TraceForInteractable() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return nullptr;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// 3인칭이면 카메라가 캐릭터 뒤에 있으므로, 카메라~캐릭터 거리만큼 더 쏜다
	const FVector PawnEye = Pawn->GetPawnViewLocation();
	const float CameraToPawn = FVector::Dist(ViewLocation, PawnEye);
	const FVector ViewDir = ViewRotation.Vector();
	const FVector End = ViewLocation + ViewDir * (CameraToPawn + InteractDistance);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LCOPlayerInteractTrace), false, Pawn);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params))
	{
		if (ULCOInteractComponent* InteractComp = Cast<ULCOInteractComponent>(Hit.GetComponent()))
		{
			// Keep exact hits authoritative, including locked interactions and non-assisted types.
			const FVector ToHit = Hit.ImpactPoint - PawnEye;
			return ToHit.SizeSquared() <= FMath::Square(InteractDistance) && FVector::DotProduct(ToHit, ViewDir) >= 0.f
				? InteractComp : nullptr;
		}
	}
	if (!ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(this))
	{
		return nullptr;
	}
	return FindPadAssistTarget(ViewLocation, ViewDir, PawnEye, End, Params);
}

ULCOInteractComponent* ULCOPlayerInteractionComponent::FindPadAssistTarget(const FVector& ViewLocation,
	const FVector& ViewDir, const FVector& PawnEye, const FVector& End, const FCollisionQueryParams& Params) const
{
	constexpr float AssistRadius = 12.f;
	constexpr double MaxAngle = FMath::DegreesToRadians(4.0);
	constexpr double AmbiguityAngle = FMath::DegreesToRadians(0.45);

	const UWorld* World = GetWorld();
	TArray<FHitResult> Candidates;
	World->SweepMultiByObjectType(Candidates, ViewLocation, End, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeSphere(AssistRadius), Params);

	ULCOInteractComponent* Best = nullptr;
	double BestAngle = TNumericLimits<double>::Max();
	double NextBestAngle = TNumericLimits<double>::Max();
	TSet<const ULCOInteractComponent*> ScoredComponents;
	for (const FHitResult& Candidate : Candidates)
	{
		ULCOInteractComponent* Component = Cast<ULCOInteractComponent>(Candidate.GetComponent());
		if (!Component || Candidate.bStartPenetrating || ScoredComponents.Contains(Component)
			|| Component->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block
			|| !AllowsPadAssist(*Component) || !Component->CanInteract(GetOwner()))
		{
			continue;
		}

		const FVector ToHit = Candidate.ImpactPoint - PawnEye;
		const FVector AimDir = (Candidate.ImpactPoint - ViewLocation).GetSafeNormal();
		if (ToHit.SizeSquared() > FMath::Square(InteractDistance) || FVector::DotProduct(ToHit, ViewDir) < 0.f
			|| FVector::DotProduct(AimDir, ViewDir) < FMath::Cos(MaxAngle))
		{
			continue;
		}

		// The sweep finds nearby candidates through geometry, so confirm each with the normal visibility channel.
		FHitResult VisibleHit;
		if (!World->LineTraceSingleByChannel(VisibleHit, ViewLocation, Candidate.ImpactPoint + AimDir * 2.0, ECC_Visibility, Params)
			|| VisibleHit.GetComponent() != Component)
		{
			continue;
		}

		ScoredComponents.Add(Component);
		const FVector ToCenter = (Component->Bounds.Origin - ViewLocation).GetSafeNormal();
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(ToCenter, ViewDir), -1.0, 1.0));
		if (Angle < BestAngle)
		{
			NextBestAngle = BestAngle;
			BestAngle = Angle;
			Best = Component;
		}
		else
		{
			NextBestAngle = FMath::Min(NextBestAngle, Angle);
		}
	}

	return Best && NextBestAngle - BestAngle > AmbiguityAngle ? Best : nullptr;
}

bool ULCOPlayerInteractionComponent::IsInteractionBlocked() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ALCOPlayerController* PC = Pawn ? Cast<ALCOPlayerController>(Pawn->GetController()) : nullptr;
	return BlockReasons.Num() > 0 || (PC && PC->IsActionRestricted());
}
