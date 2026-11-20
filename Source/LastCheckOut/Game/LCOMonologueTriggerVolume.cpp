#include "Game/LCOMonologueTriggerVolume.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/LCOMonologueSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Engine/LocalPlayer.h"

ALCOMonologueTriggerVolume::ALCOMonologueTriggerVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(200.f, 200.f, 150.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Cyan;                   // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임
}

void ALCOMonologueTriggerVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	// 배치 실수 확인용
	if (MonologueKeys.IsEmpty() && DialogueID.IsNone())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOMonologueTrigger] %s: MonologueKeys / DialogueID are empty"), *GetName());
	}
}

void ALCOMonologueTriggerVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StartTimer);

	Super::EndPlay(EndPlayReason);
}

void ALCOMonologueTriggerVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bHasPlayed || GetWorldTimerManager().IsTimerActive(StartTimer) || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	// 다른 입구에서 이미 나왔으면 이 볼륨도 끝난 것으로 처리
	if (IsOnceFlagSet())
	{
		bHasPlayed = true;

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOMonologueTrigger] %s: Skipped (%s already set)"), *GetName(), *OnceStateFlag.ToString());
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOMonologueTrigger] %s: Condition not met"), *GetName());
		return;
	}

	if (StartDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(StartTimer, this, &ThisClass::PlayMonologue, StartDelay, false);
	}
	else
	{
		PlayMonologue();
	}
}

void ALCOMonologueTriggerVolume::PlayMonologue()
{
	// 딜레이 중 다른 입구 볼륨이 먼저 띄웠으면 무시
	if (bHasPlayed || IsOnceFlagSet())
	{
		bHasPlayed = true;
		return;
	}

	bHasPlayed = true;

	// 여러 줄이면 독백 UI가 순서대로 이어서 표시
	for (const FName& MonologueKey : MonologueKeys)
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, MonologueKey);
	}

	if (!DialogueID.IsNone())
	{
		APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
		ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
		if (ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr)
		{
			const bool bStarted = DialogueSubsystem->StartDialogue(DialogueID, DialogueStartNode, UGameplayStatics::GetPlayerPawn(this, 0));

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOMonologueTrigger] %s: StartDialogue %s / %s (Started = %s)"),
				*GetName(), *DialogueID.ToString(), *DialogueStartNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));
		}
	}

	if (MonologueSound)
	{
		UGameplayStatics::PlaySound2D(this, MonologueSound);
	}

	if (!OnceStateFlag.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		if (ULCOStorySubsystem* StorySubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			StorySubsystem->SetStateFlag(OnceStateFlag);
		}
	}

	OnMonologuePlayed();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOMonologueTrigger] %s: Played (Keys = %d, StateFlag = %s)"),
		*GetName(), MonologueKeys.Num(), *OnceStateFlag.ToString());
}

bool ALCOMonologueTriggerVolume::IsOnceFlagSet() const
{
	if (OnceStateFlag.IsNone())
	{
		return false;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOStorySubsystem* StorySubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return StorySubsystem && StorySubsystem->HasStateFlag(OnceStateFlag);
}

FLCOActorSaveState ALCOMonologueTriggerVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasPlayed;
	return State;
}

void ALCOMonologueTriggerVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	if (!State.bIsEnabled)
	{
		bHasPlayed = true;

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOMonologueTrigger] %s: Restored as played"), *GetName());
	}
}
