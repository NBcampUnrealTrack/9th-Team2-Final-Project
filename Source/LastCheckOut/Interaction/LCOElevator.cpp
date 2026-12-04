#include "Interaction/LCOElevator.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Interaction/LCOInteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "TimerManager.h"

ALCOElevator::ALCOElevator()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Car = CreateDefaultSubobject<USceneComponent>(TEXT("Car"));
	Car->SetupAttachment(RootComponent);

	UnpoweredPrompt = NSLOCTEXT("LCOInteraction", "ElevatorUnpoweredPrompt", "작동하지 않는다");
	LockedFloorPrompt = NSLOCTEXT("LCOInteraction", "ElevatorLockedFloorPrompt", "카드키가 필요하다");
}

void ALCOElevator::BeginPlay()
{
	Super::BeginPlay();

	if (Floors.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOElevator] %s has no Floors"), *GetName());
		return;
	}

	CurrentFloorIndex = FMath::Clamp(StartFloorIndex, 0, Floors.Num() - 1);
	TargetFloorIndex = CurrentFloorIndex;
	State = ELCOElevatorState::Idle;
	bDoorsOpen = false;

	SnapCarToFloor(CurrentFloorIndex);
	InitialCarRelativeZ = Car->GetRelativeLocation().Z;

	const FName WireNames[] = { TEXT("Wire1"), TEXT("Wire2"), TEXT("CounterweightWire1"), TEXT("CounterweightWire2") };
	Wires.SetNum(UE_ARRAY_COUNT(WireNames));
	TArray<USceneComponent*> Components;
	GetComponents<USceneComponent>(Components);
	bool bHasBackLeftDoor = false;
	bool bHasBackRightDoor = false;
	for (USceneComponent* Component : Components)
	{
		const FName ComponentName = Component->GetFName();
		// Ignore only FName's instance number and the exact BP template suffix.
		// Do not use prefix matching: BackLeftDoorDecoration is not a rear door.
		const FName RearDoorBaseName(*ComponentName.GetPlainNameString());
		if (RearDoorBaseName == TEXT("BackLeftDoor") || RearDoorBaseName == TEXT("BackLeftDoor_GEN_VARIABLE"))
		{
			bHasBackLeftDoor |= IsValid(Component);
		}
		else if (RearDoorBaseName == TEXT("BackRightDoor") || RearDoorBaseName == TEXT("BackRightDoor_GEN_VARIABLE"))
		{
			bHasBackRightDoor |= IsValid(Component);
		}

		if (ComponentName == TEXT("CarWireAttach"))
		{
			CachedCarWireAttach = Component;
		}
		else if (ComponentName == TEXT("Counterweight"))
		{
			CachedCounterweight = Cast<UPrimitiveComponent>(Component);
		}

		for (int32 WireIndex = 0; WireIndex < Wires.Num(); ++WireIndex)
		{
			if (ComponentName == WireNames[WireIndex])
			{
				Wires[WireIndex] = Component;
			}
		}
	}

	bHasWireSystem = IsValid(CachedCarWireAttach.Get()) && IsValid(CachedCounterweight.Get())
		&& !Wires.ContainsByPredicate([](const TObjectPtr<USceneComponent>& Wire) { return !IsValid(Wire.Get()); });
	if (bHasWireSystem)
	{
		InitialCounterweightLocation = CachedCounterweight->GetRelativeLocation();
		// Evaluate the mesh bounds in Root space, including its rotation and scale.
		const FBoxSphereBounds Bounds = CachedCounterweight->CalcBounds(CachedCounterweight->GetRelativeTransform());
		InitialCounterweightTopZ = Bounds.Origin.Z + Bounds.BoxExtent.Z;
		for (int32 WireIndex = 0; WireIndex < Wires.Num(); ++WireIndex)
		{
			InitialWireScales[WireIndex] = Wires[WireIndex]->GetRelativeScale3D();
		}
		UpdateWireSystem();
	}

	bHasRearDoors = bHasBackLeftDoor && bHasBackRightDoor;
	SecretSequenceProgress = 0;
	CurrentDoorSide = GetDefaultDoorSide();
	OnElevatorInitialized(CurrentFloorIndex);
	OnInitializedDelegate.Broadcast(this, CurrentFloorIndex);
}

