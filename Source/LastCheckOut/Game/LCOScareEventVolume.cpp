#include "Game/LCOScareEventVolume.h"
#include "LastCheckOut.h"
#include "Game/LCOScareDoor.h"
#include "Interaction/LCOOpenableBase.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Game/LCOViewFocusComponent.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Interaction/LCOInteractComponent.h"
#include "Engine/LocalPlayer.h"
#include "Components/TimelineComponent.h"

ALCOScareEventVolume::ALCOScareEventVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Red;                    // 에디터에서 보이는 색 (맵 이동 트리거와 구분)
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임

	// 문 쪽으로 천천히 회전 (줌 없음)
	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
	ViewFocus->TurnSpeed = 3.f;
	ViewFocus->ZoomFOV = 0.f;
}

void ALCOScareEventVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	// 조건 액터가 있으면 상호작용할 때까지 꺼둠 (세이브에서 이미 켜졌으면 LoadActorState에서 켜짐)
	if (!bArmed)
	{
		bool bHasRequired = false;
		for (AActor* Actor : RequiredInteractedActors)
		{
			if (!IsValid(Actor))
			{
				continue;
			}

			TArray<ULCOInteractComponent*> InteractComponents;
			Actor->GetComponents(InteractComponents);
			for (ULCOInteractComponent* InteractComponent : InteractComponents)
			{
				InteractComponent->OnInteracted.AddUniqueDynamic(this, &ThisClass::HandleRequiredInteracted);
				bHasRequired = true;
			}
		}
		bArmed = !bHasRequired;
	}

	// 대상 미설정 경고 (배치 실수 확인용)
	if (TargetDoors.IsEmpty() && TargetOpenableDoors.IsEmpty() && DoorsToUnlock.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOScareEventVolume] %s: TargetDoors / TargetOpenableDoors are empty"), *GetName());
	}

	for (ALCOScareDoor* Door : TargetDoors)
	{
		if (!IsValid(Door))
		{
			continue;
		}

		// 문이 닫히면 알림 받기
		Door->OnDoorSlammed.AddUObject(this, &ThisClass::HandleDoorSlammed);

		// 열린 문 연출인데 문이 닫힌 채로 시작하면 경고
		if (ScareType == ELCOScareType::SlamFromAjar && !Door->IsStartAjar())
		{
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOScareEventVolume] %s: %s is not StartAjar"), *GetName(), *Door->GetName());
		}
	}
}

void ALCOScareEventVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 플레이어만 반응 (NPC, 물체 무시)
	if (!Cast<ALCOPlayerCharacter>(OtherActor) || bHasTriggered)
	{
		return;
	}

	if (!bArmed)
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Not armed (interact with required actor first)"), *GetName());
		return;
	}

	TriggerScare();
}

void ALCOScareEventVolume::HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor)
{
	if (!Cast<ALCOPlayerCharacter>(Interactor))
	{
		return;
	}

	ArmVolume();
}

