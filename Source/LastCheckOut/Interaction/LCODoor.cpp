#include "Interaction/LCODoor.h"
#include "Game/LCOLevelTransitionTrigger.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

bool ALCODoor::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (bTravelPending)
	{
		return true;
	}

	return Super::IsInteractionLocked_Implementation(SourceComponent, Interactor);
}

FLCOActorSaveState ALCODoor::SaveActorState_Implementation() const
{
	FLCOActorSaveState State = Super::SaveActorState_Implementation();

	// 맵 이동용 문은 열어둔 채로 떠나도 돌아오면 닫혀 있게
	if (TransitionOnOpen)
	{
		State.bIsOpen = false;
	}

	return State;
}

void ALCODoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TravelTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCODoor::HandleUnlockedInteraction(AActor* Interactor)
{
	// 맵 이동 트리거가 없거나 꺼져 있으면 평범한 문
	if (!TransitionOnOpen || !TransitionOnOpen->IsTriggerEnabled())
	{
		Super::HandleUnlockedInteraction(Interactor);
		return;
	}

	if (bTravelPending)
	{
		return;
	}

	// 지금은 갈 수 없으면 문을 열지 않고 독백만 (예: 1막 동안 별관)
	if (TransitionOnOpen->IsTravelBlocked())
	{
		TransitionOnOpen->ShowBlockedMonologue();

		// Log Test
		UE_LOG(LogTemp, Log, TEXT("[LCODoor] %s: Travel blocked"), *GetName());
		return;
	}

	bTravelPending = true;
	PendingTraveler = Interactor;

	Open();
	if (PairedDoor)
	{
		PairedDoor->Open();
	}

	BeginTravelFade(Interactor);

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCODoor] %s: Open -> travel in %.2fs"), *GetName(), TravelDelay);

	if (TravelDelay <= 0.f)
	{
		StartTravel();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(TravelTimerHandle, this, &ThisClass::StartTravel, TravelDelay, false);
}

void ALCODoor::StartTravel()
{
	// 이동을 시작하지 못하면(트리거가 그 사이 꺼짐 등) 다시 상호작용할 수 있게
	if (!TransitionOnOpen || !TransitionOnOpen->TryTravel(PendingTraveler.Get()))
	{
		bTravelPending = false;
		CancelTravelFade();
	}
}

void ALCODoor::BeginTravelFade(AActor* Traveler)
{
	if (!bFadeOutOnTravel || TravelDelay <= 0.f)
	{
		return;
	}

	const APawn* Pawn = Cast<APawn>(Traveler);
	APlayerController* PlayerController = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PlayerController)
	{
		return;
	}

	// 문 너머로 걸어 들어가지 않게 이동만 잠금 (시점은 그대로)
	PlayerController->SetIgnoreMoveInput(true);

	// 검은 화면 유지(bHoldWhenFinished) → 그대로 맵 이동, 새 맵은 새 카메라라 자동으로 풀림
	if (PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->StartCameraFade(0.f, 1.f, TravelDelay, FLinearColor::Black, false, true);
	}
}

void ALCODoor::CancelTravelFade()
{
	const APawn* Pawn = Cast<APawn>(PendingTraveler.Get());
	APlayerController* PlayerController = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PlayerController || !bFadeOutOnTravel)
	{
		return;
	}

	PlayerController->SetIgnoreMoveInput(false);
	if (PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->StopCameraFade();
	}
}