void ALCOElevator::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (State != ELCOElevatorState::Moving || !Floors.IsValidIndex(TargetFloorIndex))
	{
		SetActorTickEnabled(false);
		return;
	}

	// 목표 높이까지 이동 (X / Y는 그대로 유지)
	const FVector Location = Car->GetRelativeLocation();
	const float TargetZ = Floors[TargetFloorIndex].Height;
	const float Remaining = FMath::Abs(TargetZ - Location.Z);

	if (Acceleration > 0.f)
	{
		// 가속: 최고 속도까지 Acceleration만큼씩 증가
		// 감속: 남은 거리에서 Acceleration으로 멈출 수 있는 속도(√(2·a·d))를 넘지 않게 제한
		// (도착 직전 속도가 0에 가까워져 멈춰 버리지 않도록 최소 속도 유지)
		constexpr float MinApproachSpeed = 5.f;
		const float StoppableSpeed = FMath::Max(FMath::Sqrt(2.f * Acceleration * Remaining), MinApproachSpeed);
		CurrentSpeed = FMath::Min3(CurrentSpeed + Acceleration * DeltaTime, MoveSpeed, StoppableSpeed);
	}
	else
	{
		CurrentSpeed = MoveSpeed;
	}

	const float NewZ = FMath::FInterpConstantTo(Location.Z, TargetZ, DeltaTime, CurrentSpeed);
	Car->SetRelativeLocation(FVector(Location.X, Location.Y, NewZ));
	UpdateWireSystem();

	if (FMath::IsNearlyEqual(NewZ, TargetZ, KINDA_SMALL_NUMBER))
	{
		Arrive();
	}
}

void ALCOElevator::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	const FName FloorID = SourceComponent ? SourceComponent->GetInputID() : NAME_None;
	if (FloorID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOElevator] %s: %s has no InputID (set it to a FloorID)"), *GetName(), *GetNameSafe(SourceComponent));
		return;
	}

	// 이미 가고 있는 층 버튼을 다시 누른 경우: 새 요청 없이 눌림 피드백(버튼 소리 + Glow)만
	if (IsHeadingToFloor(FloorID))
	{
		OnFloorRequested(CurrentFloorIndex, TargetFloorIndex, Interactor);
		return;
	}

	RequestFloor(FloorID, Interactor);
}

bool ALCOElevator::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (State == ELCOElevatorState::Idle)
	{
		return false;
	}

	// 동작 중에는 지금 향하고 있는 층 버튼만 연타 허용 (다른 층 버튼은 잠김)
	const FName FloorID = SourceComponent ? SourceComponent->GetInputID() : NAME_None;
	return !IsHeadingToFloor(FloorID);
}

bool ALCOElevator::IsHeadingToFloor(FName FloorID) const
{
	// 출발~도착 전까지만 true (도착 후 문이 열리는 중에는 false → 불이 다시 켜지지 않음)
	return State != ELCOElevatorState::Idle
		&& !FloorID.IsNone()
		&& TargetFloorIndex != CurrentFloorIndex
		&& FindFloorIndex(FloorID) == TargetFloorIndex;
}

FText ALCOElevator::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return GetPromptForFloor(SourceComponent ? SourceComponent->GetInputID() : NAME_None, Interactor);
}

FText ALCOElevator::GetPromptForFloor(FName FloorID, const AActor* Interactor) const
{
	if (!bIsPowered)
	{
		return UnpoweredPrompt;
	}

	const int32 FloorIndex = FindFloorIndex(FloorID);
	if (Floors.IsValidIndex(FloorIndex) && !HasRequiredItem(Floors[FloorIndex], Interactor))
	{
		return LockedFloorPrompt;
	}

	// 그 외에는 버튼 컴포넌트의 기본 문구 (예: "2층", "엘리베이터 호출")
	return FText::GetEmpty();
}

FLCOActorSaveState ALCOElevator::SaveActorState_Implementation() const
{
	// 현재 층은 저장하지 않음 (불러오면 항상 시작 층에서 대기)
	FLCOActorSaveState SaveState;
	SaveState.bIsEnabled = bIsPowered;
	return SaveState;
}

void ALCOElevator::LoadActorState_Implementation(const FLCOActorSaveState& SaveState)
{
	// 전원만 복원. 층은 BeginPlay에서 이미 시작 층으로 맞춰져 있음
	bIsPowered = SaveState.bIsEnabled;
	// Discard partial secret input on load without changing the current doors or floor.
	SecretSequenceProgress = 0;

	UE_LOG(LogTemp, Log, TEXT("[LCOElevator] %s LoadActorState (Powered: %d)"), *GetName(), bIsPowered);
}

