#include "AI/LCOBTTask_DoActivity.h"

#include "AIController.h"
#include "AI/Activity/LCOActivitySpot.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Interaction/LCOOpenableBase.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NPC/LCONPCBase.h"
#include "TimerManager.h"

namespace
{
	// 머리 위 디버그 문구에 표시할 동작 이름
	const TCHAR* GetStepTypeName(ELCOActivityStepType Type)
	{
		switch (Type)
		{
		case ELCOActivityStepType::MoveToSlot: return TEXT("MoveToSlot");
		case ELCOActivityStepType::FaceSlotDirection: return TEXT("FaceSlotDirection");
		case ELCOActivityStepType::PlayMontage: return TEXT("PlayMontage");
		case ELCOActivityStepType::Wait: return TEXT("Wait");
		case ELCOActivityStepType::WaitUntilPlayerNear: return TEXT("WaitUntilPlayerNear");
		case ELCOActivityStepType::WaitUntilPlayerFar: return TEXT("WaitUntilPlayerFar");
		case ELCOActivityStepType::FacePlayer: return TEXT("FacePlayer");
		case ELCOActivityStepType::OpenDoor: return TEXT("OpenDoor");
		case ELCOActivityStepType::CloseDoor: return TEXT("CloseDoor");
		case ELCOActivityStepType::GrabProp: return TEXT("GrabProp");
		case ELCOActivityStepType::ReleaseProp: return TEXT("ReleaseProp");
		}
		return TEXT("Unknown");
	}
}

#pragma region 태스크 진입과 종료

ULCOBTTask_DoActivity::ULCOBTTask_DoActivity()
{
	NodeName = TEXT("Do Activity");

	// NPC마다 진행 상태(동작 순서, 타이머)를 따로 가진다.
	bCreateNodeInstance = true;
}

EBTNodeResult::Type ULCOBTTask_DoActivity::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AI = OwnerComp.GetAIOwner();
	ALCONPCBase* NPC = AI ? Cast<ALCONPCBase>(AI->GetPawn()) : nullptr;
	if (!AI || !NPC)
	{
		return EBTNodeResult::Failed;
	}

	// 루틴이 꺼져 있으면 바로 실패해 BT의 다음 분기(예: 일반 순찰 대기)로 넘어간다.
	if (!NPC->IsRoutineEnabled())
	{
		return EBTNodeResult::Failed;
	}

	CachedOwnerComp = &OwnerComp;
	CachedAI = AI;
	CachedNPC = NPC;
	StepIndex = -1;

	// 루틴에서 다음 지점을 고르고 예약한다. 없거나 사용 중이면 잠시 뒤 다음 지점으로 다시 시도한다.
	ALCOActivitySpot* Spot = NPC->GetNextRoutineSpot();
	if (!Spot || !Spot->TryReserve(NPC))
	{
		CachedSpot.Reset();
		FinishAfter(RetryDelay);
		return EBTNodeResult::InProgress;
	}

	CachedSpot = Spot;

	// 이 지점의 OpenDoor/CloseDoor 단계가 다루는 문은 NPC가 자동으로 열지 않는다. (문 여는 연출을 지키기 위해)
	NPC->SetScriptedDoor(Spot->GetLinkedDoor());
	NPC->SetWalkSpeed();
	AI->ReceiveMoveCompleted.AddUniqueDynamic(this, &ULCOBTTask_DoActivity::OnMoveCompleted);

	ScheduleNextStep(0.f);
	return EBTNodeResult::InProgress;
}

EBTNodeResult::Type ULCOBTTask_DoActivity::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (AAIController* AI = CachedAI.Get())
	{
		AI->StopMovement();
	}
	if (ALCONPCBase* NPC = CachedNPC.Get())
	{
		NPC->StopAnimMontage();
	}

	Cleanup();
	return EBTNodeResult::Aborted;
}

FString ULCOBTTask_DoActivity::GetStaticDescription() const
{
	return TEXT("NPC Routine: go to next Activity Spot and run its steps");
}

