#include "NPC/LCOCaretaker.h"
#include "AI/LCOCaretakerAIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Interaction/LCOOpenableBase.h"
#include "TimerManager.h"

ALCOCaretaker::ALCOCaretaker()
{
	AIControllerClass = ALCOCaretakerAIController::StaticClass();

	NPCId = TEXT("Caretaker");

	// 임시 값. 플레이어 달리기 속도 확정 후 조정
	WalkSpeed = 150.f;
	RunSpeed = 500.f;

	// 추격 중에는 연 문을 닫지 않는다. (나중에 바뀔 수 있음)
	bAutoCloseDoorsBehind = false;

	// 잠긴 문은 발로 차서 연다. (문의 사용법이 따로 정하면 그쪽을 따른다)
	DefaultLockedDoorAction = ELCODoorLockedAction::Kick;
}

bool ALCOCaretaker::GetNextPatrolLocation(FVector& OutLocation)
{
	if (PatrolPoints.IsEmpty())
	{
		return false;
	}

	PatrolIndex %= PatrolPoints.Num();

	const ATargetPoint* Point = PatrolPoints[PatrolIndex];
	PatrolIndex = (PatrolIndex + 1) % PatrolPoints.Num();

	if (!Point)
	{
		return false;
	}

	OutLocation = Point->GetActorLocation();
	return true;
}

void ALCOCaretaker::BeginPlay()
{
	Super::BeginPlay();

	OnConversationStarted.AddDynamic(this, &ALCOCaretaker::HandleConversationStarted);
	OnConversationEnded.AddDynamic(this, &ALCOCaretaker::HandleConversationEnded);
}

void ALCOCaretaker::HandleConversationStarted(AActor* Partner)
{
	// 대화가 끝나고 숙임을 다시 펴는 동안에도 Tick이 필요하므로 켠다.
	SetActorTickEnabled(true);
}

void ALCOCaretaker::HandleConversationEnded()
{
	SetActorTickEnabled(true);
}

void ALCOCaretaker::KickOpenDoor(ALCOOpenableBase* Door)
{
	if (!Door || bKickingDoor || bOpeningDoor || Door->IsOpen())
	{
		return;
	}

	// 문의 사용법과 잠금 여부에 따라 차거나 그냥 연다. (ALCONPCBase::HandleDoorAhead가 나눈다)
	HandleDoorAhead(Door);
}

void ALCOCaretaker::OpenLockedDoorByForce(ALCOOpenableBase* Door)
{
	// 잠긴 문을 발로 차서 연다. 이미 차는 중이거나 열린 문이면 무시한다.
	if (!Door || bKickingDoor || Door->IsOpen())
	{
		return;
	}

	KickedDoor = Door;

	USkeletalMeshComponent* KickMesh = FindKickMeshComponent();
	UAnimInstance* AnimInstance = KickMesh ? KickMesh->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = AnimInstance
		? AnimInstance->PlaySlotAnimationAsDynamicMontage(KickAnim, KickSlotName, 0.15f, 0.2f, 1.f, 1, -1.f, KickStartTime)
		: nullptr;

	if (!Montage)
	{
		// 모션이 없거나 재생하지 못하면 차지 않고 바로 연다. 추격이 문에서 막히지 않게 한다.
		UE_LOG(LogTemp, Warning, TEXT("%s: 문을 차는 모션을 재생하지 못해 바로 엽니다. KickAnim(%s)의 스켈레톤과 맞는 메시와 슬롯(%s)을 확인하세요."),
			*GetName(), *GetNameSafe(KickAnim), *KickSlotName.ToString());
		ApplyKickImpact();
		KickedDoor.Reset();
		return;
	}

	// 차는 동안은 제자리에 멈춘다. (Tick이 이동 배율을 0으로 둔다)
	KickAnimInstance = AnimInstance;
	KickMeshComponent = KickMesh;
	bKickingDoor = true;
	SetActorTickEnabled(true);

	const float PlayLength = (KickDuration > 0.f) ? KickDuration : (Montage->GetPlayLength() - KickStartTime);

	FTimerManager& TimerManager = GetWorldTimerManager();

	// 문은 모션의 노티파이(ULCOAnimNotify_KickDoor)가 발이 닿는 순간에 연다.
	// 노티파이가 없는 모션을 위해, 충격 시각(KickImpactDelay)이 0 이상이면 그 시각에 열고, 음수면 모션이 끝난 뒤(FinishKick)에 연다.
	if (KickImpactDelay >= 0.f)
	{
		TimerManager.SetTimer(KickImpactTimer, this, &ALCOCaretaker::ApplyKickImpact, FMath::Max(KickImpactDelay, 0.01f), false);
	}
	TimerManager.SetTimer(KickEndTimer, this, &ALCOCaretaker::FinishKick, FMath::Max(PlayLength, 0.1f), false);
}

