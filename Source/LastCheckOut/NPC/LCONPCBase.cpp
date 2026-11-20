#include "NPC/LCONPCBase.h"

#include "AIController.h"
#include "AI/Activity/LCOActivitySpot.h"
#include "AI/Chasing/LCOChasingManager.h"
#include "BehaviorTree/BehaviorTree.h"
#include "DrawDebugHelpers.h"
#include "BrainComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

#pragma region 초기화와 이동 속도

ALCONPCBase::ALCONPCBase()
{
	// Tick은 대화 중에만 켠다.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 360.f, 0.f);
}

void ALCONPCBase::BeginPlay()
{
	Super::BeginPlay();

	SetWalkSpeed();

	// 디버그 문구를 표시하려면 대화 중이 아니어도 Tick이 필요하다.
	if (bDrawDebugStatus)
	{
		SetActorTickEnabled(true);
	}
}

void ALCONPCBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// 루틴용 BT가 지정되어 있으면 AI가 빙의될 때 실행한다.
	if (DefaultBehaviorTree)
	{
		if (AAIController* AIController = Cast<AAIController>(NewController))
		{
			AIController->RunBehaviorTree(DefaultBehaviorTree);
		}
	}
}

void ALCONPCBase::SetMovementSpeed(float NewSpeed)
{
	BaseMoveSpeed = NewSpeed;
	GetCharacterMovement()->MaxWalkSpeed = BaseMoveSpeed * MoveSpeedScale;
}

void ALCONPCBase::SetMoveSpeedScale(float NewScale)
{
	MoveSpeedScale = FMath::Max(NewScale, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = BaseMoveSpeed * MoveSpeedScale;
}

void ALCONPCBase::SetWalkSpeed()
{
	SetMovementSpeed(WalkSpeed);
}

void ALCONPCBase::SetRunSpeed()
{
	SetMovementSpeed(RunSpeed);
}

#pragma endregion

#pragma region 들고 있는 물건

void ALCONPCBase::AttachCarriedProp(AActor* Prop, FVector Offset, float Yaw, FName Socket)
{
	if (!Prop)
	{
		return;
	}

	// 이미 들고 있으면 먼저 놓는다.
	DropCarriedProp();

	Prop->SetActorEnableCollision(false);

	if (!Socket.IsNone() && GetMesh())
	{
		// 손에 드는 물건: 메시의 소켓/본에 붙인다. 오프셋은 그 소켓 기준이라 캡슐 높이 보정은 하지 않는다.
		Prop->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
		Prop->SetActorRelativeLocation(Offset);
		Prop->SetActorRelativeRotation(FRotator(0.f, Yaw, 0.f));
	}
	else
	{
		Prop->AttachToActor(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

		// 캐릭터의 기준점은 캡슐 중심이므로, Z는 발바닥(바닥) 기준이 되도록 캡슐 절반 높이만큼 내린다.
		Prop->SetActorRelativeLocation(FVector(Offset.X, Offset.Y, Offset.Z - GetSimpleCollisionHalfHeight()));
		Prop->SetActorRelativeRotation(FRotator(0.f, Yaw, 0.f));
	}

	CarriedProp = Prop;
	SetMoveSpeedScale(CarriedPropSpeedScale);
}

void ALCONPCBase::DropCarriedProp()
{
	AActor* Prop = CarriedProp.Get();
	if (!Prop)
	{
		return;
	}

	Prop->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Prop->SetActorEnableCollision(true);
	CarriedProp.Reset();
	UpperBodyState = ENPCUpperBodyState::None;
	SetMoveSpeedScale(1.f);
}

void ALCONPCBase::DropCarriedPropAt(const FVector& Location, const FRotator& Rotation)
{
	AActor* Prop = CarriedProp.Get();
	if (!Prop)
	{
		return;
	}

	Prop->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Prop->SetActorLocationAndRotation(Location, FRotator(0.f, Rotation.Yaw, 0.f));
	Prop->SetActorEnableCollision(true);
	CarriedProp.Reset();
	UpperBodyState = ENPCUpperBodyState::None;
	SetMoveSpeedScale(1.f);
}

#pragma endregion

#pragma region 대화

void ALCONPCBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

#if ENABLE_DRAW_DEBUG
	if (bDrawDebugStatus && !DebugStatus.IsEmpty())
	{
		DrawDebugString(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, GetSimpleCollisionHalfHeight() + 40.f), DebugStatus, nullptr, FColor::Yellow, 0.f, true);
	}
#endif

	const bool bHeadActive = UpdateHeadLook(DeltaSeconds);

	const AActor* Partner = ConversationPartner.Get();
	if (!Partner)
	{
		// 대화 상대가 없으면 회전할 필요가 없으므로, 디버그 표시와 머리 움직임이 모두 없을 때만 Tick을 끈다.
		if (!bDrawDebugStatus && !bHeadActive)
		{
			SetActorTickEnabled(false);
		}
		return;
	}

	// 앉아 있으면 의자에서 몸이 틀어지지 않도록 돌지 않는다.
	if (Posture == ENPCPosture::Sitting)
	{
		return;
	}

	// 수평 방향으로만 대화 상대를 바라본다.
	FVector ToPartner = Partner->GetActorLocation() - GetActorLocation();
	ToPartner.Z = 0.f;
	if (ToPartner.IsNearlyZero())
	{
		return;
	}

	SetActorRotation(FMath::RInterpTo(GetActorRotation(), ToPartner.Rotation(), DeltaSeconds, TurnInterpSpeed));
}

