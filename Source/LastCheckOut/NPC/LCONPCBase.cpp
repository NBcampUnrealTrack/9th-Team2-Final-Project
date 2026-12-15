#include "NPC/LCONPCBase.h"
#include "NPC/LCONPCDebug.h"

#include "AIController.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"
#include "AI/Activity/LCOActivitySpot.h"
#include "AI/Chasing/LCOChasingManager.h"
#include "BehaviorTree/BehaviorTree.h"
#include "DrawDebugHelpers.h"
#include "BrainComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Interaction/LCODoor.h"
#include "TimerManager.h"
#include "Components/LODSyncComponent.h"
#include "UI/LCOTutorialSubsystem.h"

void ALCONPCBase::SetPosture(ENPCPosture NewPosture)
{
	UE_LOG(LogTemp, Log, TEXT("[NPCSeat] %s: SetPosture %d 위치 %s"), *GetName(), static_cast<int32>(NewPosture), *GetActorLocation().ToString());
	Posture = NewPosture;
	SetSeatLock(NewPosture == ENPCPosture::Sitting);
}

void ALCONPCBase::SetSeatLock(bool bLocked)
{
	UE_LOG(LogTemp, Log, TEXT("[NPCSeat] %s: SetSeatLock %d (현재 %d) 위치 %s 이동모드 %d"), *GetName(), bLocked ? 1 : 0, bSeatLocked ? 1 : 0, *GetActorLocation().ToString(),
		GetCharacterMovement() ? static_cast<int32>(GetCharacterMovement()->MovementMode.GetValue()) : -1);
	if (bSeatLocked == bLocked)
	{
		return;
	}
	bSeatLocked = bLocked;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UCharacterMovementComponent* Movement = GetCharacterMovement();

	if (bLocked)
	{
		// 앉으면 몸이 의자 안으로 들어가므로, 환경과의 충돌을 끄고 이동을 잠가 캡슐이 밀려나지 않게 한다.
		if (Capsule)
		{
			SavedWorldStaticResponse = Capsule->GetCollisionResponseToChannel(ECC_WorldStatic);
			SavedWorldDynamicResponse = Capsule->GetCollisionResponseToChannel(ECC_WorldDynamic);
			Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
			Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
		}
		if (Movement)
		{
			Movement->StopMovementImmediately();
			Movement->SetMovementMode(MOVE_Flying); // MOVE_None은 루트 모션을 버려 발이 미끄러진다. Flying은 중력 없이 루트 모션을 적용한다.
		}
	}
	else
	{
		if (Capsule)
		{
			Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, SavedWorldStaticResponse);
			Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, SavedWorldDynamicResponse);
		}
		if (Movement)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
}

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

	// 거리별 최적화: NPC마다 시작 시점을 흩어서 같은 프레임에 몰리지 않게
	if (bDistancePerformance)
	{
		GetWorldTimerManager().SetTimer(PerformanceTimerHandle, this, &ThisClass::UpdateDistancePerformance, 0.2f, true, FMath::FRandRange(0.05f, 0.25f));
	}

	// 앉을 의자와는 충돌하지 않게 한다. 의자와 겹쳐 배치해도 첫 틱에 밀려나거나 올라타지 않는다.
	if (SeatActor)
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->IgnoreActorWhenMoving(SeatActor, true);
		}
	}

	// 처음부터 앉아 있는 NPC는 자세와 잠금을 함께 건다. 앉기 몽타주 없이 앉은 idle로 시작한다.
	if (bStartSitting)
	{
		SetPosture(ENPCPosture::Sitting);

		// 플레이 시작 전에 캡슐이 겹친 지형 위로 밀려 올라갔을 수 있다. 충돌을 끈 뒤 배치 위치로 되돌린다.
		if (bHasPlacedLocation && !GetActorLocation().Equals(PlacedLocation, 1.f))
		{
			UE_LOG(LogTemp, Log, TEXT("[NPCSeat] %s: 배치 위치로 복원 %s -> %s"), *GetName(), *GetActorLocation().ToString(), *PlacedLocation.ToString());
			SetActorLocation(PlacedLocation, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	// 의자에 겹쳐 놓은 NPC는 첫 틱에 밀려나기 전에 먼저 잠근다.
	else if (bSeatLockOnStart)
	{
		SetSeatLock(true);
	}

	SetWalkSpeed();

	// 멈출 때 갑자기 서지 않도록 감속을 낮춘다. 마찰 감속이 섞이면 다시 급정지처럼 보여서 분리한다.
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxAcceleration = NPCMaxAcceleration;
		Movement->BrakingDecelerationWalking = StopBrakingDeceleration;
		Movement->bUseSeparateBrakingFriction = true;
		Movement->BrakingFriction = 0.1f;
	}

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

	// 길에 있는 문을 자동으로 열고, 지나간 문을 닫는다.
	if (bAutoOpenDoors)
	{
		GetWorldTimerManager().SetTimer(DoorCheckTimer, this, &ALCONPCBase::TickDoorHandling, DoorDetectInterval, true);
	}

	if (ActorHasTag(LCOStoryIDs::BellboyArrivalTag))
	{
		UGameInstance* GI = GetGameInstance();
		if (ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
		{
			Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::RefreshArrivalBellboyVisibility);
			RefreshArrivalBellboyVisibility();
		}
	}
}

void ALCONPCBase::UpdateDistancePerformance()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	USkeletalMeshComponent* Driver = GetMesh();
	if (!Player || !Driver)
	{
		return;
	}
	const float Distance = FVector::Dist(GetActorLocation(), Player->GetActorLocation());

	// 보이는 메시(몸 / 얼굴 / 옷)가 최근에 그려졌는지 (구동 메시는 숨겨져 있어서 제외)
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
	bool bRendered = false;
	USkeletalMeshComponent* Face = nullptr;
	for (USkeletalMeshComponent* SkeletalMesh : Meshes)
	{
		if (SkeletalMesh == Driver) continue;
		if (SkeletalMesh->GetFName() == TEXT("Face")) Face = SkeletalMesh;
		if (SkeletalMesh->IsVisible() && SkeletalMesh->WasRecentlyRendered(0.3f)) bRendered = true;
	}

	// 1) 애니메이션 갱신 간격 (보이는 메시들은 구동 메시 포즈를 따라가므로 같이 줄어듦)
	float AnimInterval = 0.f;
	if (!bRendered) AnimInterval = PerfOffscreenAnimInterval;
	else if (Distance > PerfAnimFarDistance) AnimInterval = 1.f / 15.f;
	else if (Distance > PerfAnimMidDistance) AnimInterval = 1.f / 30.f;
	if (!FMath::IsNearlyEqual(Driver->GetComponentTickInterval(), AnimInterval))
	{
		Driver->SetComponentTickInterval(AnimInterval);
	}

	// 2) 얼굴 애니메이션 (멀면 표정 / 입모양이 안 보임)
	if (Face)
	{
		const float FaceInterval = (Distance > PerfFaceDistance || !bRendered) ? 0.1f : 0.f;
		if (!FMath::IsNearlyEqual(Face->GetComponentTickInterval(), FaceInterval))
		{
			Face->SetComponentTickInterval(FaceInterval);
		}
	}

	// 3) 옷 시뮬레이션
	const bool bSuspendCloth = Distance > PerfClothDistance || !bRendered;
	if (bSuspendCloth != bPerfClothSuspended)
	{
		bPerfClothSuspended = bSuspendCloth;
		for (USkeletalMeshComponent* SkeletalMesh : Meshes)
		{
			if (SkeletalMesh == Driver) continue;
			if (bSuspendCloth) SkeletalMesh->SuspendClothingSimulation();
			else SkeletalMesh->ResumeClothingSimulation();
		}
	}

	// 4) LOD: 가까운 거리 ~ PerfLODHoldDistance는 LOD1 유지 (그 밖 / 아주 가까우면 자동)
	if (ULODSyncComponent* LODSync = FindComponentByClass<ULODSyncComponent>())
	{
		const int32 DesiredLOD = (Distance > PerfLODNearDistance && Distance <= PerfLODHoldDistance) ? PerfHeldLOD : -1;
		if (DesiredLOD != PerfForcedLOD)
		{
			PerfForcedLOD = DesiredLOD;
			LODSync->ForcedLOD = DesiredLOD;
		}
	}
}

void ALCONPCBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PerformanceTimerHandle);
	if (ActorHasTag(LCOStoryIDs::BellboyArrivalTag))
	{
		UGameInstance* GI = GetGameInstance();
		if (ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
		{
			Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::RefreshArrivalBellboyVisibility);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ALCONPCBase::RefreshArrivalBellboyVisibility()
{
	const UGameInstance* GI = GetGameInstance();
	const ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	if (!Notebook) return;

	const bool bHasIncidentReport = Notebook->HasEntry(TEXT("E01"));
	if (bHasIncidentReport && IsNPCActive())
	{
		DeactivateNPC();
	}
	else if (!bHasIncidentReport && !IsNPCActive())
	{
		ActivateNPC();
	}
}

#pragma region 문 자동 처리
void ALCONPCBase::SetScriptedDoor(ALCOOpenableBase* Door)
{
	ScriptedDoor = Door;
}

void ALCONPCBase::TickDoorHandling()
{
	// 숨겨 두었거나 대화 중이면 건드리지 않는다.
	if (!bNPCActive)
	{
		return;
	}

	CheckCloseDoorsBehind();

	if (!bOpeningDoor && !IsInConversation())
	{
		CheckDoorAhead();
	}
}

void ALCONPCBase::CheckDoorAhead()
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	// 디버그 로그는 1초에 한 번만 남긴다.
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bLog = bDebugDoor && (Now - LastDoorDebugTime >= 1.f);

	// 가려는 방향을 구한다. 경로를 따라 걷는 AI는 가속이 아니라 "요청 속도"로 움직여서 가속이 0이다.
	// 그래서 이동 중이면 지금 걷는 경로 구간의 방향을 먼저 쓰고, 없으면 가속, 그것도 없으면 속도를 쓴다.
	// 경로 구간 방향은 문에 막혀 속도가 0이 되어도 남아 있다.
	FVector Direction = FVector::ZeroVector;
	const AAIController* AI = Cast<AAIController>(GetController());
	const UPathFollowingComponent* PathFollowing = AI ? AI->GetPathFollowingComponent() : nullptr;
	if (PathFollowing && PathFollowing->GetStatus() == EPathFollowingStatus::Moving)
	{
		Direction = PathFollowing->GetCurrentDirection();
	}
	if (Direction.SizeSquared2D() < KINDA_SMALL_NUMBER)
	{
		Direction = Movement->GetCurrentAcceleration();
	}
	if (Direction.SizeSquared2D() < KINDA_SMALL_NUMBER)
	{
		Direction = GetVelocity();
	}
	Direction.Z = 0.f;
	if (Direction.IsNearlyZero())
	{
		if (bLog)
		{
			LastDoorDebugTime = Now;
			UE_LOG(LogTemp, Log, TEXT("[NPCDoor] %s: 가려는 방향이 없어 문 검사를 건너뜀 (속도 %.0f, 배율 %.2f, 문 여는 중 %d) | 경로: %s"),
				*GetName(), GetVelocity().Size2D(), MoveSpeedScale, bOpeningDoor ? 1 : 0, *DescribePathState());
		}
		return;
	}
	Direction.Normalize();

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() * 0.8f : 30.f;
	const FVector Start = GetActorLocation();
	const FVector End = Start + Direction * DoorDetectDistance;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(NPCDoorAhead), false, this);
	TArray<FHitResult> Hits;
	const bool bAnyHit = GetWorld()->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Radius), Params);

	if (bLog)
	{
		LastDoorDebugTime = Now;
		FString HitText;
		for (const FHitResult& Hit : Hits)
		{
			HitText += FString::Printf(TEXT(" [%s / %s 거리 %.0f%s]"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), Hit.Distance, Hit.bStartPenetrating ? TEXT(" 겹침") : TEXT(""));
		}
		UE_LOG(LogTemp, Log, TEXT("[NPCDoor] %s: 위치 %s 방향 (%.2f, %.2f) 속도 %.0f | 앞 %.0fcm 검사 결과:%s | 경로: %s"),
			*GetName(), *Start.ToCompactString(), Direction.X, Direction.Y, GetVelocity().Size2D(), DoorDetectDistance,
			bAnyHit ? *HitText : TEXT(" 없음"), *DescribePathState());
	}

	if (!bAnyHit)
	{
		return;
	}

	// 서랍 같은 다른 여닫이는 열지 않고, 문만 대상으로 한다.
	for (const FHitResult& Hit : Hits)
	{
		ALCODoor* Door = Cast<ALCODoor>(Hit.GetActor());
		if (!Door || Door->IsOpen())
		{
			continue;
		}

		// 지점의 OpenDoor 단계가 직접 여는 문은 연출을 위해 자동으로 열지 않는다.
		if (Door == ScriptedDoor.Get())
		{
			continue;
		}

		if (bDebugDoor)
		{
			UE_LOG(LogTemp, Log, TEXT("[NPCDoor] %s: 닫힌 문 %s 감지 (잠김 %d)"), *GetName(), *Door->GetName(), Door->IsLocked() ? 1 : 0);
		}

		HandleDoorAhead(Door);
		return;
	}
}

