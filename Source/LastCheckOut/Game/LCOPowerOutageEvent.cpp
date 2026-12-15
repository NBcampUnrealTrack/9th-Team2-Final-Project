#include "Game/LCOPowerOutageEvent.h"
#include "LastCheckOut.h"
#include "Game/LCOScareTypes.h"
#include "Item/LCOFieldItem.h"
#include "Interaction/LCOOpenableBase.h"
#include "Save/LCOSaveableActor.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "Puzzle/LCOPuzzleSubsystem.h"
#include "Core/LCOAchievementSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "Engine/GameInstance.h"
#include "Components/AudioComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/LightComponent.h"
#include "Components/TimelineComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

ALCOPowerOutageEvent::ALCOPowerOutageEvent()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

#if WITH_EDITORONLY_DATA
	EditorIcon = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("EditorIcon"));
	if (EditorIcon)
	{
		EditorIcon->SetupAttachment(GetRootComponent());
	}
#endif
}

void ALCOPowerOutageEvent::BeginPlay()
{
	Super::BeginPlay();

	CacheLampMaterials();

	if (IsValid(TriggerItem))
	{
		TriggerItem->OnPickedUpDelegate.AddUniqueDynamic(this, &ThisClass::HandleItemPickedUp);
	}
	if (IsValid(PowerPuzzle))
	{
		PowerPuzzle->OnSolved.AddUniqueDynamic(this, &ThisClass::HandlePuzzleSolved);
	}
	for (const FLCOOutagePickupDialogue& Entry : PickupDialogues)
	{
		if (IsValid(Entry.Item))
		{
			Entry.Item->OnPickedUpDelegate.AddUniqueDynamic(this, &ThisClass::HandlePickupDialogueItem);
		}
	}

	ApplyPhaseVisuals();

	// 퍼즐 복원이 이 액터보다 늦을 수 있으므로 다음 프레임에 한 번 더 확인
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::CheckPuzzleAlreadySolved);

	if (!IsValid(TriggerItem) || !IsValid(PowerPuzzle) || LightsToTurnOff.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPowerOutage] %s: TriggerItem = %s, PowerPuzzle = %s, Lights = %d"),
			*GetName(), *GetNameSafe(TriggerItem), *GetNameSafe(PowerPuzzle), LightsToTurnOff.Num());
	}
}

void ALCOPowerOutageEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	GetWorldTimerManager().ClearTimer(DialogueTimer);
	GetWorldTimerManager().ClearTimer(QueueTimer);
	GetWorldTimerManager().ClearTimer(RestoredDialogueTimer);

	if (IsValid(TriggerItem))
	{
		TriggerItem->OnPickedUpDelegate.RemoveDynamic(this, &ThisClass::HandleItemPickedUp);
	}
	for (const FLCOOutagePickupDialogue& Entry : PickupDialogues)
	{
		if (IsValid(Entry.Item))
		{
			Entry.Item->OnPickedUpDelegate.RemoveDynamic(this, &ThisClass::HandlePickupDialogueItem);
		}
	}
	if (IsValid(PowerPuzzle))
	{
		PowerPuzzle->OnSolved.RemoveDynamic(this, &ThisClass::HandlePuzzleSolved);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOPowerOutageEvent::HandleItemPickedUp(ALCOFieldItem* FieldItem, AActor* Interactor, FName ItemID, int32 Quantity)
{
	StartOutage();
}

void ALCOPowerOutageEvent::SyncBasementObjective()
{
	if (DialogueID != TEXT("Basement") || Phase == EPhase::Idle) return;

	UGameInstance* GI = GetGameInstance();
	ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story) return;

	Story->SetStateFlag(LCOStoryIDs::BasementOutageSeen);
	if (Phase == EPhase::Restored)
	{
		Story->SetStateFlag(LCOStoryIDs::BasementPowerObjectiveDone);
		Story->ClearStateFlag(LCOStoryIDs::BasementPowerObjectiveActive);
	}
	else
	{
		Story->SetStateFlag(LCOStoryIDs::BasementPowerObjectiveActive);
	}
}