void ALCOScareEventVolume::ArmVolume(bool bTriggerIfInside)
{
	if (bArmed)
	{
		return;
	}
	bArmed = true;

	// 한 번만 필요하므로 연결 해제
	for (AActor* Actor : RequiredInteractedActors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		TArray<ULCOInteractComponent*> InteractComponents;
		Actor->GetComponents(InteractComponents);
		for (ULCOInteractComponent* InteractComponent : InteractComponents)
		{
			InteractComponent->OnInteracted.RemoveDynamic(this, &ThisClass::HandleRequiredInteracted);
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Armed"), *GetName());

	// 이미 볼륨 안에 있으면 바로 발동
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (bTriggerIfInside && !bHasTriggered && PlayerPawn && TriggerBox->IsOverlappingActor(PlayerPawn))
	{
		TriggerScare();
	}
}

bool ALCOScareEventVolume::HasTriggered() const
{
	if (bHasTriggered)
	{
		return true;
	}

	// Volumes with the same ScareGroup.* actor tag share one trigger within this level instance.
	const FName* GroupTag = Tags.FindByPredicate([](FName Tag)
	{
		return Tag.ToString().StartsWith(TEXT("ScareGroup."));
	});
	const ULevel* Level = GetLevel();
	if (!GroupTag || !Level)
	{
		return false;
	}

	for (const AActor* Actor : Level->Actors)
	{
		const ALCOScareEventVolume* Peer = Cast<ALCOScareEventVolume>(Actor);
		if (IsValid(Peer) && Peer->bHasTriggered && Peer->ActorHasTag(*GroupTag))
		{
			return true;
		}
	}
	return false;
}

void ALCOScareEventVolume::TriggerScare()
{
	if (HasTriggered())
	{
		return;
	}

	bHasTriggered = true;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Triggered (Type = %s, Doors = %d, OpenableDoors = %d, Action = %s, Delay = %.2f)"),
		*GetName(), ScareType == ELCOScareType::SlamFromAjar ? TEXT("SlamFromAjar") : TEXT("PeekAndSlam"),
		TargetDoors.Num(), TargetOpenableDoors.Num(), *UEnum::GetValueAsString(OpenableAction), StartDelay);

	if (StartDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(StartDelayTimer, this, &ThisClass::PlayScareOnDoors, StartDelay, false);
	}
	else
	{
		PlayScareOnDoors();
	}
}

void ALCOScareEventVolume::PlayScareOnDoors()
{
	for (ALCOScareDoor* Door : TargetDoors)
	{
		if (!IsValid(Door))
		{
			continue;
		}

		if (ScareType == ELCOScareType::SlamFromAjar)
		{
			Door->PlaySlam();
		}
		else
		{
			Door->PlayScare();
		}
	}

	PlayOpenableAction();

	if (bFocusOnDoor)
	{
		// 문이 다 열린 뒤 돌아봄: 우선 이동 · 시점만 잠금 (회전 없음)
		if (bFocusAfterDoorOpened && !OpeningTimelines.IsEmpty())
		{
			bWaitingDoorOpenForFocus = true;
			ViewFocus->StartFocus(nullptr, 0.f);
		}
		else
		{
			ScheduleDoorFocus(DoorFocusDelay);
		}
	}

	if (!DialogueID.IsNone())
	{
		if (DialogueDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(DialogueTimer, this, &ThisClass::StartScareDialogue, DialogueDelay, false);
		}
		else
		{
			StartScareDialogue();
		}
	}

	if (!MonologueKeys.IsEmpty())
	{
		if (MonologueDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(MonologueTimer, this, &ThisClass::ShowMonologue, MonologueDelay, false);
		}
		else
		{
			ShowMonologue();
		}
	}

	OnScareTriggered();
}

AActor* ALCOScareEventVolume::GetFirstTargetDoor() const
{
	for (ALCOOpenableBase* Door : TargetOpenableDoors)
	{
		if (IsValid(Door))
		{
			return Door;
		}
	}

	for (ALCOScareDoor* Door : TargetDoors)
	{
		if (IsValid(Door))
		{
			return Door;
		}
	}

	return nullptr;
}

void ALCOScareEventVolume::StartScareDialogue()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!DialogueSubsystem)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOScareEventVolume] %s: Dialogue subsystem not found"), *GetName());
		ViewFocus->StopFocus();
		return;
	}

	DialogueSubsystem->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleScareDialogueFinished);
	const bool bStarted = DialogueSubsystem->StartDialogue(DialogueID, DialogueStartNode, UGameplayStatics::GetPlayerPawn(this, 0));

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: StartDialogue %s / %s (Started = %s)"),
		*GetName(), *DialogueID.ToString(), *DialogueStartNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));

	// 시작 실패 시 갇히지 않게 바로 풀기
	if (!bStarted)
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleScareDialogueFinished);
		ViewFocus->StopFocus();
	}
}

void ALCOScareEventVolume::HandleScareDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID != DialogueID)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	if (ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr)
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleScareDialogueFinished);
	}

	bScareDialogueFinished = true;
	ViewFocus->StopFocus();
}