FString ALCONPCBase::DescribePathState() const
{
	const AAIController* AI = Cast<AAIController>(GetController());
	const UPathFollowingComponent* PathFollowing = AI ? AI->GetPathFollowingComponent() : nullptr;
	if (!PathFollowing)
	{
		return TEXT("AI 컨트롤러 없음");
	}

	const FNavPathSharedPtr Path = PathFollowing->GetPath();
	if (!Path.IsValid())
	{
		return FString::Printf(TEXT("상태 %d, 경로 없음"), static_cast<int32>(PathFollowing->GetStatus()));
	}

	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	return FString::Printf(TEXT("상태 %d, 점 %d개, 부분 경로 %d, 끝 %s"), static_cast<int32>(PathFollowing->GetStatus()), Points.Num(),
		Path->IsPartial() ? 1 : 0, Points.Num() > 0 ? *Points.Last().Location.ToCompactString() : TEXT("-"));
}

void ALCONPCBase::HandleDoorAhead(ALCOOpenableBase* Door)
{
	if (!Door)
	{
		return;
	}

	// 문에 이 NPC 종류의 사용법이 적혀 있으면 그것을, 없으면 NPC의 기본값을 쓴다.
	const ALCODoor* DoorActor = Cast<ALCODoor>(Door);
	const FLCODoorUsage* Usage = DoorActor ? DoorActor->FindNPCUsage(NPCId) : nullptr;

	if (Door->IsLocked())
	{
		const ELCODoorLockedAction Action = (Usage && Usage->bOverrideLockedAction) ? Usage->LockedAction : DefaultLockedDoorAction;
		if (Action == ELCODoorLockedAction::Kick)
		{
			OpenLockedDoorByForce(Door);
		}
		// Ignore면 열지 않는다. 막히면 이동이 실패하고 루틴이 다음 지점으로 넘어간다.
		return;
	}

	if (Usage && !Usage->bCanOpen)
	{
		return;
	}

	BeginPlainDoorOpen(Door, Usage ? Usage->OpenPause : -1.f);
}

