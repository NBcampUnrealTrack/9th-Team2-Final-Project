#include "Game/LCOPassingFigureScare.h"
#include "Core/LCOAudio.h"
#include "LastCheckOut.h"
#include "Animation/AnimationAsset.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Game/LCOViewFocusComponent.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/LCOInteractComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/LCOPlayerCharacter.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/LCODialogueSubsystem.h"

ALCOPassingFigureScare::ALCOPassingFigureScare()
{
	// 형체가 움직이는 동안만 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// 시점 대상 위치를 액터 바운드로 잡으므로 작은 박스를 루트로 둠
	FocusPoint = CreateDefaultSubobject<UBoxComponent>(TEXT("FocusPoint"));
	SetRootComponent(FocusPoint);
	FocusPoint->SetBoxExtent(FVector(10.f, 10.f, 10.f));
	FocusPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FocusPoint->SetGenerateOverlapEvents(false);
	FocusPoint->ShapeColor = FColor::Purple;
	FocusPoint->SetHiddenInGame(true);

	// 이 액터 위치(형체가 지나가는 길 가운데) 쪽으로 빠르게 시점을 돌림. 줌 없음
	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
	ViewFocus->TurnSpeed = 6.f;
	ViewFocus->ZoomFOV = 0.f;
	ViewFocus->FocusBone = NAME_None;
}

void ALCOPassingFigureScare::BeginPlay()
{
	Super::BeginPlay();

	SetFigureVisible(false);

	// 세이브에서 이미 켜졌거나 발생했으면 LoadActorState가 상태를 맞춤
	if (!bArmed && !bHasTriggered)
	{
		BindRequiredActors(true);
	}

	// 배치 실수 확인용
	if (!IsValid(FigureActor) || RequiredInteractedActors.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPassingFigureScare] %s: FigureActor = %s, RequiredInteractedActors = %d"),
			*GetName(), *GetNameSafe(FigureActor), RequiredInteractedActors.Num());
	}
}

void ALCOPassingFigureScare::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SequenceTimer);
	UnbindDialogue();
	BindRequiredActors(false);
	Super::EndPlay(EndPlayReason);
}

void ALCOPassingFigureScare::BindRequiredActors(bool bBind)
{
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
			if (bBind)
			{
				InteractComponent->OnInteracted.AddUniqueDynamic(this, &ThisClass::HandleRequiredInteracted);
			}
			else
			{
				InteractComponent->OnInteracted.RemoveDynamic(this, &ThisClass::HandleRequiredInteracted);
			}
		}
	}
}

void ALCOPassingFigureScare::HandleRequiredInteracted(ULCOInteractComponent* Component, AActor* Interactor)
{
	if (bArmed || bHasTriggered || !Cast<ALCOPlayerCharacter>(Interactor))
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPassingFigureScare] %s: Condition not met"), *GetName());
		return;
	}

	bArmed = true;
	BindRequiredActors(false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPassingFigureScare] %s: Armed"), *GetName());

	// 상호작용 직후 대화창이 열리므로 한 프레임 뒤에 대화 여부 확인
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::CheckDialogueThenStart);
}

void ALCOPassingFigureScare::CheckDialogueThenStart()
{
	if (bHasTriggered)
	{
		return;
	}

	if (bWaitDialogueFinished)
	{
		const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
		const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
		ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		if (DialogueSubsystem && DialogueSubsystem->IsDialogueActive())
		{
			BoundDialogueSubsystem = DialogueSubsystem;
			DialogueSubsystem->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
			return;
		}
	}

	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::BeginSequence, FMath::Max(StartDelay, 0.01f), false);
}

void ALCOPassingFigureScare::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	UnbindDialogue();
	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::BeginSequence, FMath::Max(StartDelay, 0.01f), false);
}

void ALCOPassingFigureScare::UnbindDialogue()
{
	if (ULCODialogueSubsystem* DialogueSubsystem = BoundDialogueSubsystem.Get())
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleAfterDialogueFinished);
	}
	BoundDialogueSubsystem.Reset();
}

void ALCOPassingFigureScare::BeginSequence()
{
	if (bHasTriggered)
	{
		return;
	}
	bHasTriggered = true;

	// 이동 / 시점을 잠그고 형체가 지나갈 곳으로 시점 회전 (해제는 EndSequence에서)
	ViewFocus->StartFocus(this, 0.f);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPassingFigureScare] %s: Sequence started"), *GetName());

	GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::StartFigure, FMath::Max(FigureLeadTime, 0.01f), false);
}

void ALCOPassingFigureScare::StartFigure()
{
	MoveElapsed = 0.f;
	bFigureMoving = true;
	ApplyFigureTransform(0.f);
	SetFigureVisible(true);

	if (IsValid(FigureActor))
	{
		if (RunAnimation)
		{
			if (USkeletalMeshComponent* SkeletalMesh = FigureActor->FindComponentByClass<USkeletalMeshComponent>())
			{
				SkeletalMesh->PlayAnimation(RunAnimation, true);
				SkeletalMesh->SetPlayRate(RunAnimationRate);
			}
		}

		if (PassSound)
		{
			UGameplayStatics::SpawnSoundAttached(PassSound, FigureActor->GetRootComponent());
		}
	}

	if (StingerSound)
	{
		LCOAudio::PlayGameplaySound2D(this, StingerSound);
	}

	SetActorTickEnabled(true);
	OnFigureStarted();
}

