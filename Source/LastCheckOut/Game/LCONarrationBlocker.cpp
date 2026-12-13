#include "Game/LCONarrationBlocker.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Interaction/LCOOpenableBase.h"
#include "Interaction/LCOInteractComponent.h"

namespace
{
	const FName HotelBeforeTrailLine(TEXT("HOTEL_BLOCK_BEFORE_TRAIL"));
	const FName HotelManagerLine(TEXT("HOTEL_BLOCK_MANAGER_01"));
	const FName HotelTrailLine(TEXT("HOTEL_BLOCK_TRAIL_01"));
	const FName HotelSenseTryLine(TEXT("HOTEL_BLOCK_SENSE_TRY"));
	const FName SensePracticeEntranceTag(TEXT("SensePracticeEntrance"));
}

ALCONarrationBlocker::ALCONarrationBlocker()
{
	PrimaryActorTick.bCanEverTick = false;

	// 투명 벽: Pawn만 막고 나머지(카메라, 시야, 물체)는 무시
	BlockBox = CreateDefaultSubobject<UBoxComponent>(TEXT("BlockBox"));
	SetRootComponent(BlockBox);
	BlockBox->SetBoxExtent(FVector(20.f, 200.f, 200.f));
	BlockBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BlockBox->SetCollisionObjectType(ECC_WorldStatic);
	BlockBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	BlockBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	BlockBox->SetCanEverAffectNavigation(false);
	BlockBox->ShapeColor = FColor::Red;
	BlockBox->SetHiddenInGame(true);

	// 감지 영역: 벽보다 조금 넓게
	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(BlockBox);
	TriggerBox->SetBoxExtent(FVector(80.f, 260.f, 200.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetCanEverAffectNavigation(false);
	TriggerBox->ShapeColor = FColor::Orange;
	TriggerBox->SetHiddenInGame(true);
}

void ALCONarrationBlocker::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 벽 크기를 바꾸면 감지 영역도 같이 맞춤
	const FVector WallExtent = BlockBox->GetUnscaledBoxExtent();
	TriggerBox->SetBoxExtent(FVector(WallExtent.X + TriggerPadding, WallExtent.Y + TriggerPadding, WallExtent.Z));
}

void ALCONarrationBlocker::BeginPlay()
{
	Super::BeginPlay();

	if (ActorHasTag(SensePracticeEntranceTag))
	{
		// The tutorial wall also occludes the interaction trace to the travel doors.
		BlockBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	TriggerBox->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);

	// 잠근 문을 건드리면 대사
	for (ALCOOpenableBase* Door : LockedDoors)
	{
		if (!IsValid(Door))
		{
			continue;
		}

		TArray<ULCOInteractComponent*> InteractComps;
		Door->GetComponents<ULCOInteractComponent>(InteractComps);
		for (ULCOInteractComponent* Comp : InteractComps)
		{
			Comp->OnInteracted.AddDynamic(this, &ThisClass::HandleDoorInteracted);
		}
	}

	// 배치 실수 확인용
	if (LineKeys.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCONarrationBlocker] %s: LineKeys is empty"), *GetName());
	}

	bIsBlocking = !ShouldBlock();   // SetBlocking이 무조건 반영되도록 반대값으로 시작
	RefreshBlockState();

	GetWorldTimerManager().SetTimer(CheckTimer, this, &ThisClass::HandleCheckTimer, CheckInterval, true);
}

void ALCONarrationBlocker::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);

	Super::EndPlay(EndPlayReason);
}

bool ALCONarrationBlocker::ShouldBlock() const
{
	if (LineKeys.Contains(HotelBeforeTrailLine))
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOTutorialSubsystem* Tutorials = GameInstance ? GameInstance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
		if (Tutorials && !Tutorials->GetSensePracticeBlockerLine(GetWorld()).IsNone())
		{
			return true;
		}
	}

	const bool bMet = Condition.IsMet(this);
	return Mode == ELCOBlockerMode::BlockUntilMet ? !bMet : bMet;
}

void ALCONarrationBlocker::RefreshBlockState()
{
	SetBlocking(ShouldBlock());
	SyncLockedDoors();
}

void ALCONarrationBlocker::SyncLockedDoors()
{
	for (ALCOOpenableBase* Door : LockedDoors)
	{
		if (IsValid(Door) && Door->IsLocked() != bIsBlocking)
		{
			// 연출 없이 상태만 바꿈 (막는 동안 열려 있던 문은 닫힌 상태로 잠금)
			Door->SetInitialState(bIsBlocking ? false : Door->IsOpen(), bIsBlocking);
		}
	}
}

void ALCONarrationBlocker::SetBlocking(bool bBlock)
{
	if (bIsBlocking == bBlock)
	{
		return;
	}

	bIsBlocking = bBlock;

	// 벽을 안 쓰면 항상 꺼 둠
	const bool bWallOn = bBlock && bUseWall;
	BlockBox->SetCollisionEnabled(bWallOn ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);

	// 열려 있는 동안엔 대사도 안 나오게 감지도 끔 (다시 막히면 처음 대사부터)
	TriggerBox->SetCollisionEnabled(bWallOn ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (!bBlock)
	{
		OverlappingPlayer.Reset();
		NextLineIndex = 0;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCONarrationBlocker] %s: Blocking = %s"), *GetName(), bBlock ? TEXT("true") : TEXT("false"));
}

void ALCONarrationBlocker::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(OtherActor);
	if (!Player)
	{
		return;
	}

	OverlappingPlayer = Player;

	// 막 바뀌었을 수 있으니 닿는 순간 한 번 더 확인
	RefreshBlockState();
	if (bIsBlocking)
	{
		TryShowNextLine(false);
	}
}