void ALCONPCBase::OpenLockedDoorByForce(ALCOOpenableBase* Door)
{
	// 차는 연출이 있는 NPC(관리인)가 재정의한다. 기본은 아무것도 하지 않는다.
}

bool ALCONPCBase::ShouldCloseBehind(const ALCOOpenableBase* Door) const
{
	const ALCODoor* DoorActor = Cast<ALCODoor>(Door);
	const FLCODoorUsage* Usage = DoorActor ? DoorActor->FindNPCUsage(NPCId) : nullptr;
	if (Usage)
	{
		switch (Usage->CloseBehind)
		{
		case ELCODoorCloseBehind::Close:
			return true;
		case ELCODoorCloseBehind::LeaveOpen:
			return false;
		default:
			break;
		}
	}

	return bAutoCloseDoorsBehind;
}

void ALCONPCBase::BeginPlainDoorOpen(ALCOOpenableBase* Door, float Pause)
{
	if (!Door || bOpeningDoor)
	{
		return;
	}

	PlainOpenDoor = Door;
	bOpeningDoor = true;

	// 문을 여는 동안은 제자리에 멈춘다. 끝나면 원래 배율로 돌린다.
	PreDoorMoveSpeedScale = MoveSpeedScale;
	SetMoveSpeedScale(0.f);
	SetActorTickEnabled(true);

	GetWorldTimerManager().SetTimer(PlainOpenTimer, this, &ALCONPCBase::FinishPlainDoorOpen, FMath::Max(Pause >= 0.f ? Pause : PlainDoorOpenPause, 0.01f), false);
}