void ALCONPCBase::SetHeadLookTarget(AActor* Target)
{
	HeadLookTarget = Target;
	SetActorTickEnabled(true);
}

void ALCONPCBase::ClearHeadLookTarget()
{
	HeadLookTarget.Reset();
}

bool ALCONPCBase::UpdateHeadLook(float DeltaSeconds)
{
	// 지정한 대상을 우선하고, 없으면 대화 상대를 바라본다.
	const AActor* Target = HeadLookTarget.Get();
	if (!Target)
	{
		Target = ConversationPartner.Get();
	}

	float TargetYaw = 0.f;
	float TargetPitch = 0.f;
	if (Target)
	{
		// 눈 위치는 머리뼈의 월드 위치를 쓴다. 뼈를 찾지 못하면 캡슐 크기로 추정한다.
		FVector Eye = GetActorLocation() + FVector(0.f, 0.f, GetSimpleCollisionHalfHeight() * 0.8f);
		if (const USkeletalMeshComponent* MeshComp = GetMesh())
		{
			static const FName HeadBoneName(TEXT("head"));
			if (MeshComp->GetBoneIndex(HeadBoneName) != INDEX_NONE)
			{
				Eye = MeshComp->GetSocketLocation(HeadBoneName);
			}
		}
		const APawn* TargetPawn = Cast<APawn>(Target);
		const FVector Aim = TargetPawn ? TargetPawn->GetPawnViewLocation() : Target->GetActorLocation();
		const FVector ToTarget = Aim - Eye;
		if (!ToTarget.IsNearlyZero())
		{
			const FRotator ToTargetRot = ToTarget.Rotation();
			TargetYaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, ToTargetRot.Yaw), -MaxHeadYaw, MaxHeadYaw);
			TargetPitch = FMath::Clamp(ToTargetRot.Pitch, -MaxHeadPitch, MaxHeadPitch);
		}
	}

	HeadLookYaw = FMath::FInterpTo(HeadLookYaw, TargetYaw, DeltaSeconds, HeadLookInterpSpeed);
	HeadLookPitch = FMath::FInterpTo(HeadLookPitch, TargetPitch, DeltaSeconds, HeadLookInterpSpeed);

	// 대상이 없고 정면에 거의 돌아왔으면 정확히 맞추고 끝낸다.
	if (!Target && FMath::Abs(HeadLookYaw) < 0.1f && FMath::Abs(HeadLookPitch) < 0.1f)
	{
		HeadLookYaw = 0.f;
		HeadLookPitch = 0.f;
		return false;
	}

	return true;
}

void ALCONPCBase::BeginConversation(AActor* Partner)
{
	if (!Partner || bInConversation)	return;

	bInConversation = true;
	ConversationPartner = Partner;

	// 이동과 BT를 멈춘다.
	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		AIController->StopMovement();
		if (AIController->BrainComponent)
		{
			AIController->BrainComponent->PauseLogic(TEXT("Conversation"));
		}
	}

	SetActorTickEnabled(true);
	OnConversationStarted.Broadcast(Partner);
}

void ALCONPCBase::EndConversation()
{
	if (!bInConversation)
	{
		return;
	}

	bInConversation = false;
	ConversationPartner.Reset();
	// Tick은 머리가 정면으로 돌아오면 스스로 꺼진다.

	// BT를 재개한다.
	if (const AAIController* AIController = Cast<AAIController>(GetController()))
	{
		if (AIController->BrainComponent)
		{
			AIController->BrainComponent->ResumeLogic(TEXT("Conversation"));
		}
	}

	OnConversationEnded.Broadcast();
}

void ALCONPCBase::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	if (bCanTalk && !IsPlayerBeingChased())
	{
		BeginConversation(Interactor);
	}
}

bool ALCONPCBase::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	// 대화할 수 없는 NPC이거나 이미 대화 중이면 상호작용 불가. 체이싱 중에는 F로 말을 걸 수 없다. (대화로 관리인에게 잡히는 것을 피하는 것을 막는다)
	return !bCanTalk || bInConversation || IsPlayerBeingChased();
}

bool ALCONPCBase::IsPlayerBeingChased() const
{
	const ALCOChasingManager* Manager = Cast<ALCOChasingManager>(UGameplayStatics::GetActorOfClass(this, ALCOChasingManager::StaticClass()));
	return Manager && Manager->IsChasing();
}

#pragma endregion

#pragma region 루틴 (활동 지점)

ALCOActivitySpot* ALCONPCBase::GetNextRoutineSpot()
{
	// 비어 있는 칸은 건너뛴다.
	for (int32 Attempt = 0; Attempt < Routine.Num(); ++Attempt)
	{
		ALCOActivitySpot* Spot = Routine[RoutineIndex % Routine.Num()];
		RoutineIndex = (RoutineIndex + 1) % Routine.Num();
		if (Spot)
		{
			return Spot;
		}
	}

	return nullptr;
}

#pragma endregion
