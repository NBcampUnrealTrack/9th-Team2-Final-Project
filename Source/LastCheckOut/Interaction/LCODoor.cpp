#include "Interaction/LCODoor.h"
#include "Game/LCOLevelTransitionTrigger.h"
#include "Components/TimelineComponent.h"
#include "Engine/GameInstance.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FName ManagerOfficeDoorTag(TEXT("ManagerOfficeE02Door"));
	const FName ManagerOfficeUnlockEntry(TEXT("E02"));
	const FName ManagerOfficeOpenedFlag(TEXT("E02_ManagerOfficeDoorOpened"));
	const FName DoorTimelineName(TEXT("TL_Door"));
	constexpr float ManagerOfficeAjarRatio = 0.40f;	// 문 열림 타임라인 기준 40% (25%에서 15%p 더 열림)
}

void ALCODoor::BeginPlay()
{
	if (ActorHasTag(ManagerOfficeDoorTag) && !IsManagerOfficeUnlocked())
	{
		SetInitialState(false, true);
	}

	Super::BeginPlay();

	if (ActorHasTag(ManagerOfficeDoorTag))
	{
		UGameInstance* Instance = GetGameInstance();
		if (ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
		{
			Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::QueueManagerOfficeRefresh);
		}
		if (ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			Story->OnStateFlagChanged.AddUniqueDynamic(this, &ThisClass::HandleManagerOfficeFlagChanged);
		}
		QueueManagerOfficeRefresh();
	}
}

void ALCODoor::HandleManagerOfficeFlagChanged(FName FlagName, bool bIsSet)
{
	QueueManagerOfficeRefresh();
}

bool ALCODoor::IsManagerOfficeUnlocked() const
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	const ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	return (Story && Story->HasStateFlag(ManagerOfficeOpenedFlag))
		|| (Notebook && Notebook->HasEntry(ManagerOfficeUnlockEntry));
}

void ALCODoor::QueueManagerOfficeRefresh()
{
	if (!ManagerOfficeRefreshTimer.IsValid())
	{
		// Apply the story gate after the level or save has finished restoring the door.
		ManagerOfficeRefreshTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RefreshManagerOfficeDoor);
	}
}

void ALCODoor::RefreshManagerOfficeDoor()
{
	ManagerOfficeRefreshTimer.Invalidate();
	UGameInstance* Instance = GetGameInstance();
	ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story)
	{
		return;
	}

	if (!IsManagerOfficeUnlocked())
	{
		if (!IsLocked() || IsOpen() || IsPartiallyOpen())
		{
			SetInitialState(false, true);
		}
		return;
	}

	if (Story->HasStateFlag(ManagerOfficeOpenedFlag))
	{
		if (IsLocked())
		{
			SetInitialState(IsOpen(), false);
		}
		// 불러오기 때 미뤄 둔 살짝 열림 적용 (잠금만 풀리고 닫혀 보이던 문제)
		if (bPendingManagerOfficeAjar)
		{
			bPendingManagerOfficeAjar = false;
			if (!IsOpen() && !IsPartiallyOpen())
			{
				SetManagerOfficeAjar(false);
			}
		}
		return;
	}

	bPendingManagerOfficeAjar = false;
	Story->SetStateFlag(ManagerOfficeOpenedFlag);
	Unlock();
	if (!IsOpen() && !IsPartiallyOpen())
	{
		SetManagerOfficeAjar(true);
	}
}

UTimelineComponent* ALCODoor::FindManagerOfficeTimeline() const
{
	TInlineComponentArray<UTimelineComponent*> Timelines(this);
	UTimelineComponent* const* Match = Timelines.FindByPredicate([](const UTimelineComponent* Timeline)
	{
		return Timeline->GetFName() == DoorTimelineName;
	});
	return Match ? *Match : nullptr;
}

void ALCODoor::SetManagerOfficeAjar(bool bPlayOpening)
{
	UTimelineComponent* Timeline = FindManagerOfficeTimeline();
	if (!Timeline)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODoor] %s: Missing office door timeline"), *GetName());
		return;
	}

	if (bPlayOpening)
	{
		Open();
	}
	else
	{
		bIsOpen = true;
	}

	Timeline->Stop();
	Timeline->SetPlaybackPosition(Timeline->GetTimelineLength() * ManagerOfficeAjarRatio, false, true);
	SetPartiallyOpen(true);
}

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

	if (ActorHasTag(ManagerOfficeDoorTag))
	{
		State.bIsPartiallyOpen = IsPartiallyOpen();
	}
	return State;
}

void ALCODoor::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!ActorHasTag(ManagerOfficeDoorTag))
	{
		Super::LoadActorState_Implementation(State);
		return;
	}

	FLCOActorSaveState OfficeState = State;
	OfficeState.bIsLocked = !IsManagerOfficeUnlocked();
	OfficeState.bIsOpen = State.bIsOpen && !OfficeState.bIsLocked;
	Super::LoadActorState_Implementation(OfficeState);
	bPendingManagerOfficeAjar = false;
	if (!State.bIsOpen && State.bIsPartiallyOpen)
	{
		if (!OfficeState.bIsLocked)
		{
			SetManagerOfficeAjar(false);
		}
		else
		{
			// 수첩 / 플래그가 이 문보다 늦게 복원될 수 있음 → 잠금이 풀리는 새로고침에서 적용
			bPendingManagerOfficeAjar = true;
		}
	}
	QueueManagerOfficeRefresh();
}

void ALCODoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TravelTimerHandle);
		World->GetTimerManager().ClearTimer(ManagerOfficeRefreshTimer);
	}

	if (ActorHasTag(ManagerOfficeDoorTag))
	{
		UGameInstance* Instance = GetGameInstance();
		if (ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
		{
			Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::QueueManagerOfficeRefresh);
		}
		if (ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			Story->OnStateFlagChanged.RemoveDynamic(this, &ThisClass::HandleManagerOfficeFlagChanged);
		}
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
		UTimelineComponent* AjarTimeline = IsPartiallyOpen() && ActorHasTag(ManagerOfficeDoorTag)
			? FindManagerOfficeTimeline() : nullptr;
		const float AjarPosition = AjarTimeline ? AjarTimeline->GetPlaybackPosition() : 0.f;
		Super::HandleUnlockedInteraction(Interactor);
		if (AjarTimeline && IsOpen())
		{
			AjarTimeline->SetPlaybackPosition(AjarPosition, false, true);
		}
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