void ALCONPCBase::FinishPlainDoorOpen()
{
	if (ALCOOpenableBase* Door = PlainOpenDoor.Get())
	{
		if (!Door->IsOpen() && !Door->IsLocked())
		{
			Door->Open();

			// 지나간 뒤 닫을 문으로 기록한다.
			if (ShouldCloseBehind(Door))
			{
				DoorsOpenedByMe.AddUnique(Door);
			}
		}
	}

	bOpeningDoor = false;
	PlainOpenDoor.Reset();
	SetMoveSpeedScale(PreDoorMoveSpeedScale);
}

void ALCONPCBase::CheckCloseDoorsBehind()
{
	if (DoorsOpenedByMe.IsEmpty() || bOpeningDoor)
	{
		return;
	}

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);

	for (int32 Index = DoorsOpenedByMe.Num() - 1; Index >= 0; --Index)
	{
		ALCOOpenableBase* Door = DoorsOpenedByMe[Index].Get();

		// 이미 사라졌거나 닫혔으면(플레이어가 닫은 경우 포함) 기록만 지운다.
		if (!Door || !Door->IsOpen())
		{
			DoorsOpenedByMe.RemoveAtSwap(Index);
			continue;
		}

		// 지점의 연출이 다루는 문은 그쪽에 맡긴다.
		if (Door == ScriptedDoor.Get())
		{
			continue;
		}

		// 문 액터의 원점은 경첩 쪽 끝이라 문 앞에 서 있어도 멀게 나온다. 그래서 문 전체(바운딩 박스)에서의 거리로 잰다.
		const FBox DoorBox = Door->GetComponentsBoundingBox();
		const bool bFarFromMe = FMath::Sqrt(DoorBox.ComputeSquaredDistanceToPoint(GetActorLocation())) > DoorCloseDistance;
		const bool bPlayerFar = !Player || FMath::Sqrt(DoorBox.ComputeSquaredDistanceToPoint(Player->GetActorLocation())) > DoorCloseSafeDistance;

		if (bFarFromMe && bPlayerFar)
		{
			Door->Close();
			DoorsOpenedByMe.RemoveAtSwap(Index);
		}
	}
}
#pragma endregion

void ALCONPCBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 에디터에서 놓거나 옮길 때만 배치 위치를 저장한다. 플레이 중에는 밀려난 위치로 덮어쓰지 않는다.
	if (const UWorld* World = GetWorld(); World && !World->IsGameWorld())
	{
		PlacedLocation = Transform.GetLocation();
		bHasPlacedLocation = true;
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

	ClearParkedPropState();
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

	ClearParkedPropState();
	Prop->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Prop->SetActorLocationAndRotation(Location, FRotator(0.f, Rotation.Yaw, 0.f));
	Prop->SetActorEnableCollision(true);
	CarriedProp.Reset();
	UpperBodyState = ENPCUpperBodyState::None;
	SetMoveSpeedScale(1.f);
}

void ALCONPCBase::ParkCarriedProp()
{
	AActor* Prop = CarriedProp.Get();
	if (!Prop || bPropParked)
	{
		return;
	}

	// NPC 앞에 붙인 물건(카트)만 내려놓는다. 메시 소켓(손)에 든 가방 등은 대화 중에도 그대로 든다.
	USceneComponent* PropRoot = Prop->GetRootComponent();
	if (!PropRoot || PropRoot->GetAttachParent() != GetRootComponent())
	{
		return;
	}

	ParkedPropRelative = PropRoot->GetRelativeTransform();
	ParkedActorRotation = GetActorRotation();
	ParkedUpperBodyState = UpperBodyState;

	Prop->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Prop->SetActorEnableCollision(true);

	// 바로 앞에 놓인 카트에 NPC 캡슐이 걸리거나 밀려나지 않게 한다. (플레이어는 카트에 막힌다)
	MoveIgnoreActorAdd(Prop);

	UpperBodyState = ENPCUpperBodyState::None;
	bPropParked = true;
}