void ULCOBTTask_DoActivity::FinishAfter(float Delay)
{
	const ALCONPCBase* NPC = CachedNPC.Get();
	UWorld* World = NPC ? NPC->GetWorld() : nullptr;
	if (!World)
	{
		FinishActivity();
		return;
	}

	World->GetTimerManager().SetTimer(StepTimer, FTimerDelegate::CreateUObject(this, &ULCOBTTask_DoActivity::FinishActivity), FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
}

void ULCOBTTask_DoActivity::FinishActivity()
{
	UBehaviorTreeComponent* OwnerComp = CachedOwnerComp.Get();
	Cleanup();

	if (OwnerComp)
	{
		FinishLatentTask(*OwnerComp, EBTNodeResult::Succeeded);
	}
}

void ULCOBTTask_DoActivity::ContinueToNextSpot()
{
	ALCONPCBase* NPC = CachedNPC.Get();
	ALCOActivitySpot* PrevSpot = CachedSpot.Get();
	if (!NPC || !PrevSpot)
	{
		FinishActivity();
		return;
	}

	// 같은 지점을 다시 고를 수도 있으니 먼저 놓는다.
	PrevSpot->Release(NPC);
	CachedSpot.Reset();

	ALCOActivitySpot* NextSpot = NPC->GetNextRoutineSpot();
	if (!NextSpot || !NextSpot->TryReserve(NPC))
	{
		// 다음 지점이 없거나 사용 중이면 처음 진입할 때와 같이 잠시 뒤 다시 시도한다.
		FinishAfter(RetryDelay);
		return;
	}

	CachedSpot = NextSpot;
	StepIndex = -1;
	NPC->SetScriptedDoor(NextSpot->GetLinkedDoor());
	NPC->SetWalkSpeed();

	// 타이머를 거치지 않고 바로 이동을 요청해서 가속이 끊기는 프레임을 없앤다.
	RunNextStep();
}

void ULCOBTTask_DoActivity::Cleanup()
{
	if (const ALCONPCBase* NPC = CachedNPC.Get())
	{
		if (UWorld* World = NPC->GetWorld())
		{
			World->GetTimerManager().ClearTimer(StepTimer);
			World->GetTimerManager().ClearTimer(FaceTimer);
		}
	}

	if (AAIController* AI = CachedAI.Get())
	{
		AI->ReceiveMoveCompleted.RemoveDynamic(this, &ULCOBTTask_DoActivity::OnMoveCompleted);
	}

	if (ALCOActivitySpot* Spot = CachedSpot.Get())
	{
		Spot->Release(CachedNPC.Get());
	}
	CachedSpot.Reset();

	// 반복 재생하던 몽타주가 걸어가는 중에도 이어지지 않도록 멈춘다. (CachedNPC가 남아 있는 지금 해야 한다)
	StopLoopingMontage();

	if (ALCONPCBase* NPC = CachedNPC.Get())
	{
		NPC->SetDebugStatus(TEXT("Idle"));
		NPC->ClearHeadLookTarget();
		NPC->SetScriptedDoor(nullptr);
	}
}

void ULCOBTTask_DoActivity::StopLoopingMontage()
{
	UAnimMontage* Montage = LoopingMontage.Get();
	LoopingMontage.Reset();

	ALCONPCBase* NPC = CachedNPC.Get();
	if (Montage && NPC)
	{
		NPC->StopAnimMontage(Montage);
	}
}

#pragma endregion

#pragma region 동작 실행

void ULCOBTTask_DoActivity::ScheduleNextStep(float Delay)
{
	const ALCONPCBase* NPC = CachedNPC.Get();
	if (!NPC)
	{
		return;
	}

	UWorld* World = NPC->GetWorld();
	if (!World)
	{
		return;
	}

	World->GetTimerManager().SetTimer(StepTimer, FTimerDelegate::CreateUObject(this, &ULCOBTTask_DoActivity::RunNextStep), FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
}

void ULCOBTTask_DoActivity::RunNextStep()
{
	ALCONPCBase* NPC = CachedNPC.Get();
	AAIController* AI = CachedAI.Get();
	ALCOActivitySpot* Spot = CachedSpot.Get();
	if (!NPC || !AI || !Spot)
	{
		FinishActivity();
		return;
	}

	// 대화 중에는 대화가 끝날 때까지 기다린다.
	if (NPC->IsInConversation())
	{
		NPC->SetDebugStatus(TEXT("Conversation"));
		ScheduleNextStep(0.5f);
		return;
	}

	// 다른 동작으로 넘어갈 때 이전 동작의 회전(따라 보기)을 끝낸다. 같은 대기 동작을 다시 확인하는 중에는 유지한다.
	const bool bRepeat = bRepeatingStep;
	bRepeatingStep = false;
	if (!bRepeat)
	{
		NPC->GetWorldTimerManager().ClearTimer(FaceTimer);
	}

	++StepIndex;
	const TArray<FLCOActivityStep>& Steps = Spot->GetSteps();
	if (!Steps.IsValidIndex(StepIndex))
	{
		// 경유 지점이면 멈추지 않고 다음 지점으로 이어 간다.
		if (Spot->IsPassThrough())
		{
			ContinueToNextSpot();
			return;
		}

		FinishActivity();
		return;
	}

	const FLCOActivityStep& Step = Steps[StepIndex];

	// 머리 위에 현재 동작과 지점 이름을 표시한다.
	NPC->SetDebugStatus(FString::Printf(TEXT("%s\n%s"), GetStepTypeName(Step.Type), *Spot->GetDisplayName()));

	switch (Step.Type)
	{
	case ELCOActivityStepType::MoveToSlot:
	{
		// 걸어가기 시작하면 머리는 정면으로 돌아오고, 반복하던 몽타주도 멈춘다.
		NPC->ClearHeadLookTarget();
		StopLoopingMontage();

		const EPathFollowingRequestResult::Type Request = AI->MoveToLocation(Spot->GetSlotLocation(), Spot->GetAcceptRadius(), true, true, true, false);
		if (Request == EPathFollowingRequestResult::AlreadyAtGoal)
		{
			ScheduleNextStep(0.f);
		}
		else if (Request == EPathFollowingRequestResult::Failed)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOBTTask_DoActivity] %s cannot reach %s."), *GetNameSafe(NPC), *GetNameSafe(Spot));
			FinishAfter(RetryDelay);
		}
		// RequestSuccessful이면 OnMoveCompleted에서 이어진다.
		break;
	}

	case ELCOActivityStepType::FaceSlotDirection:
		// 슬롯 방향으로 부드럽게 돈다. 맞춰지면 UpdateFaceSlot이 다음 동작으로 넘기고, 오래 걸리면 2초 뒤에 넘어간다.
		NPC->GetWorldTimerManager().SetTimer(FaceTimer, FTimerDelegate::CreateUObject(this, &ULCOBTTask_DoActivity::UpdateFaceSlot), 0.03f, true);
		ScheduleNextStep(2.f);
		break;

	case ELCOActivityStepType::PlayMontage:
	{
		// 자세 조건이 맞지 않으면 건너뛴다. (이미 앉아 있는데 활동이 반복되어 앉기 몽타주가 다시 나오는 것 방지)
		const bool bSitting = NPC->GetPosture() == ENPCPosture::Sitting;
		if ((Step.PlayOnlyWhen == ELCOStepPostureCondition::Standing && bSitting) ||
			(Step.PlayOnlyWhen == ELCOStepPostureCondition::Sitting && !bSitting))
		{
			ScheduleNextStep(0.f);
			break;
		}

		float Length = 0.f;
		if (Step.Montage)
		{
			Length = NPC->PlayAnimMontage(Step.Montage);

			if (Step.bLoopMontage && Length > 0.f)
			{
				// 몽타주의 첫 섹션이 끝나면 다시 같은 섹션으로 돌아가게 해서 반복한다. (몽타주 에셋은 건드리지 않는다)
				const FName FirstSection = Step.Montage->GetSectionName(0);
				UAnimInstance* AnimInstance = NPC->GetMesh() ? NPC->GetMesh()->GetAnimInstance() : nullptr;
				if (AnimInstance && FirstSection != NAME_None)
				{
					AnimInstance->Montage_SetNextSection(FirstSection, FirstSection, Step.Montage);
					LoopingMontage = Step.Montage;
				}
			}
		}

		// 반복 재생은 끝이 없으므로 기다리지 않고 바로 다음 동작으로 넘어간다.
		const bool bWait = Step.bWaitForMontage && !Step.bLoopMontage;
		ScheduleNextStep(bWait ? FMath::Max(Length, 0.f) : 0.f);
		break;
	}

	case ELCOActivityStepType::Wait:
		ScheduleNextStep(Step.Duration);
		break;

	case ELCOActivityStepType::OpenDoor:
	case ELCOActivityStepType::CloseDoor:
	{
		// 지점에 연결된 문을 연다 / 닫는다. 문이 없거나 이미 그 상태면 기다리지 않고 넘어간다.
		ALCOOpenableBase* Door = Spot->GetLinkedDoor();
		if (!Door)
		{
			ScheduleNextStep(0.f);
			break;
		}

		if (Step.Type == ELCOActivityStepType::OpenDoor)
		{
			if (Door->IsOpen())
			{
				ScheduleNextStep(0.f);
				break;
			}

			if (Door->IsLocked() && Step.bUnlockIfLocked)
			{
				Door->Unlock();
			}
			Door->Open();
		}
		else
		{
			if (!Door->IsOpen())
			{
				ScheduleNextStep(0.f);
				break;
			}
			Door->Close();
		}

		// 문이 열리고 닫히는 연출이 끝날 때까지 기다린다.
		ScheduleNextStep(Step.Duration);
		break;
	}

	case ELCOActivityStepType::GrabProp:
		// 지점에 연결된 물건(카트 등)을 NPC 앞에 붙인다. 물건이 없으면 경고만 남기고 넘어간다.
		if (AActor* Prop = Spot->GetLinkedProp())
		{
			NPC->AttachCarriedProp(Prop, Step.PropOffset, Step.PropYaw, Step.PropSocket);
			NPC->SetUpperBodyState(Step.GrabState);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOBTTask_DoActivity] %s has no LinkedProp to grab."), *GetNameSafe(Spot));
		}
		ScheduleNextStep(Step.Duration);
		break;

	case ELCOActivityStepType::ReleaseProp:
		// 지점에 놓는 자리가 지정돼 있으면 거기로 옮겨 놓고(길을 막지 않는다), 없으면 그 자리에 놓는다.
		if (const AActor* DropPoint = Spot->GetPropDropPoint())
		{
			NPC->DropCarriedPropAt(DropPoint->GetActorLocation(), DropPoint->GetActorRotation());
		}
		else
		{
			NPC->DropCarriedProp();
		}
		ScheduleNextStep(Step.Duration);
		break;

	case ELCOActivityStepType::FacePlayer:
	{
		const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(NPC, 0);
		if (!PlayerPawn)
		{
			ScheduleNextStep(0.f);
			break;
		}

		if (Step.Duration <= 0.f)
		{
			// 한 번에 플레이어 쪽을 본다. Body는 몸을 바로 돌리고, Mixed는 많이 벗어났을 때만 몸을 바로 돌리며, 머리는 부드럽게 따라온다.
			const ELCOFacePlayerMode Mode = ResolveFaceMode(NPC, Step.FacePlayerMode);
			if (Mode != ELCOFacePlayerMode::HeadOnly)
			{
				FVector ToPlayer = PlayerPawn->GetActorLocation() - NPC->GetActorLocation();
				ToPlayer.Z = 0.f;
				if (!ToPlayer.IsNearlyZero())
				{
					const bool bBigTurn = FMath::Abs(FMath::FindDeltaAngleDegrees(NPC->GetActorRotation().Yaw, ToPlayer.Rotation().Yaw)) > MixedBodyTurnAngle;
					if (Mode == ELCOFacePlayerMode::Body || bBigTurn)
					{
						NPC->SetActorRotation(ToPlayer.Rotation());
					}
				}
			}
			if (Mode != ELCOFacePlayerMode::Body)
			{
				NPC->SetHeadLookTarget(const_cast<APawn*>(PlayerPawn));
			}
			ScheduleNextStep(0.f);
		}
		else
		{
			// Duration 동안 부드럽게 플레이어를 따라 본다.
			StartFollowingPlayer(NPC, PlayerPawn, Step.FacePlayerMode);
			ScheduleNextStep(Step.Duration);
		}
		break;
	}

	case ELCOActivityStepType::WaitUntilPlayerNear:
	case ELCOActivityStepType::WaitUntilPlayerFar:
	{
		// 조건이 만족될 때까지 같은 동작에서 0.2초마다 다시 확인한다.
		const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(NPC, 0);
		const bool bPlayerNear = PlayerPawn && FVector::Dist2D(PlayerPawn->GetActorLocation(), NPC->GetActorLocation()) <= Step.Distance;
		const bool bConditionMet = (Step.Type == ELCOActivityStepType::WaitUntilPlayerNear) ? bPlayerNear : !bPlayerNear;
		if (!bConditionMet)
		{
			// 기다리는 동안 플레이어를 따라 보게 설정했으면 따라 보기 타이머를 한 번만 시작한다.
			if (Step.bFacePlayerWhileWaiting && PlayerPawn && !NPC->GetWorldTimerManager().IsTimerActive(FaceTimer))
			{
				StartFollowingPlayer(NPC, PlayerPawn, Step.FacePlayerMode);
			}

			bRepeatingStep = true;
			--StepIndex;
			ScheduleNextStep(0.2f);
			break;
		}

		ScheduleNextStep(0.f);
		break;
	}
	}
}