void ALCOPowerOutageEvent::StartOutage()
{
	if (Phase != EPhase::Idle)
	{
		return;
	}

	Phase = EPhase::Flickering;
	FlickerStepIndex = 0;
	SyncBasementObjective();
	OnOutageStateChanged.Broadcast();

	if (bLockDoorsOnPickup)
	{
		LockDoors();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s: Outage start (Flicker = %d)"), *GetName(), FlickerCount);

	FlickerStep();
}

void ALCOPowerOutageEvent::FlickerStep()
{
	if (Phase != EPhase::Flickering)
	{
		return;
	}

	// 꺼짐 → 켜짐을 FlickerCount번 반복한 뒤 완전히 꺼짐
	if (FlickerStepIndex >= FlickerCount * 2)
	{
		EnterDark();
		return;
	}

	const bool bLightsOn = (FlickerStepIndex % 2) == 1;
	SetLightsEnabled(bLightsOn);
	SetLampsOff(!bLightsOn);
	OnLightFlicker(bLightsOn, FlickerStepIndex / 2);

	++FlickerStepIndex;

	const float Interval = FMath::FRandRange(FMath::Min(FlickerIntervalMin, FlickerIntervalMax), FMath::Max(FlickerIntervalMin, FlickerIntervalMax));
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::FlickerStep, Interval, false);
}

void ALCOPowerOutageEvent::EnterDark()
{
	Phase = EPhase::Dark;
	GetWorldTimerManager().ClearTimer(FlickerTimer);

	if (!bLockDoorsOnPickup)
	{
		LockDoors();
	}
	ApplyPhaseVisuals();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s: Power out (Swap %d -> %d, OutageOnly = %d, LockedDoors = %d)"),
		*GetName(), SwapHideActors.Num(), SwapShowActors.Num(), OutageOnlyActors.Num(), LockedDoorIndices.Num());

	OnPowerOut();
	OnOutageStateChanged.Broadcast();

	if (!DialogueID.IsNone())
	{
		if (DialogueDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(DialogueTimer, this, &ThisClass::StartOutageDialogue, DialogueDelay, false);
		}
		else
		{
			StartOutageDialogue();
		}
	}

	// 정전 중에 이미 풀린 퍼즐이면 바로 복구
	if (IsPuzzleSolved())
	{
		RestorePower(false);
	}
}

void ALCOPowerOutageEvent::StartOutageDialogue()
{
	if (Phase == EPhase::Dark)
	{
		QueueDialogue(DialogueStartNode);
	}
}

void ALCOPowerOutageEvent::HandlePickupDialogueItem(ALCOFieldItem* FieldItem, AActor* Interactor, FName ItemID, int32 Quantity)
{
	for (const FLCOOutagePickupDialogue& Entry : PickupDialogues)
	{
		if (Entry.Item == FieldItem && !Entry.StartNode.IsNone())
		{
			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s: Pickup dialogue %s (%s)"),
				*GetName(), *Entry.StartNode.ToString(), *GetNameSafe(FieldItem));

			QueueDialogue(Entry.StartNode);
			return;
		}
	}
}

void ALCOPowerOutageEvent::QueueDialogue(FName StartNode)
{
	if (DialogueID.IsNone() || StartNode.IsNone())
	{
		return;
	}

	PendingDialogueNodes.Add(StartNode);
	ProcessDialogueQueue();
}

void ALCOPowerOutageEvent::ProcessDialogueQueue()
{
	if (PendingDialogueNodes.IsEmpty())
	{
		return;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!Dialogue)
	{
		PendingDialogueNodes.Reset();
		return;
	}

	// 다른 대화 중이면 끝날 때까지 잠깐씩 기다림
	if (Dialogue->IsDialogueActive())
	{
		GetWorldTimerManager().SetTimer(QueueTimer, this, &ThisClass::ProcessDialogueQueue, 0.5f, false);
		return;
	}

	const FName StartNode = PendingDialogueNodes[0];
	PendingDialogueNodes.RemoveAt(0);
	Dialogue->StartDialogue(DialogueID, StartNode, PC->GetPawn());

	if (!PendingDialogueNodes.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(QueueTimer, this, &ThisClass::ProcessDialogueQueue, 0.5f, false);
	}
}

void ALCOPowerOutageEvent::HandlePuzzleSolved(ALCOPuzzleBase* Puzzle)
{
	if (Phase == EPhase::Dark)
	{
		RestorePower(true);
	}
}

void ALCOPowerOutageEvent::CheckPuzzleAlreadySolved()
{
	if (Phase == EPhase::Dark && IsPuzzleSolved())
	{
		RestorePower(false);
	}
}