void ALCONPCBase::RegrabParkedProp()
{
	AActor* Prop = CarriedProp.Get();
	if (Prop && bPropParked)
	{
		Prop->SetActorEnableCollision(false);
		Prop->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		Prop->SetActorRelativeTransform(ParkedPropRelative);
		UpperBodyState = ParkedUpperBodyState;
	}

	ClearParkedPropState();
}

void ALCONPCBase::ClearParkedPropState()
{
	if (AActor* Prop = CarriedProp.Get())
	{
		MoveIgnoreActorRemove(Prop);
	}

	bPropParked = false;
	bReturningToParkedProp = false;
	ReturnToPropElapsed = 0.f;
}

void ALCONPCBase::TickReturnToParkedProp(float DeltaSeconds)
{
	ReturnToPropElapsed += DeltaSeconds;

	const FRotator Next = FMath::RInterpTo(GetActorRotation(), ParkedActorRotation, DeltaSeconds, TurnInterpSpeed);
	SetActorRotation(Next);

	// 거의 다 돌았거나, 2초가 지나도 못 맞추면(막힘 등) 방향을 바로 맞추고 카트를 잡는다.
	const float RemainingYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(Next.Yaw, ParkedActorRotation.Yaw));
	if (RemainingYaw < 1.f || ReturnToPropElapsed > 2.f)
	{
		SetActorRotation(ParkedActorRotation);
		RegrabParkedProp();
		ResumeLogicAfterConversation();
	}
}

#pragma endregion

#pragma region 상체 상태
float ALCONPCBase::UpdateIdleAnimAlpha(float DeltaSeconds)
{
	// 몽타주(문 열기, 닦기 등)는 애님 그래프에서 상체 레이어보다 앞에 있어 레이어에 덮이므로, 재생 중에는 대기 자세를 섞지 않는다.
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const bool bMontagePlaying = AnimInstance && AnimInstance->IsAnyMontagePlaying();

	// 대화 중에도 아래 깔린 대기 자세를 유지한다. (대화 레이어가 위에서 덮으므로 보이지 않고, 대화가 끝나면 손을 풀었다 다시 모으지 않고 바로 이어진다)
	const ENPCUpperBodyState UpperState = GetUpperBodyState();
	const bool bStill = GetVelocity().Size2D() < IdleAnimSpeedThreshold;
	const bool bCanUseIdlePose = IdleAnim
		&& bStill
		&& !bMontagePlaying
		&& GetPosture() == ENPCPosture::Standing
		&& (UpperState == ENPCUpperBodyState::None || UpperState == ENPCUpperBodyState::Talk);

	IdleStillTime = bCanUseIdlePose ? IdleStillTime + DeltaSeconds : 0.f;

	const float Target = (IdleStillTime >= IdleAnimDelay) ? 1.f : 0.f;
	const float Speed = (Target > IdleAnimAlpha) ? IdleAnimBlendInSpeed : IdleAnimBlendOutSpeed;
	IdleAnimAlpha = FMath::FInterpTo(IdleAnimAlpha, Target, DeltaSeconds, Speed);
	if (IdleAnimAlpha < 0.01f && Target == 0.f)
	{
		IdleAnimAlpha = 0.f;
	}
	return IdleAnimAlpha;
}
#pragma endregion

#pragma region 대화

void ALCONPCBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

#if ENABLE_DRAW_DEBUG
	if (bDrawDebugStatus && !DebugStatus.IsEmpty())
	{
#if !UE_BUILD_SHIPPING
		if (LCONPCDebug::IsTextEnabled())
		{
			DrawDebugString(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, GetSimpleCollisionHalfHeight() + 40.f), DebugStatus, nullptr, FColor::Yellow, 0.f, true);
		}
#endif
	}
#endif

	const bool bHeadActive = UpdateHeadLook(DeltaSeconds);

	// 대화가 끝나고 내려놓은 카트 쪽으로 몸을 되돌리는 중이면, 다 돌 때까지 Tick을 유지한다.
	if (bReturningToParkedProp)
	{
		TickReturnToParkedProp(DeltaSeconds);
		return;
	}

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
	if (!Target)
	{
		bHeadLookOutOfRange = false;
	}
	else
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
#if !UE_BUILD_SHIPPING
				if (LCONPCDebug::IsTextEnabled())
				{
					DrawDebugString(GetWorld(), Eye + FVector(0.f, 0.f, 25.f),
						FString::Printf(TEXT("Yaw %.1f / Pitch %.1f  (Aim-Eye pitch %.1f)"), HeadLookYaw, HeadLookPitch, (Aim - Eye).Rotation().Pitch),
						nullptr, FColor::White, 0.f, true);
				}