void ULCOBTTask_DoActivity::OnMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result)
{
	const ALCONPCBase* NPC = CachedNPC.Get();
	const ALCOActivitySpot* Spot = CachedSpot.Get();
	if (!NPC || !Spot || !Spot->GetSteps().IsValidIndex(StepIndex) || Spot->GetSteps()[StepIndex].Type != ELCOActivityStepType::MoveToSlot)
	{
		return;
	}

	if (Result == EPathFollowingResult::Success)
	{
		ScheduleNextStep(0.f);
	}
	else if (NPC->IsInConversation())
	{
		// 대화 때문에 이동이 중단된 경우. 대화가 끝나면 이 이동을 다시 한다.
		--StepIndex;
		ScheduleNextStep(0.5f);
	}
	else
	{
		FinishAfter(RetryDelay);
	}
}

#pragma endregion

#pragma region 플레이어 바라보기와 회전

ELCOFacePlayerMode ULCOBTTask_DoActivity::ResolveFaceMode(const ALCONPCBase* NPC, ELCOFacePlayerMode Mode) const
{
	// 앉아 있으면 의자에서 몸이 틀어지지 않도록 머리만 돌린다.
	if (NPC && NPC->GetPosture() == ENPCPosture::Sitting)
	{
		return ELCOFacePlayerMode::HeadOnly;
	}

	// Mixed의 몸 회전을 꺼 두었으면 머리만 돌린다.
	if (Mode == ELCOFacePlayerMode::Mixed && !bMixedTurnsBody)
	{
		return ELCOFacePlayerMode::HeadOnly;
	}

	return Mode;
}