void ALCOPowerOutageEvent::RestorePower(bool bAnimate)
{
	Phase = EPhase::Restored;
	GetWorldTimerManager().ClearTimer(DialogueTimer);
	GetWorldTimerManager().ClearTimer(FlickerTimer);

	UnlockDoors();
	ApplyPhaseVisuals();

	SyncBasementObjective();
	OnOutageStateChanged.Broadcast();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s: Power restored (Animate = %s)"), *GetName(), bAnimate ? TEXT("true") : TEXT("false"));

	OnPowerRestored();

	if (ULCOAchievementSubsystem* Achievements = ULCOAchievementSubsystem::Get(this))
	{
		Achievements->Unlock(TEXT("ACH_POWER_RESTORED"));
	}

	if (!bAnimate)
	{
		return;
	}

	// 켜지기 전 몇 번 깜빡임 (켜짐 → 꺼짐 반복, 마지막은 켜짐)
	if (RestoreFlickerCount > 0)
	{
		SetLightsEnabled(false);
		SetLampsOff(true);
		RestoreFlickerIndex = 0;
		RestoreFlickerStep();
	}

	if (!RestoredDialogueStartNode.IsNone())
	{
		GetWorldTimerManager().SetTimer(RestoredDialogueTimer, this, &ThisClass::StartRestoredDialogue, FMath::Max(RestoredDialogueDelay, 0.01f), false);
	}
}

void ALCOPowerOutageEvent::RestoreFlickerStep()
{
	if (Phase != EPhase::Restored)
	{
		return;
	}

	const int32 StepCount = RestoreFlickerCount * 2 - 1;
	const bool bLightsOn = (RestoreFlickerIndex % 2) == 0;
	SetLightsEnabled(bLightsOn);
	SetLampsOff(!bLightsOn);
	OnLightFlicker(bLightsOn, RestoreFlickerIndex / 2);

	++RestoreFlickerIndex;
	if (RestoreFlickerIndex >= StepCount)
	{
		return;
	}

	const float Interval = FMath::FRandRange(FMath::Min(FlickerIntervalMin, FlickerIntervalMax), FMath::Max(FlickerIntervalMin, FlickerIntervalMax));
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::RestoreFlickerStep, Interval, false);
}

void ALCOPowerOutageEvent::StartRestoredDialogue()
{
	if (Phase == EPhase::Restored)
	{
		QueueDialogue(RestoredDialogueStartNode);
	}
}

void ALCOPowerOutageEvent::ApplyPhaseVisuals()
{
	const bool bSwapped = Phase != EPhase::Idle && Phase != EPhase::Flickering;
	const bool bDark = Phase == EPhase::Dark;

	LCOScare::SetActorsVisible(SwapHideActors, !bSwapped);
	LCOScare::SetActorsVisible(SwapShowActors, bSwapped);
	LCOScare::SetActorsVisible(OutageOnlyActors, bDark);
	if (Phase == EPhase::Dark || Phase == EPhase::Restored)
	{
		// 정전 전에는 손대지 않음 (자동 재생 그대로)
		SetStoppedActorsRunning(!bDark);
	}

	if (Phase != EPhase::Flickering)
	{
		SetLightsEnabled(!bDark);
		SetLampsOff(bDark);
	}
}

void ALCOPowerOutageEvent::LockDoors()
{
	LockedDoorIndices.Reset();
	for (int32 Index = 0; Index < OutageLockedDoors.Num(); ++Index)
	{
		ALCOOpenableBase* Door = OutageLockedDoors[Index];
		if (!IsValid(Door) || Door->IsLocked())
		{
			continue;
		}

		if (bCloseDoorsSilently && Door->Implements<ULCOSaveableActor>())
		{
			// 불러오기 경로로 상태만 맞춤 → 문 종류별로 애니메이션 · 소리 없이 닫힌 모습 (서랍 등 다른 저장 값은 유지)
			FLCOActorSaveState State = ILCOSaveableActor::Execute_SaveActorState(Door);
			State.bIsOpen = false;
			State.bIsLocked = true;
			ILCOSaveableActor::Execute_LoadActorState(Door, State);

			// Timeline으로 여닫는 BP 문은 Set New Time만으로는 모습이 안 바뀜 → 닫힘(0) 위치로 옮기며 Update만 실행 (닫힘 이벤트 · 소리 없음)
			TArray<UTimelineComponent*> Timelines;
			Door->GetComponents(Timelines);
			for (UTimelineComponent* Timeline : Timelines)
			{
				Timeline->Stop();
				Timeline->SetPlaybackPosition(0.f, false, true);
			}
		}
		else
		{
			Door->Close();
			Door->Lock();
		}
		LockedDoorIndices.Add(Index);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s: Lock door %s (Silent = %s)"),
			*GetName(), *Door->GetName(), bCloseDoorsSilently ? TEXT("true") : TEXT("false"));
	}
}

void ALCOPowerOutageEvent::UnlockDoors()
{
	for (const int32 Index : LockedDoorIndices)
	{
		if (OutageLockedDoors.IsValidIndex(Index) && IsValid(OutageLockedDoors[Index]))
		{
			OutageLockedDoors[Index]->Unlock();
		}
	}
	LockedDoorIndices.Reset();
}