#endif
			}
#endif

			const FVector ToTarget = Aim - Eye;
		if (!ToTarget.IsNearlyZero())
		{
			const FRotator ToTargetRot = ToTarget.Rotation();
			const float DeltaYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, ToTargetRot.Yaw);

			// 머리가 돌아갈 수 있는 각도를 넘으면 끝에 걸쳐 두지 않고 정면으로 되돌린다.
			// 다시 보려면 한계보다 조금 더 안쪽으로 들어와야 한다. (경계에서 떨림 방지)
			const float AbsYaw = FMath::Abs(DeltaYaw);
			if (AbsYaw > MaxHeadYaw)
			{
				bHeadLookOutOfRange = true;
			}
			else if (AbsYaw < MaxHeadYaw - HeadLookReturnMargin)
			{
				bHeadLookOutOfRange = false;
			}

			if (!bHeadLookOutOfRange)
			{
				TargetYaw = FMath::Clamp(DeltaYaw, -MaxHeadYaw, MaxHeadYaw);
				TargetPitch = FMath::Clamp(ToTargetRot.Pitch, -MaxHeadPitch, MaxHeadPitch);
			}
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
	if (!Partner || bInConversation || IsConversationOnCooldown() || IsConversationBlockedByTutorial())
	{
		return;
	}

	bInConversation = true;
	ConversationPartner = Partner;

	// 카트를 밀고 있으면 그 자리에 내려놓고 손을 뗀다. (카트를 붙인 채 몸을 돌리면 카트가 플레이어를 뚫고 지나간다)
	// 대화가 끝나 카트 쪽으로 돌아가던 중에 다시 말을 걸면, 돌아가기를 멈추고 카트는 놓은 채로 둔다.
	bReturningToParkedProp = false;
	ParkCarriedProp();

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
	if (const UWorld* World = GetWorld())
	{
		constexpr double ConversationCooldownSeconds = 1.0;
		NextConversationTime = World->GetTimeSeconds() + ConversationCooldownSeconds;
	}
	ConversationPartner.Reset();
	// Tick은 머리가 정면으로 돌아오면 스스로 꺼진다.

	if (bPropParked)
	{
		// 카트를 놓았던 방향으로 몸을 되돌린 뒤 카트를 다시 잡고 BT를 재개한다. (TickReturnToParkedProp)
		bReturningToParkedProp = true;
		ReturnToPropElapsed = 0.f;
		SetActorTickEnabled(true);
	}
	else
	{
		ResumeLogicAfterConversation();
	}

	OnConversationEnded.Broadcast();
}

void ALCONPCBase::ResumeLogicAfterConversation()
{
	if (const AAIController* AIController = Cast<AAIController>(GetController()))
	{
		if (AIController->BrainComponent)
		{
			AIController->BrainComponent->ResumeLogic(TEXT("Conversation"));
		}
	}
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
	return !bCanTalk || bInConversation || IsConversationOnCooldown() || IsConversationBlockedByTutorial() || IsPlayerBeingChased();
}

bool ALCONPCBase::IsConversationBlockedByTutorial() const
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOTutorialSubsystem* Tutorials = Instance ? Instance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
	return Tutorials && Tutorials->IsSensePracticeActive(GetWorld());
}

bool ALCONPCBase::IsConversationOnCooldown() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < NextConversationTime;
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
	// 앉아 있는 NPC(이동 잠금 중)는 이동 모드를 되돌리지 않는다.
	if (UCharacterMovementComponent* Movement = GetCharacterMovement(); Movement && !bSeatLocked)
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

FLCOActorSaveState ALCONPCBase::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = bNPCActive;
	return State;
}