void ALCONarrationBlocker::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (OtherActor && OtherActor == OverlappingPlayer.Get())
	{
		OverlappingPlayer.Reset();
	}
}

void ALCONarrationBlocker::HandleDoorInteracted(ULCOInteractComponent* Component, AActor* Interactor)
{
	if (!Cast<ALCOPlayerCharacter>(Interactor))
	{
		return;
	}

	// 막 바뀌었을 수 있으니 한 번 더 확인 (풀렸으면 문이 그냥 열림)
	RefreshBlockState();
	if (bIsBlocking)
	{
		TryShowNextLine(false);
	}
}

void ALCONarrationBlocker::HandleCheckTimer()
{
	RefreshBlockState();

	// 벽에 붙어서 계속 밀고 있으면 쿨타임마다 다음 대사
	if (bIsBlocking && OverlappingPlayer.IsValid())
	{
		TryShowNextLine(true);
	}
}

void ALCONarrationBlocker::TryShowNextLine(bool bRequireMovement)
{
	if (LineKeys.IsEmpty())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastLineTime < LineCooldown)
	{
		return;
	}

	if (bRequireMovement)
	{
		const ALCOPlayerCharacter* Player = OverlappingPlayer.Get();
		if (!Player || Player->GetVelocity().Size2D() < MinMoveSpeedForRepeat)
		{
			return;
		}
	}

	const int32 NumLines = LineKeys.Num();
	const int32 StartIndex = FMath::Clamp(NextLineIndex, 0, NumLines - 1);
	int32 Index = INDEX_NONE;
	for (int32 Attempt = 0; Attempt < NumLines; ++Attempt)
	{
		const int32 ForwardIndex = StartIndex + Attempt;
		// After the end, looping scans from zero; non-looping falls back through earlier lines in reverse.
		const int32 CandidateIndex = ForwardIndex < NumLines
			? ForwardIndex
			: (bLoopLines ? ForwardIndex - NumLines : NumLines - Attempt - 1);
		if (bCompletedFirstCycle && FirstCycleOnlyLineKeys.Contains(LineKeys[CandidateIndex]))
		{
			continue;
		}
		Index = CandidateIndex;
		break;
	}
	if (Index == INDEX_NONE) return;

	const FText Text = ResolveLineText(LineKeys[Index]);
	if (Text.IsEmpty())
	{
		return;
	}

	// 앞 대사가 남아 있어도 바로 교체
	ULCOMonologueSubsystem::ShowMonologueImmediate(this, Text);
	LastLineTime = Now;

	if (Index < NumLines - 1)
	{
		NextLineIndex = Index + 1;
	}
	else
	{
		bCompletedFirstCycle = true;
		NextLineIndex = bLoopLines ? 0 : Index;
	}
}

FText ALCONarrationBlocker::ResolveLineText(FName Key) const
{
	if (Key.IsNone())
	{
		return FText::GetEmpty();
	}

	const UGameInstance* GameInstance = GetGameInstance();
	if (Key == HotelBeforeTrailLine || Key == HotelSenseTryLine)
	{
		const ULCOTutorialSubsystem* Tutorials = GameInstance ? GameInstance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
		const FName SenseLine = Tutorials ? Tutorials->GetSensePracticeBlockerLine(GetWorld()) : NAME_None;
		if (!SenseLine.IsNone())
		{
			Key = SenseLine;
		}
		else if (Key == HotelBeforeTrailLine)
		{
			const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
			Key = Notebook && Notebook->HasEntry(TEXT("E01")) ? HotelTrailLine : HotelManagerLine;
		}
	}

	if (Key == HotelTrailLine || Key == HotelManagerLine)
	{
		const APlayerController* PC = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
		const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		const ULCOObjectiveGuideSubsystem* Guide = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
		if (Guide && Guide->GetActiveObjectives().ContainsByPredicate([](const FLCOActiveObjective& Objective)
		{
			return Objective.Track == ELCOObjectiveTrack::Main && Objective.ObjectiveKey == FName(TEXT("OBJECTIVE_C1_REPORT_COMPANY"));
		}))
		{
			Key = TEXT("HOTEL_BLOCK_REPORT_01");
		}
	}

	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (!Localization)
	{
		return FText::FromName(Key);
	}

	// 대사 CSV(Dialogue_*.csv) 우선, 없으면(키 그대로 돌아오면) UI.csv
	const FText DialogueText = Localization->GetDialogueText(Key);
	if (!DialogueText.IsEmpty() && !DialogueText.ToString().Equals(Key.ToString()))
	{
		return DialogueText;
	}

	return Localization->GetUIText(Key);
}
