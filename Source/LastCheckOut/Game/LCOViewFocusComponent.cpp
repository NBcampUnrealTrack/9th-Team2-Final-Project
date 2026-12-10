#include "Game/LCOViewFocusComponent.h"
#include "Player/LCOPlayerController.h"
#include "LastCheckOut.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ULCOViewFocusComponent::ULCOViewFocusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// 플레이어 틱(시야각 갱신) 뒤에 실행해야 줌이 덮어써지지 않음
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void ULCOViewFocusComponent::StartFocus(AActor* Target, float Duration)
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		return;
	}

	// 이미 연출 중이면 대상 / 시간만 갱신
	if (!bFocusing)
	{
		LockedPlayerController = PlayerController;
		if (bRestrictActions)
		{
			if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController); LCOPC && LCOPC->IsLocalController())
				LCOPC->SetActionRestricted(true, this);
		}
		if (bLockMovement)
		{
			PlayerController->SetIgnoreMoveInput(true);
			bMovementLocked = true;

			// 걷던 관성으로 미끄러지지 않게
			if (APawn* PlayerPawn = PlayerController->GetPawn())
			{
				if (UPawnMovementComponent* MovementComponent = PlayerPawn->GetMovementComponent())
				{
					MovementComponent->StopMovementImmediately();
				}
			}
		}
		if (bLockLook)
		{
			PlayerController->SetIgnoreLookInput(true);
			bLookLocked = true;
		}

		const UCameraComponent* PlayerCamera = GetPlayerCamera(PlayerController);
		BaseFOV = PlayerCamera ? PlayerCamera->FieldOfView : 0.f;
		CurrentFOV = BaseFOV;
		bFocusing = true;
	}

	FocusTarget = Target;
	SetComponentTickEnabled(true);

	if (Duration > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(DurationTimer, this, &ThisClass::StopFocus, Duration, false);
	}
	else
	{
		GetWorld()->GetTimerManager().ClearTimer(DurationTimer);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOViewFocus] %s: Start (Target = %s, Duration = %.2f, Turn = %s, Zoom = %.1f)"),
		*GetNameSafe(GetOwner()), *GetNameSafe(Target), Duration, bTurnToTarget ? TEXT("true") : TEXT("false"), ZoomFOV);
}

void ULCOViewFocusComponent::StopFocus()
{
	APlayerController* PlayerController = LockedPlayerController.Get();
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController)) LCOPC->SetActionRestricted(false, this);
	if (!bFocusing)
	{
		LockedPlayerController.Reset();
		return;
	}
	bFocusing = false;

	SetComponentTickEnabled(false);
	FocusTarget.Reset();

	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DurationTimer);
	}

	// 시야각은 플레이어 쪽에서 원래 값으로 서서히 돌아감
	if (PlayerController)
	{
		if (bMovementLocked)
		{
			PlayerController->SetIgnoreMoveInput(false);
		}
		if (bLookLocked)
		{
			PlayerController->SetIgnoreLookInput(false);
		}
	}
	bMovementLocked = false;
	bLookLocked = false;
	LockedPlayerController.Reset();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOViewFocus] %s: Stop"), *GetNameSafe(GetOwner()));
}

void ULCOViewFocusComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APlayerController* PlayerController = LockedPlayerController.Get();
	if (!bFocusing || !PlayerController)
	{
		return;
	}

	UCameraComponent* PlayerCamera = GetPlayerCamera(PlayerController);

	if (bTurnToTarget && FocusTarget.IsValid())
	{
		const FVector CameraLocation = PlayerCamera ? PlayerCamera->GetComponentLocation() : PlayerController->PlayerCameraManager->GetCameraLocation();
		const FRotator DesiredRotation = (GetFocusLocation() - CameraLocation).Rotation();
		PlayerController->SetControlRotation(FMath::RInterpTo(PlayerController->GetControlRotation(), DesiredRotation, DeltaTime, TurnSpeed));
	}

	// 플레이어 틱 이후라 여기서 정한 시야각이 화면에 적용됨
	if (PlayerCamera && BaseFOV > 0.f && ZoomFOV > 0.f)
	{
		CurrentFOV = FMath::FInterpTo(CurrentFOV, BaseFOV - ZoomFOV, DeltaTime, ZoomSpeed);
		PlayerCamera->SetFieldOfView(CurrentFOV);
	}
}

void ULCOViewFocusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopFocus();

	Super::EndPlay(EndPlayReason);
}

FVector ULCOViewFocusComponent::GetFocusLocation() const
{
	const AActor* Target = FocusTarget.Get();
	if (!Target)
	{
		return FVector::ZeroVector;
	}

	// 캐릭터면 머리 뼈, 아니면 대상 중심
	if (const ACharacter* TargetCharacter = Cast<ACharacter>(Target))
	{
		const USkeletalMeshComponent* TargetMesh = TargetCharacter->GetMesh();
		if (TargetMesh && TargetMesh->DoesSocketExist(FocusBone))
		{
			return TargetMesh->GetSocketLocation(FocusBone);
		}
	}

	FVector Origin;
	FVector Extent;
	Target->GetActorBounds(false, Origin, Extent);
	return Origin;
}

UCameraComponent* ULCOViewFocusComponent::GetPlayerCamera(const APlayerController* PlayerController) const
{
	const APawn* PlayerPawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	return PlayerPawn ? PlayerPawn->FindComponentByClass<UCameraComponent>() : nullptr;
}