void ALCOScareEventVolume::ShowMonologue()
{
	// 여러 줄이면 독백 UI가 순서대로 이어서 표시
	for (const FName& MonologueKey : MonologueKeys)
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, MonologueKey);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Monologue (Keys = %d)"), *GetName(), MonologueKeys.Num());
}

void ALCOScareEventVolume::PlayOpenableAction()
{
	// 잠금만 풀 문
	for (ALCOOpenableBase* Door : DoorsToUnlock)
	{
		if (IsValid(Door))
		{
			Door->Unlock();

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Unlock %s"), *GetName(), *Door->GetName());
		}
	}

	if (TargetOpenableDoors.IsEmpty())
	{
		return;
	}

	switch (OpenableAction)
	{
	case ELCOOpenableScareAction::Open:
		OpenOpenableDoors();
		break;

	case ELCOOpenableScareAction::Close:
		CloseOpenableDoors();
		break;

	case ELCOOpenableScareAction::OpenThenClose:
		OpenOpenableDoors();
		if (OpenableHoldTime > 0.f)
		{
			GetWorldTimerManager().SetTimer(OpenableHoldTimer, this, &ThisClass::CloseOpenableDoors, OpenableHoldTime, false);
		}
		else
		{
			CloseOpenableDoors();
		}
		break;

	case ELCOOpenableScareAction::CloseAndLock:
		CloseOpenableDoors();
		for (ALCOOpenableBase* Door : TargetOpenableDoors)
		{
			if (IsValid(Door))
			{
				Door->Lock();
			}
		}
		break;

	case ELCOOpenableScareAction::UnlockAndOpen:
		for (ALCOOpenableBase* Door : TargetOpenableDoors)
		{
			if (IsValid(Door))
			{
				Door->Unlock();
			}
		}
		OpenOpenableDoors();
		break;
	}
}

void ALCOScareEventVolume::OpenOpenableDoors()
{
	for (ALCOOpenableBase* Door : TargetOpenableDoors)
	{
		if (!IsValid(Door))
		{
			continue;
		}

		if (Door->IsOpen())
		{
			continue;
		}

		if (Door->IsLocked())
		{
			// Log Test
			UE_LOG(LogLCOCore, Warning, TEXT("[LCOScareEventVolume] %s: %s is locked, cannot open"), *GetName(), *Door->GetName());
			continue;
		}

		// 이 연출에서만 문 여는 속도 · 열림 정도 조절 (문 BP의 Timeline)
		const bool bAdjustOpen = !FMath::IsNearlyEqual(OpenableOpenSpeed, 1.f) || OpenableOpenRatio < 1.f;
		TArray<UTimelineComponent*> Timelines;
		if (bAdjustOpen)
		{
			Door->GetComponents(Timelines);
			for (UTimelineComponent* Timeline : Timelines)
			{
				FOpeningDoorTimeline& Entry = OpeningTimelines.AddDefaulted_GetRef();
				Entry.Timeline = Timeline;
				Entry.OriginalPlayRate = Timeline->GetPlayRate();
				Timeline->SetPlayRate(OpenableOpenSpeed);
			}
		}

		Door->Open();

		if (DoorOpenSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, DoorOpenSound, Door->GetActorLocation());
		}

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Open %s"), *GetName(), *Door->GetName());
	}

	if (!OpeningTimelines.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(OpeningDoorsTimer, this, &ThisClass::TickOpeningDoors, 0.02f, true);
	}

	OnOpenableDoorsOpened();
}

