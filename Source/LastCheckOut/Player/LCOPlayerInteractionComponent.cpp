#include "Player/LCOPlayerInteractionComponent.h"
#include "Player/LCOPlayerController.h"
#include "Interaction/LCOInteractComponent.h"
#include "Core/LCOAchievementSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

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
	if (!GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params))
	{
		return nullptr;
	}

	ULCOInteractComponent* InteractComp = Cast<ULCOInteractComponent>(Hit.GetComponent());
	if (!InteractComp)
	{
		return nullptr;
	}

	// 캐릭터 기준 거리 검사 + 캐릭터 뒤쪽 물체 제외 (3인칭 대응)
	const FVector ToHit = Hit.ImpactPoint - PawnEye;
	if (ToHit.SizeSquared() > FMath::Square(InteractDistance) || FVector::DotProduct(ToHit, ViewDir) < 0.f)
	{
		return nullptr;
	}

	return InteractComp;
}
bool ULCOPlayerInteractionComponent::IsInteractionBlocked() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ALCOPlayerController* PC = Pawn ? Cast<ALCOPlayerController>(Pawn->GetController()) : nullptr;
	return BlockReasons.Num() > 0 || (PC && PC->IsActionRestricted());
}