bool ALCOElevator::RequestFloor(FName FloorID, AActor* Requester)
{
	if (State != ELCOElevatorState::Idle)
	{
		return false;
	}

	int32 FloorIndex = INDEX_NONE;
	if (!CanRequestFloor(FloorID, Requester, FloorIndex))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOElevator] %s Request denied: %s"), *GetName(), *FloorID.ToString());
		OnRequestDenied(Requester, FloorIndex);
		return false;
	}

	GetWorldTimerManager().ClearTimer(DoorTimerHandle);
	// 같은 층 호출은 이동/비밀 순서 판정 없이, 마지막 도착에서 정한 방향으로 연다.
	if (FloorIndex == CurrentFloorIndex)
	{
		if (bDoorsOpen)
		{
			CallAfterDelay(&ALCOElevator::StartClosingDoors, AutoCloseDelay);
		}
		else
		{
			StartOpeningDoors();
		}
		return true;
	}

	TargetFloorIndex = FloorIndex;

	UE_LOG(LogTemp, Log, TEXT("[LCOElevator] %s Request: %s -> %s"), *GetName(), *GetCurrentFloorID().ToString(), *FloorID.ToString());

	OnFloorRequested(CurrentFloorIndex, TargetFloorIndex, Requester);
	StartClosingDoors();
	return true;
}

void ALCOElevator::SetPowered(bool bNewPowered)
{
	if (bIsPowered == bNewPowered)
	{
		return;
	}

	bIsPowered = bNewPowered;

	UE_LOG(LogTemp, Log, TEXT("[LCOElevator] %s Powered: %d"), *GetName(), bIsPowered);
}

FName ALCOElevator::GetCurrentFloorID() const
{
	return Floors.IsValidIndex(CurrentFloorIndex) ? Floors[CurrentFloorIndex].FloorID : NAME_None;
}

int32 ALCOElevator::FindFloorIndex(FName FloorID) const
{
	return Floors.IndexOfByPredicate([FloorID](const FLCOElevatorFloor& Floor)
	{
		return Floor.FloorID == FloorID;
	});
}

bool ALCOElevator::CanRequestFloor(FName FloorID, const AActor* Requester, int32& OutFloorIndex) const
{
	OutFloorIndex = FindFloorIndex(FloorID);

	if (OutFloorIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOElevator] %s: unknown FloorID %s"), *GetName(), *FloorID.ToString());
		return false;
	}

	return bIsPowered && HasRequiredItem(Floors[OutFloorIndex], Requester);
}

bool ALCOElevator::HasRequiredItem(const FLCOElevatorFloor& Floor, const AActor* Requester) const
{
	if (Floor.RequiredItemID.IsNone())
	{
		return true;
	}

	const UInventoryComponent* Inventory = IsValid(Requester) ? Requester->FindComponentByClass<UInventoryComponent>() : nullptr;
	return Inventory && Inventory->HasItem(Floor.RequiredItemID);
}

void ALCOElevator::StartClosingDoors()
{
	GetWorldTimerManager().ClearTimer(DoorTimerHandle);
	State = ELCOElevatorState::DoorsClosing;
	if (!bDoorsOpen)
	{
		// Already closed: retain the departure delay without replaying the animation.
		HandleDoorsClosed();
		return;
	}

	OnDoorsClosing(CurrentFloorIndex);
	OnDoorsClosingDelegate.Broadcast(this, CurrentFloorIndex);

	GetWorldTimerManager().SetTimer(DoorTimerHandle, this, &ALCOElevator::HandleDoorsClosed, FMath::Max(DoorDuration, KINDA_SMALL_NUMBER), false);
}

void ALCOElevator::HandleDoorsClosed()
{
	bDoorsOpen = false;
	if (TargetFloorIndex == CurrentFloorIndex)
	{
		// Automatic closing completes at this floor; it must not trigger a new arrival.
		State = ELCOElevatorState::Idle;
		return;
	}

	// 문이 다 닫힌 뒤 잠시 멈췄다가 출발 (State는 DoorsClosing 유지 → 상호작용 잠김)
	CallAfterDelay(&ALCOElevator::StartMoving, DepartureDelay);
}

void ALCOElevator::StartMoving()
{
	State = ELCOElevatorState::Moving;
	CurrentSpeed = 0.f;
	OnMoveStarted(CurrentFloorIndex, TargetFloorIndex);

	SetActorTickEnabled(true);
}

void ALCOElevator::Arrive()
{
	SetActorTickEnabled(false);
	CurrentSpeed = 0.f;

	CurrentFloorIndex = TargetFloorIndex;
	UpdateArrivalDoorSide();

	UE_LOG(LogTemp, Log, TEXT("[LCOElevator] %s Arrived: %s"), *GetName(), *GetCurrentFloorID().ToString());

	OnArrived(CurrentFloorIndex);
	OnArrivedDelegate.Broadcast(this, CurrentFloorIndex);

	// 도착 후 잠시 멈췄다가 문 열기 (State는 Moving 유지 → 상호작용 잠김. Tick은 꺼져 있음)
	CallAfterDelay(&ALCOElevator::StartOpeningDoors, ArrivalDelay);
}