void ALCOScareEventVolume::TickOpeningDoors()
{
	for (int32 Index = OpeningTimelines.Num() - 1; Index >= 0; --Index)
	{
		FOpeningDoorTimeline& Entry = OpeningTimelines[Index];
		UTimelineComponent* Timeline = Entry.Timeline.Get();
		if (!Timeline)
		{
			OpeningTimelines.RemoveAt(Index);
			continue;
		}

		// 살짝만 열기: 정해진 위치에서 멈춤
		const float StopPosition = Timeline->GetTimelineLength() * OpenableOpenRatio;
		const bool bReachedRatio = OpenableOpenRatio < 1.f && Timeline->GetPlaybackPosition() >= StopPosition;
		if (bReachedRatio)
		{
			Timeline->Stop();

			// 살짝 열린 문은 다음 상호작용 때 끝까지 열리도록 표시
			if (ALCOOpenableBase* Door = Cast<ALCOOpenableBase>(Timeline->GetOwner()))
			{
				Door->SetPartiallyOpen(true);
			}
		}

		if (bReachedRatio || !Timeline->IsPlaying())
		{
			Timeline->SetPlayRate(Entry.OriginalPlayRate);
			OpeningTimelines.RemoveAt(Index);
		}
	}

	if (OpeningTimelines.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(OpeningDoorsTimer);
		HandleOpeningDoorsFinished();
	}
}

void ALCOScareEventVolume::HandleOpeningDoorsFinished()
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Openable doors opened (Speed = %.2f, Ratio = %.2f)"),
		*GetName(), OpenableOpenSpeed, OpenableOpenRatio);

	if (bWaitingDoorOpenForFocus)
	{
		bWaitingDoorOpenForFocus = false;
		ScheduleDoorFocus(DoorFocusDelay);
	}
}

void ALCOScareEventVolume::ScheduleDoorFocus(float Delay)
{
	if (Delay > 0.f)
	{
		// 기다리는 동안에도 이동 · 시점은 잠금
		ViewFocus->StartFocus(nullptr, 0.f);
		GetWorldTimerManager().SetTimer(DoorFocusTimer, this, &ThisClass::BeginDoorFocus, Delay, false);
	}
	else
	{
		BeginDoorFocus();
	}
}

void ALCOScareEventVolume::BeginDoorFocus()
{
	// 대화가 이미 끝났으면 다시 잠그지 않음
	if (!DialogueID.IsNone() && bScareDialogueFinished)
	{
		ViewFocus->StopFocus();
		return;
	}

	// 대화가 있으면 대화가 끝날 때까지 유지
	ViewFocus->StartFocus(GetFirstTargetDoor(), DialogueID.IsNone() ? DoorFocusDuration : 0.f);
}

void ALCOScareEventVolume::CloseOpenableDoors()
{
	for (ALCOOpenableBase* Door : TargetOpenableDoors)
	{
		if (!IsValid(Door))
		{
			continue;
		}

		if (!Door->IsOpen())
		{
			continue;
		}

		Door->Close();

		if (DoorCloseSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, DoorCloseSound, Door->GetActorLocation());
		}

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Close %s"), *GetName(), *Door->GetName());
	}

	OnOpenableDoorsClosed();
	HideActorsAfter();
}

void ALCOScareEventVolume::HandleDoorSlammed(ALCOScareDoor* Door)
{
	HideActorsAfter();
}

void ALCOScareEventVolume::HideActorsAfter()
{
	for (AActor* Actor : ActorsToHideAfter)
	{
		if (IsValid(Actor) && !Actor->IsHidden())
		{
			Actor->SetActorHiddenInGame(true);
			Actor->SetActorEnableCollision(false);

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s: Hide %s"), *GetName(), *Actor->GetName());
		}
	}
}

FLCOActorSaveState ALCOScareEventVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	// bIsOpen 칸을 "조건 액터와 상호작용해서 켜졌는지" 저장용으로 사용
	State.bIsOpen = bArmed;
	return State;
}

void ALCOScareEventVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bHasTriggered = !State.bIsEnabled;

	if (State.bIsOpen && !bArmed)
	{
		ArmVolume(false);
	}

	// 이미 발생한 연출이면 연출 없이 끝난 상태로 (문 닫힘 + 숨길 액터 숨김)
	if (bHasTriggered)
	{
		for (ALCOScareDoor* Door : TargetDoors)
		{
			if (IsValid(Door))
			{
				Door->CloseImmediately();
			}
		}
		HideActorsAfter();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOScareEventVolume] %s LoadActorState (Triggered = %s)"),
		*GetName(), bHasTriggered ? TEXT("true") : TEXT("false"));
}
