#include "Interaction/LCODoor.h"
#include "Game/LCOLevelTransitionTrigger.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

const FLCODoorUsage* ALCODoor::FindNPCUsage(FName NPCId) const
{
	const FLCODoorUsage* Fallback = nullptr;

	for (const FLCODoorUsage& Usage : NPCUsages)
	{
		if (NPCId != NAME_None && Usage.NPCId == NPCId)
		{
			return &Usage;
		}

		// NPCId를 비워 둔 항목은 따로 적지 않은 NPC 모두에게 쓰는 기본 사용법이다.
		if (Usage.NPCId == NAME_None && !Fallback)
		{
			Fallback = &Usage;
		}
	}

	return Fallback;
}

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
	if (GetTravelTrigger())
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

ALCOLevelTransitionTrigger* ALCODoor::GetTravelTrigger() const
{
	if (TransitionOnOpen)
	{
		return TransitionOnOpen;
	}

	// 레벨 인스턴스는 늦게 로드될 수 있어 처음 필요할 때 한 번 검색
	if (!bAutoTravelTriggerSearched && GetWorld() && HasActorBegunPlay())
	{
		bAutoTravelTriggerSearched = true;
		for (TActorIterator<ALCOLevelTransitionTrigger> It(GetWorld()); It; ++It)
		{
			if (It->IsDoorTravelTrigger() && It->IsLocationInside(GetActorLocation()))
			{
				AutoTravelTrigger = *It;

				// Log Test
				UE_LOG(LogTemp, Log, TEXT("[LCODoor] %s: Auto linked to %s"), *GetName(), *It->GetName());
				break;
			}
		}
	}

	return AutoTravelTrigger.Get();
}

void ALCODoor::OpenLinkedDoors(ALCOLevelTransitionTrigger* Trigger)
{
	if (PairedDoor)
	{
		PairedDoor->Open();
	}

	// 같은 트리거에 연결된 문 (레벨 인스턴스 안의 양문 등)
	for (TActorIterator<ALCODoor> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->GetTravelTrigger() == Trigger)
		{
			It->Open();
		}
	}
}

void ALCODoor::HandleUnlockedInteraction(AActor* Interactor)
{
	ALCOLevelTransitionTrigger* Trigger = GetTravelTrigger();

	// 맵 이동 트리거가 없거나 꺼져 있으면 평범한 문
	if (!Trigger || !Trigger->IsTriggerEnabled())
	{
		Super::HandleUnlockedInteraction(Interactor);
		return;
	}

	if (bTravelPending)
	{
		return;
	}

	// 지금은 갈 수 없으면 문을 열지 않고 독백만 (예: 1막 동안 별관)
	if (Trigger->IsTravelBlocked())
	{
		Trigger->ShowBlockedMonologue();

		// Log Test
		UE_LOG(LogTemp, Log, TEXT("[LCODoor] %s: Travel blocked"), *GetName());
		return;
	}

	bTravelPending = true;
	PendingTraveler = Interactor;

	Open();
	OpenLinkedDoors(Trigger);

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
	ALCOLevelTransitionTrigger* Trigger = GetTravelTrigger();
	if (!Trigger || !Trigger->TryTravel(PendingTraveler.Get()))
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