void ALCOCaretaker::NotifyKickImpact()
{
	if (bKickingDoor)
	{
		ApplyKickImpact();
	}
}

void ALCOCaretaker::ApplyKickImpact()
{
	ALCOOpenableBase* Door = KickedDoor.Get();
	if (!Door || Door->IsOpen())
	{
		return;
	}

	if (Door->IsLocked())
	{
		if (!bKickOpensLockedDoor)
		{
			return;
		}
		Door->Unlock();
	}

	Door->Open();
}

void ALCOCaretaker::FinishKick()
{
	// 충격 시각이 모션 길이보다 길어 아직 문이 안 열렸으면 여기서 연다.
	GetWorldTimerManager().ClearTimer(KickImpactTimer);
	ApplyKickImpact();

	if (UAnimInstance* AnimInstance = KickAnimInstance.Get())
	{
		AnimInstance->StopSlotAnimation(0.2f, KickSlotName);
	}

	// 남은 루트 모션을 마저 반영한 뒤 끝낸다.
	ApplyKickRootMotion();

	bKickingDoor = false;
	KickedDoor.Reset();
	KickAnimInstance.Reset();
	KickMeshComponent.Reset();
}

USkeletalMeshComponent* ALCOCaretaker::FindKickMeshComponent() const
{
	if (!KickAnim)
	{
		return nullptr;
	}

	TArray<USkeletalMeshComponent*> MeshComponents;
	GetComponents<USkeletalMeshComponent>(MeshComponents);

	for (USkeletalMeshComponent* MeshComponent : MeshComponents)
	{
		const USkeletalMesh* MeshAsset = MeshComponent->GetSkeletalMeshAsset();
		if (MeshComponent->GetAnimInstance() && MeshAsset && MeshAsset->GetSkeleton() == KickAnim->GetSkeleton())
		{
			return MeshComponent;
		}
	}

	return nullptr;
}

void ALCOCaretaker::ApplyKickRootMotion()
{
	UAnimInstance* AnimInstance = KickAnimInstance.Get();
	USkeletalMeshComponent* MeshComponent = KickMeshComponent.Get();
	if (!AnimInstance || !MeshComponent)
	{
		return;
	}

	// 캐릭터 무브먼트는 GetMesh()의 루트 모션만 가져가므로, Body에서 추출된 루트 모션을 직접 가져와 캡슐을 옮긴다.
	const FRootMotionMovementParams RootMotion = AnimInstance->ConsumeExtractedRootMotion(1.f);
	if (!RootMotion.bHasRootMotion)
	{
		return;
	}

	const FTransform WorldDelta = MeshComponent->ConvertLocalRootMotionToWorld(RootMotion.GetRootMotionTransform());
	AddActorWorldOffset(WorldDelta.GetTranslation(), true);
}

void ALCOCaretaker::EnterDoorBendZone()
{
	++DoorBendZoneCount;

	// 대화가 없으면 Tick이 꺼져 있을 수 있으므로 켠다.
	SetActorTickEnabled(true);
}

void ALCOCaretaker::ExitDoorBendZone()
{
	DoorBendZoneCount = FMath::Max(DoorBendZoneCount - 1, 0);
}

void ALCOCaretaker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 구간 안이면 숙이고, 나오면 편다. 숙인 정도만큼 느려진다.
	const float Target = DoorBendZoneCount > 0 ? 1.f : 0.f;
	DoorBendAlpha = FMath::FInterpConstantTo(DoorBendAlpha, Target, DeltaSeconds, DoorBendBlendSpeed);
	// 문을 차는 동안은 이동을 멈추고, 모션의 전진(루트 모션)만 반영한다.
	SetMoveSpeedScale((bKickingDoor || bOpeningDoor) ? 0.f : FMath::Lerp(1.f, DoorBendSpeedScale, DoorBendAlpha));
	if (bKickingDoor)
	{
		ApplyKickRootMotion();
	}

	// 대화 중이면 숙이고, 끝나면 편다.
	ConversationBendAlpha = FMath::FInterpConstantTo(ConversationBendAlpha, IsInConversation() ? 1.f : 0.f, DeltaSeconds, ConversationBendBlendSpeed);

	// 베이스 Tick이 대화/디버그가 없으면 Tick을 꺼 버리므로, 숙이는 동안과 펴는 동안은 다시 켠다.
	if (bKickingDoor || bOpeningDoor || DoorBendZoneCount > 0 || DoorBendAlpha > 0.f || ConversationBendAlpha > 0.f)
	{
		SetActorTickEnabled(true);
	}
}