void ALCOPassingFigureScare::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bFigureMoving)
	{
		SetActorTickEnabled(false);
		return;
	}

	MoveElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(MoveElapsed / FMath::Max(MoveDuration, 0.05f), 0.f, 1.f);
	ApplyFigureTransform(Alpha);

	if (Alpha >= 1.f)
	{
		FinishFigure();
	}
}

void ALCOPassingFigureScare::ApplyFigureTransform(float Alpha)
{
	if (!IsValid(FigureActor))
	{
		return;
	}

	// 경로: 출발점 → 이 액터 바로 아래(StartPoint 높이) → 도착점. 선반 모서리를 돌아 들어가는 꺾인 길
	// 이 액터를 StartPoint ~ EndPoint 일직선 위에 두면 그냥 직선
	const FTransform& ActorTransform = GetActorTransform();
	const FVector P0 = ActorTransform.TransformPosition(StartPoint);
	const FVector P1 = ActorTransform.TransformPosition(FVector(0.f, 0.f, StartPoint.Z));
	const FVector P2 = ActorTransform.TransformPosition(EndPoint);

	const float Length0 = FVector::Dist(P0, P1);
	const float Length1 = FVector::Dist(P1, P2);
	const float TotalLength = FMath::Max(Length0 + Length1, KINDA_SMALL_NUMBER);
	const float Distance = Alpha * TotalLength;

	FVector Location;
	FVector Direction;
	if (Distance <= Length0 && Length0 > KINDA_SMALL_NUMBER)
	{
		Location = FMath::Lerp(P0, P1, Distance / Length0);
		Direction = P1 - P0;
	}
	else
	{
		const float SegmentAlpha = Length1 > KINDA_SMALL_NUMBER ? (Distance - Length0) / Length1 : 1.f;
		Location = FMath::Lerp(P1, P2, FMath::Clamp(SegmentAlpha, 0.f, 1.f));
		Direction = P2 - P1;
	}

	FRotator FacingRotation = Direction.GetSafeNormal2D().Rotation();
	FacingRotation.Yaw += FigureYawOffset;
	FigureActor->SetActorLocationAndRotation(Location, FacingRotation);
}

void ALCOPassingFigureScare::FinishFigure()
{
	bFigureMoving = false;
	SetActorTickEnabled(false);
	SetFigureVisible(false);
	OnFigureFinished();

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPassingFigureScare] %s: Figure passed"), *GetName());

	// 대사가 있으면 대사가 끝날 때까지 시점 잠금 유지
	if (!DialogueID.IsNone())
	{
		GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::StartAfterDialogue, FMath::Max(DialogueDelay, 0.01f), false);
	}
	else if (HoldAfterTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(SequenceTimer, this, &ThisClass::EndSequence, HoldAfterTime, false);
	}
	else
	{
		EndSequence();
	}
}

void ALCOPassingFigureScare::StartAfterDialogue()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!DialogueSubsystem)
	{
		EndSequence();
		return;
	}

	BoundDialogueSubsystem = DialogueSubsystem;
	DialogueSubsystem->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleAfterDialogueFinished);
	if (!DialogueSubsystem->StartDialogue(DialogueID, DialogueStartNode, PlayerController->GetPawn()))
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPassingFigureScare] %s: Failed to start dialogue %s (%s)"),
			*GetName(), *DialogueID.ToString(), *DialogueStartNode.ToString());
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleAfterDialogueFinished);
		BoundDialogueSubsystem.Reset();
		EndSequence();
	}
}

void ALCOPassingFigureScare::HandleAfterDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID != DialogueID)
	{
		return;
	}

	if (ULCODialogueSubsystem* DialogueSubsystem = BoundDialogueSubsystem.Get())
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleAfterDialogueFinished);
	}
	BoundDialogueSubsystem.Reset();
	EndSequence();
}

void ALCOPassingFigureScare::EndSequence()
{
	ViewFocus->StopFocus();
}

void ALCOPassingFigureScare::SetFigureVisible(bool bVisible)
{
	if (!IsValid(FigureActor))
	{
		return;
	}

	TArray<TObjectPtr<AActor>> Figures;
	Figures.Add(FigureActor);
	LCOScare::SetActorsVisible(Figures, bVisible);
}

FLCOActorSaveState ALCOPassingFigureScare::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	State.bIsOpen = bArmed;
	return State;
}

void ALCOPassingFigureScare::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bHasTriggered = !State.bIsEnabled;

	// 상호작용은 했지만 연출 전에 저장된 경우도 이미 지나간 것으로 처리 (다시 조사해도 반복하지 않음)
	if (State.bIsOpen || bHasTriggered)
	{
		bArmed = true;
		bHasTriggered = true;
		BindRequiredActors(false);
	}

	SetFigureVisible(false);
}