void ULCOBTTask_DoActivity::StartFollowingPlayer(ALCONPCBase* NPC, const APawn* PlayerPawn, ELCOFacePlayerMode Mode)
{
	if (!NPC || !PlayerPawn)
	{
		return;
	}

	ActiveFaceMode = ResolveFaceMode(NPC, Mode);
	bMixedBodyTurning = false;

	if (ActiveFaceMode != ELCOFacePlayerMode::Body)
	{
		NPC->SetHeadLookTarget(const_cast<APawn*>(PlayerPawn));
	}
	else
	{
		// 몸 전체를 돌리는 방식이면 이전 동작에서 남은 머리 시선을 풀어 몸 방향을 따라가게 한다.
		NPC->ClearHeadLookTarget();
	}

	// 머리만 돌릴 때는 몸을 돌릴 필요가 없으므로 타이머를 켜지 않는다. (머리는 NPC의 Tick이 돌린다)
	if (ActiveFaceMode != ELCOFacePlayerMode::HeadOnly)
	{
		NPC->GetWorldTimerManager().SetTimer(FaceTimer, FTimerDelegate::CreateUObject(this, &ULCOBTTask_DoActivity::UpdateFacePlayer), 0.03f, true);
	}
}

void ULCOBTTask_DoActivity::UpdateFacePlayer()
{
	ALCONPCBase* NPC = CachedNPC.Get();
	const APawn* PlayerPawn = NPC ? UGameplayStatics::GetPlayerPawn(NPC, 0) : nullptr;
	if (!NPC || !PlayerPawn)
	{
		return;
	}

	FVector ToPlayer = PlayerPawn->GetActorLocation() - NPC->GetActorLocation();
	ToPlayer.Z = 0.f;
	if (ToPlayer.IsNearlyZero())
	{
		return;
	}

	const FRotator TargetRot = ToPlayer.Rotation();

	if (ActiveFaceMode == ELCOFacePlayerMode::Mixed)
	{
		// 회전 몽타주가 도는 중이면 끝날 때까지 기다린다. (몸은 루트 모션이 돌리고, 머리는 계속 플레이어를 본다)
		UAnimInstance* AnimInstance = NPC->GetMesh() ? NPC->GetMesh()->GetAnimInstance() : nullptr;
		if (bMixedBodyTurning)
		{
			UAnimMontage* Turning = ActiveTurnMontage.Get();
			if (AnimInstance && Turning && AnimInstance->Montage_IsPlaying(Turning))
			{
				return;
			}
			bMixedBodyTurning = false;
			ActiveTurnMontage.Reset();
		}

		// 플레이어가 MixedBodyTurnAngle 안에 있으면 몸은 가만히 두고 머리만 본다.
		const float DeltaYaw = FMath::FindDeltaAngleDegrees(NPC->GetActorRotation().Yaw, TargetRot.Yaw);
		if (FMath::Abs(DeltaYaw) <= MixedBodyTurnAngle)
		{
			return;
		}

		// 각도를 넘으면 그쪽으로 제자리 90도 회전 몽타주를 한 번 재생한다. (Yaw가 커지는 쪽이 오른쪽)
		// 45~135도 사이면 돌고 난 뒤 다시 45도 안에 들어오고, 그보다 크면 끝난 뒤 한 번 더 돈다.
		UAnimMontage* TurnMontage = (DeltaYaw > 0.f) ? TurnRightMontage.Get() : TurnLeftMontage.Get();
		if (TurnMontage && AnimInstance && !AnimInstance->IsAnyMontagePlaying())
		{
			if (NPC->PlayAnimMontage(TurnMontage, TurnMontagePlayRate) > 0.f)
			{
				bMixedBodyTurning = true;
				ActiveTurnMontage = TurnMontage;
			}
			return;
		}

		// 회전 몽타주가 없거나 다른 몽타주가 재생 중이면, 넘은 만큼만 몸을 부드럽게 돌려 머리 각도가 MixedBodyTurnAngle을 넘지 않게 한다.
		const FRotator BodyTarget(0.f, TargetRot.Yaw - FMath::Sign(DeltaYaw) * MixedBodyTurnAngle, 0.f);
		NPC->SetActorRotation(FMath::RInterpTo(NPC->GetActorRotation(), BodyTarget, 0.03f, FacePlayerInterpSpeed));
		return;
	}

	NPC->SetActorRotation(FMath::RInterpTo(NPC->GetActorRotation(), TargetRot, 0.03f, FacePlayerInterpSpeed));
}

void ULCOBTTask_DoActivity::UpdateFaceSlot()
{
	ALCONPCBase* NPC = CachedNPC.Get();
	const ALCOActivitySpot* Spot = CachedSpot.Get();
	if (!NPC || !Spot)
	{
		return;
	}

	const FRotator Target(0.f, Spot->GetSlotRotation().Yaw, 0.f);
	const FRotator Next = FMath::RInterpTo(NPC->GetActorRotation(), Target, 0.03f, FacePlayerInterpSpeed);
	NPC->SetActorRotation(Next);

	// 거의 맞춰지면 정확히 맞추고 다음 동작으로 넘어간다.
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Next.Yaw, Target.Yaw)) < 1.f)
	{
		NPC->SetActorRotation(Target);
		NPC->GetWorldTimerManager().ClearTimer(FaceTimer);
		ScheduleNextStep(0.f);
	}
}

#pragma endregion