void ALCOPowerOutageEvent::SetLightsEnabled(bool bEnabled)
{
	for (AActor* LightActor : LightsToTurnOff)
	{
		if (!IsValid(LightActor))
		{
			continue;
		}

		TArray<ULightComponent*> Lights;
		LightActor->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* Light : Lights)
		{
			Light->SetVisibility(bEnabled);
		}
	}
}

void ALCOPowerOutageEvent::SetStoppedActorsRunning(bool bRunning)
{
	for (AActor* Machine : OutageStoppedActors)
	{
		if (!IsValid(Machine))
		{
			continue;
		}

		TArray<UAudioComponent*> Sounds;
		Machine->GetComponents<UAudioComponent>(Sounds);
		for (UAudioComponent* Sound : Sounds)
		{
			if (!bRunning)
			{
				Sound->Stop();
			}
			else if (Sound->bAutoActivate && !Sound->IsPlaying())
			{
				// 원래 자동 재생되던 소리만 다시 켬
				Sound->Play();
			}
		}
	}
}

void ALCOPowerOutageEvent::CacheLampMaterials()
{
	if (bLampsCached)
	{
		return;
	}
	bLampsCached = true;

	for (AActor* Lamp : LampMeshes)
	{
		if (!IsValid(Lamp))
		{
			continue;
		}

		TArray<UMeshComponent*> Meshes;
		Lamp->GetComponents<UMeshComponent>(Meshes);
		for (UMeshComponent* Mesh : Meshes)
		{
			FLCOOutageLampMaterials& Entry = LampMaterials.AddDefaulted_GetRef();
			Entry.Mesh = Mesh;
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				Entry.Materials.Add(Mesh->GetMaterial(Index));
			}
		}
	}
}

void ALCOPowerOutageEvent::SetLampsOff(bool bOff)
{
	if (!LampOffMaterial || bLampsOff == bOff)
	{
		return;
	}

	// 바꾸기 전에 원래 머티리얼을 기억
	CacheLampMaterials();
	bLampsOff = bOff;

	for (const FLCOOutageLampMaterials& Entry : LampMaterials)
	{
		UMeshComponent* Mesh = Entry.Mesh.Get();
		if (!Mesh)
		{
			continue;
		}

		for (int32 Index = 0; Index < Entry.Materials.Num(); ++Index)
		{
			Mesh->SetMaterial(Index, bOff ? LampOffMaterial.Get() : Entry.Materials[Index].Get());
		}
	}
}

bool ALCOPowerOutageEvent::IsPuzzleSolved() const
{
	if (!IsValid(PowerPuzzle))
	{
		return false;
	}
	if (PowerPuzzle->IsSolved())
	{
		return true;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOPuzzleSubsystem* PuzzleSubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOPuzzleSubsystem>() : nullptr;
	return PuzzleSubsystem && !PowerPuzzle->GetPuzzleID().IsNone() && PuzzleSubsystem->IsPuzzleSolved(PowerPuzzle->GetPuzzleID());
}

FLCOActorSaveState ALCOPowerOutageEvent::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;

	// 깜빡이는 도중이면 정전으로 저장
	State.bIsEnabled = Phase == EPhase::Idle;
	State.bIsOpen = Phase == EPhase::Restored;

	for (const int32 Index : LockedDoorIndices)
	{
		FLCOSavedItem& Saved = State.Items.AddDefaulted_GetRef();
		Saved.ItemID = FName(*FString::FromInt(Index));
		Saved.Quantity = 1;
	}
	return State;
}

void ALCOPowerOutageEvent::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	GetWorldTimerManager().ClearTimer(DialogueTimer);

	if (State.bIsEnabled)
	{
		Phase = EPhase::Idle;
	}
	else
	{
		Phase = State.bIsOpen ? EPhase::Restored : EPhase::Dark;
	}

	// 문의 잠김 상태는 문이 직접 저장 · 복원함. 여기서는 복구 때 풀어 줄 문 번호만 기억
	LockedDoorIndices.Reset();
	for (const FLCOSavedItem& Saved : State.Items)
	{
		if (Saved.ItemID.ToString().IsNumeric())
		{
			LockedDoorIndices.Add(FCString::Atoi(*Saved.ItemID.ToString()));
		}
	}

	ApplyPhaseVisuals();
	SyncBasementObjective();
	OnOutageStateChanged.Broadcast();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPowerOutage] %s LoadActorState (Phase = %d, LockedDoors = %d)"),
		*GetName(), static_cast<int32>(Phase), LockedDoorIndices.Num());
}
