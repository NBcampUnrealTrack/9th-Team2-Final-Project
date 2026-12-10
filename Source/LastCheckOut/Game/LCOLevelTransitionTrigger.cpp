#include "LCOLevelTransitionTrigger.h"
#include "AI/Chasing/LCOChasingManager.h"
#include "Player/LCOPlayerController.h"
#include "EngineUtils.h"
#include "LastCheckOut.h"
#include "Game/LCOGameMode.h"
#include "Story/LCOStorySubsystem.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Kismet/GameplayStatics.h"

ALCOLevelTransitionTrigger::ALCOLevelTransitionTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Cyan;                   // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임
}

void ALCOLevelTransitionTrigger::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	// 문으로만 이동하는 트리거는 겹침 감지가 필요 없음
	if (!bTravelOnOverlap)
	{
		TriggerBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// 목적지 미설정 경고 (배치 실수 확인용)
	if (TargetLevel.IsNull())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOLevelTransitionTrigger] %s: TargetLevel is not set"), *GetName());
	}
}

void ALCOLevelTransitionTrigger::SetTriggerEnabled(bool bEnabled)
{
	bTriggerEnabled = bEnabled;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOLevelTransitionTrigger] %s: Enabled = %s"),
		*GetName(), bTriggerEnabled ? TEXT("true") : TEXT("false"));
}

void ALCOLevelTransitionTrigger::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 플레이어만 반응 (NPC, 물체 무시)
	if (!Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	// 문으로 이동하는 트리거면 볼륨은 무시
	if (!bTravelOnOverlap)
	{
		return;
	}

	TryTravel(OtherActor);
}

bool ALCOLevelTransitionTrigger::IsLocationInside(const FVector& WorldLocation) const
{
	if (!TriggerBox)
	{
		return false;
	}

	const FVector Local = TriggerBox->GetComponentTransform().InverseTransformPositionNoScale(WorldLocation);
	const FVector Extent = TriggerBox->GetScaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

bool ALCOLevelTransitionTrigger::IsTravelBlocked() const
{
	return bBlockTravel && BlockCondition.IsMet(this);
}

void ALCOLevelTransitionTrigger::ShowBlockedMonologue() const
{
	// 대화창 대사가 지정되어 있으면 우선 (실패하면 독백)
	if (!BlockedDialogueID.IsNone() && !BlockedDialogueNode.IsNone())
	{
		const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
		const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		if (Dialogue && Dialogue->StartDialogue(BlockedDialogueID, BlockedDialogueNode, UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			return;
		}

		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOLevelTransitionTrigger] %s: Blocked dialogue %s / %s failed, show monologue"),
			*GetName(), *BlockedDialogueID.ToString(), *BlockedDialogueNode.ToString());
	}

	ULCOMonologueSubsystem::ShowMonologueByKey(this, BlockedMonologueKey);
}

bool ALCOLevelTransitionTrigger::TryTravel(AActor* Traveler)
{
	if (!bTriggerEnabled || bHasTriggered || TargetLevel.IsNull())
	{
		return false;
	}

	for (TActorIterator<ALCOChasingManager> It(GetWorld()); It; ++It)
	{
		if (It->IsChasing() || It->IsCaughtSequenceActive()) return false;
	}

	const APawn* TravelerPawn = Cast<APawn>(Traveler);
	const ALCOPlayerController* TravelController = TravelerPawn ? Cast<ALCOPlayerController>(TravelerPawn->GetController()) : nullptr;
	if (TravelController && (TravelController->IsPhoneMenuOpen() || TravelController->IsContainerOpen() || TravelController->IsLoadingActive()))
	{
		return false;
	}

	// 지금은 갈 수 없는 곳 (예: 1막 별관) → 이동 대신 독백
	if (IsTravelBlocked())
	{
		ShowBlockedMonologue();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOLevelTransitionTrigger] %s: Travel blocked"), *GetName());
		return false;
	}

	ALCOGameMode* LCOGameMode = GetWorld()->GetAuthGameMode<ALCOGameMode>();
	if (!LCOGameMode)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOLevelTransitionTrigger] %s: LCOGameMode not found"), *GetName());
		return false;
	}

	bHasTriggered = true;

	// 챕터 클리어 조건이 되면 이동하지 않고 챕터 클리어 (이후 처리는 GameMode)
	if (bCompleteChapterIfReady)
	{
		ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
		if (StorySubsystem && StorySubsystem->CanCompleteChapter2())
		{
			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOLevelTransitionTrigger] %s: Chapter complete -> no travel"), *GetName());
			StorySubsystem->TryCompleteChapter2();
			return true;
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOLevelTransitionTrigger] %s: Travel to %s (Entry = %s)"),
		*GetName(), *TargetLevel.ToString(), *TargetPlayerStartTag.ToString());

	// 맵 이동 전에 완료해야 도착 자동 저장 / 다음 맵에 반영됨
	if (!ObjectiveToComplete.IsNone())
	{
		if (ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			if (StorySubsystem->IsCurrentObjective(ObjectiveToComplete))
			{
				StorySubsystem->CompleteObjective(ObjectiveToComplete);
			}
		}
	}

	// 이정표 목표 달성 기록 (맵 이동 전에 기록해야 도착 자동 저장에 포함됨)
	if (bCompletesWaypointObjective)
	{
		const APawn* PlayerPawn = Cast<APawn>(Traveler);
		const APlayerController* PlayerController = PlayerPawn ? Cast<APlayerController>(PlayerPawn->GetController()) : nullptr;
		if (const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr)
		{
			if (ULCOObjectiveGuideSubsystem* GuideSubsystem = LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>())
			{
				GuideSubsystem->NotifyLeavingMapByTransition();
			}
		}
	}

	// 인벤토리, 퀵슬롯, 시점 보관 + 맵 이동은 GameMode가 처리
	LCOGameMode->TravelToLevel(TargetLevel, TargetPlayerStartTag);
	return true;
}

FLCOActorSaveState ALCOLevelTransitionTrigger::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = bTriggerEnabled;
	return State;
}

void ALCOLevelTransitionTrigger::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bTriggerEnabled = State.bIsEnabled;
}
