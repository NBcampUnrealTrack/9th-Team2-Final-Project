#include "NPC/LCONPCBase.h"

#include "AIController.h"
#include "AI/Activity/LCOActivitySpot.h"
#include "AI/Chasing/LCOChasingManager.h"
#include "BehaviorTree/BehaviorTree.h"
#include "DrawDebugHelpers.h"
#include "BrainComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// 캐릭터의 머리뼈 월드 위치를 구한다. 눈 높이로 약간 올린다. 실패하면 false.
	// 메타휴먼 NPC는 GetMesh()가 숨겨 둔 Quinn/Manny라 머리뼈 위치가 실제 눈과 다르다. 그래서 "Body" 이름의 보이는 메시를 먼저 찾는다.
	bool GetHeadEyeLocation(const ACharacter* Character, FVector& OutLocation)
	{
		if (!Character)
		{
			return false;
		}

		static const FName HeadBone(TEXT("head"));
		static const FName BodyName(TEXT("Body"));

		const USkeletalMeshComponent* Found = nullptr;
		TArray<USkeletalMeshComponent*> Meshes;
		Character->GetComponents<USkeletalMeshComponent>(Meshes);
		for (const USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh && Mesh->GetFName() == BodyName && Mesh->GetBoneIndex(HeadBone) != INDEX_NONE)
			{
				Found = Mesh;
				break;
			}
		}

		if (!Found)
		{
			const USkeletalMeshComponent* Default = Character->GetMesh();
			if (Default && Default->GetBoneIndex(HeadBone) != INDEX_NONE)
			{
				Found = Default;
			}
		}

		if (!Found)
		{
			return false;
		}

		OutLocation = Found->GetSocketLocation(HeadBone) + FVector(0.f, 0.f, 10.f);
		return true;
	}
}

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

	// 시작할 때 숨겨 두는 NPC (트리거가 켤 때까지 보이지도 움직이지도 않는다)
	if (bStartInactive)
	{
		DeactivateNPC();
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
		GetHeadEyeLocation(this, Eye);

		// 바라볼 위치: 캐릭터는 머리뼈(+눈 높이 보정), 머리뼈가 없는 폰은 눈 위치, 나머지는 액터 위치이다.
		// 카메라 위치는 쓰지 않는다. (3인칭이나 카메라 오프셋이 있으면 상대의 눈이 아닌 엉뚱한 곳을 보게 된다)
		const APawn* TargetPawn = Cast<APawn>(Target);
		FVector Aim = TargetPawn ? TargetPawn->GetPawnViewLocation() : Target->GetActorLocation();
		GetHeadEyeLocation(Cast<ACharacter>(Target), Aim);
		#if ENABLE_DRAW_DEBUG
			if (bDrawHeadLookDebug)
			{
				// 파랑 구 = NPC 눈 위치, 빨강 구 = 바라보는 목표, 초록 선 = 시선 방향. 글자는 현재 각도(목표 각도)이다.
				DrawDebugLine(GetWorld(), Eye, Aim, FColor::Green, false, 0.f, 0, 1.5f);
				DrawDebugSphere(GetWorld(), Eye, 5.f, 8, FColor::Blue, false, 0.f);
				DrawDebugSphere(GetWorld(), Aim, 5.f, 8, FColor::Red, false, 0.f);
				DrawDebugString(GetWorld(), Eye + FVector(0.f, 0.f, 25.f),
					FString::Printf(TEXT("Yaw %.1f / Pitch %.1f  (Aim-Eye pitch %.1f)"), HeadLookYaw, HeadLookPitch, (Aim - Eye).Rotation().Pitch),
					nullptr, FColor::White, 0.f, true);
			}
#endif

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

void ALCONPCBase::ActivateNPC()
{
	if (bNPCActive)
	{
		return;
	}
	bNPCActive = true;

	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
	}
	if (AActor* Prop = CarriedProp.Get())
	{
		Prop->SetActorHiddenInGame(false);
	}
	bRoutineEnabled = true;
}

void ALCONPCBase::DeactivateNPC()
{
	bNPCActive = false;

	bRoutineEnabled = false;
	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		AIController->StopMovement();
	}

	// 들고 있는 물건(카트)도 함께 사라진다.
	if (AActor* Prop = CarriedProp.Get())
	{
		Prop->SetActorHiddenInGame(true);
	}
	SetActorHiddenInGame(true);

	// 충돌을 끄면 바닥이 사라져 캐릭터가 아래로 떨어진다. 이동을 먼저 멈춘 뒤 충돌을 끈다.
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	SetActorEnableCollision(false);
}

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