ELCOElevatorDoorSide ALCOElevator::GetDefaultDoorSide() const
{
	return bHasRearDoors && bUseRearDoorsAtB1 && GetCurrentFloorID() == TEXT("B1")
		? ELCOElevatorDoorSide::Back : ELCOElevatorDoorSide::Front;
}

void ALCOElevator::UpdateArrivalDoorSide()
{
	if (!bUseRearDoorsAtB1)
	{
		CurrentDoorSide = ELCOElevatorDoorSide::Front;
		return;
	}

	CurrentDoorSide = GetDefaultDoorSide();
	if (!bHasRearDoors)
	{
		return;
	}

	static const FName SecretSequence[] = { TEXT("4F"), TEXT("2F"), TEXT("3F"), TEXT("1F"), TEXT("B1") };
	const FName ArrivedFloorID = GetCurrentFloorID();
	if (ArrivedFloorID == SecretSequence[SecretSequenceProgress])
	{
		++SecretSequenceProgress;
	}
	else
	{
		// A mismatching 4F arrival can immediately start a fresh sequence.
		SecretSequenceProgress = ArrivedFloorID == SecretSequence[0] ? 1 : 0;
	}

	if (SecretSequenceProgress == UE_ARRAY_COUNT(SecretSequence))
	{
		CurrentDoorSide = ELCOElevatorDoorSide::Front;
		SecretSequenceProgress = 0;
	}
}

void ALCOElevator::StartOpeningDoors()
{
	GetWorldTimerManager().ClearTimer(DoorTimerHandle);
	State = ELCOElevatorState::DoorsOpening;
	OnDoorsOpening(CurrentFloorIndex);
	OnDoorsOpeningDelegate.Broadcast(this, CurrentFloorIndex);

	GetWorldTimerManager().SetTimer(DoorTimerHandle, this, &ALCOElevator::FinishOpeningDoors, FMath::Max(DoorDuration, KINDA_SMALL_NUMBER), false);
}

void ALCOElevator::CallAfterDelay(void (ALCOElevator::*Function)(), float Delay)
{
	if (Delay <= 0.f)
	{
		(this->*Function)();
		return;
	}

	GetWorldTimerManager().SetTimer(DoorTimerHandle, this, Function, Delay, false);
}

void ALCOElevator::FinishOpeningDoors()
{
	bDoorsOpen = true;
	State = ELCOElevatorState::Idle;
	CallAfterDelay(&ALCOElevator::StartClosingDoors, AutoCloseDelay);
}

void ALCOElevator::UpdateWireSystem()
{
	if (!bHasWireSystem)
	{
		return;
	}

	// Car and Counterweight both use Root-relative positions, independent of floor numbers.
	const float CarDeltaZ = Car->GetRelativeLocation().Z - InitialCarRelativeZ;
	CachedCounterweight->SetRelativeLocation(InitialCounterweightLocation - FVector(0.f, 0.f, CarDeltaZ));

	const float CarAttachZ = RootComponent->GetComponentTransform().InverseTransformPosition(CachedCarWireAttach->GetComponentLocation()).Z;
	const float CounterweightTopZ = InitialCounterweightTopZ - CarDeltaZ;
	constexpr float WireMeshLength = 100.f;
	for (int32 WireIndex = 0; WireIndex < Wires.Num(); ++WireIndex)
	{
		USceneComponent* Wire = Wires[WireIndex].Get();
		const float TargetZ = WireIndex < 2 ? CarAttachZ : CounterweightTopZ;
		const float Length = FMath::Max(Wire->GetRelativeLocation().Z - TargetZ, 0.f);
		// Account for the BP rotation while keeping the top origin and X/Y scale fixed.
		const float VerticalAxis = FMath::Abs(Wire->GetRelativeRotation().RotateVector(FVector::UpVector).Z);
		FVector Scale = InitialWireScales[WireIndex];
		const float ScaleSign = Scale.Z < 0.f ? -1.f : 1.f;
		Scale.Z = VerticalAxis > KINDA_SMALL_NUMBER ? ScaleSign * Length / (WireMeshLength * VerticalAxis) : 0.f;
		Wire->SetRelativeScale3D(Scale);
	}
}

void ALCOElevator::SnapCarToFloor(int32 FloorIndex)
{
	if (!Floors.IsValidIndex(FloorIndex))
	{
		return;
	}

	const FVector Location = Car->GetRelativeLocation();
	Car->SetRelativeLocation(FVector(Location.X, Location.Y, Floors[FloorIndex].Height));
}