void ALCONPCBase::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// Arrival visibility follows current evidence, even when an older outdoor snapshot saved the NPC as active.
	if (ActorHasTag(LCOStoryIDs::BellboyArrivalTag))
	{
		RefreshArrivalBellboyVisibility();
		return;
	}

	// 배치 상태(bStartInactive)와 기록이 다를 때만 맞춘다. 루틴은 처음 지점부터 다시 시작한다.
	if (State.bIsEnabled && !bNPCActive)
	{
		ActivateNPC();
	}
	else if (!State.bIsEnabled && bNPCActive)
	{
		DeactivateNPC();
	}
	else
	{
		return;
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCONPCBase] %s: Restored as %s"), *GetName(), bNPCActive ? TEXT("active") : TEXT("inactive"));
}

bool ALCONPCBase::SwitchRoutineSet(FName SetName)
{
	// 이미 그 세트를 쓰는 중이면 여러 트리거를 지나가도 루틴이 처음부터 다시 시작되지 않게 한다.
	if (SetName != NAME_None && SetName == CurrentRoutineSetName)
	{
		return true;
	}

	for (const FLCORoutineSet& Set : RoutineSets)
	{
		if (Set.SetName == SetName)
		{
			Routine = Set.Spots;
			RoutineIndex = 0;
			VisitedOnceSpots.Reset();
			CurrentRoutineSetName = SetName;
			return true;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCONPCBase] %s has no routine set named %s."), *GetNameSafe(this), *SetName.ToString());
	return false;
}

bool ALCONPCBase::HasRoutineSet(FName SetName) const
{
	if (SetName.IsNone())
	{
		return false;
	}

	for (const FLCORoutineSet& Set : RoutineSets)
	{
		if (Set.SetName == SetName)
		{
			return true;
		}
	}
	return false;
}

#if WITH_EDITOR
EDataValidationResult ALCONPCBase::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	// 대화 DataTable이 NPCId로 NPC를 찾는다. 비어 있으면 대화가 시작되지 않는다.
	if (bCanTalk && NPCId.IsNone())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 대화 가능(bCanTalk)인데 NPCId가 비어 있습니다."), *GetName())));
		Result = EDataValidationResult::Invalid;
	}

	int32 EmptyRoutineSlots = 0;
	for (const TObjectPtr<ALCOActivitySpot>& Spot : Routine)
	{
		EmptyRoutineSlots += Spot ? 0 : 1;
	}
	if (EmptyRoutineSlots > 0)
	{
		Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Routine에 비어 있는 활동 지점 칸이 %d개 있습니다. (실행 시 건너뜁니다)"), *GetName(), EmptyRoutineSlots)));
	}

	TSet<FName> SeenSetNames;
	for (int32 SetIndex = 0; SetIndex < RoutineSets.Num(); ++SetIndex)
	{
		const FLCORoutineSet& Set = RoutineSets[SetIndex];
		if (Set.SetName.IsNone())
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: RoutineSets[%d]의 SetName이 비어 있습니다."), *GetName(), SetIndex)));
			Result = EDataValidationResult::Invalid;
		}
		else if (SeenSetNames.Contains(Set.SetName))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: RoutineSets에 같은 이름(%s)이 두 번 이상 있습니다. 앞의 세트만 쓰입니다."), *GetName(), *Set.SetName.ToString())));
			Result = EDataValidationResult::Invalid;
		}
		SeenSetNames.Add(Set.SetName);

		if (Set.Spots.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: 루틴 세트 %s에 활동 지점이 하나도 없습니다."), *GetName(), *Set.SetName.ToString())));
		}
	}

	return Result;
}
#endif

ALCOActivitySpot* ALCONPCBase::GetNextRoutineSpot()
{
	// 비어 있는 칸은 건너뛴다.
	for (int32 Attempt = 0; Attempt < Routine.Num(); ++Attempt)
	{
		ALCOActivitySpot* Spot = Routine[RoutineIndex % Routine.Num()];
		RoutineIndex = (RoutineIndex + 1) % Routine.Num();
		if (!Spot)
		{
			continue;
		}

		// 한 번짜리 지점은 이미 실행했으면 건너뛰고, 처음이면 실행한 것으로 기록한다.
		if (Spot->IsVisitOnce())
		{
			if (VisitedOnceSpots.Contains(Spot))
			{
				continue;
			}
			VisitedOnceSpots.Add(Spot);
		}
		return Spot;
	}

	return nullptr;
}

#pragma endregion
