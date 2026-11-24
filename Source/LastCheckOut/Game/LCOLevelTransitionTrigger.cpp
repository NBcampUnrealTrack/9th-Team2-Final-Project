#include "LCOLevelTransitionTrigger.h"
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

	if (!bTriggerEnabled || bHasTriggered || TargetLevel.IsNull())
	{
		return;
	}

	// 지금은 갈 수 없는 곳 (예: 1막 별관) → 이동 대신 독백
	if (bBlockTravel && BlockCondition.IsMet(this))
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, BlockedMonologueKey);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOLevelTransitionTrigger] %s: Travel blocked"), *GetName());
		return;
	}

	ALCOGameMode* LCOGameMode = GetWorld()->GetAuthGameMode<ALCOGameMode>();
	if (!LCOGameMode)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOLevelTransitionTrigger] %s: LCOGameMode not found"), *GetName());
		return;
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
			return;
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
		const APawn* PlayerPawn = Cast<APawn>(OtherActor);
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
