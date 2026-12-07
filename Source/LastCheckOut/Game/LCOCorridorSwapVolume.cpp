#include "Game/LCOCorridorSwapVolume.h"
#include "Player/LCOPlayerController.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/ArrowComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Game/LCOScareTypes.h"
#include "UI/LCODialogueSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "TimerManager.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Interaction/LCOInteractComponent.h"

ALCOCorridorSwapVolume::ALCOCorridorSwapVolume()
{
	// 플레이어가 볼륨 안에 있을 때만 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	// 플레이어 틱(시야각 갱신) 뒤에 실행해야 줌이 덮어써지지 않음
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(200.f, 150.f, 150.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Purple;                 // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임

	DeadEndArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("DeadEndArrow"));
	DeadEndArrow->SetupAttachment(TriggerBox);
	DeadEndArrow->ArrowSize = 3.f;
	DeadEndArrow->SetHiddenInGame(true);
}

void ALCOCorridorSwapVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	TriggerBox->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);

	// 걸어온 복도를 막을 벽은 처음엔 숨김
	SetActorsVisible(ActorsToShow, false);

	// 배치 실수 확인용
	if (ActorsToHide.IsEmpty() || ActorsToShow.IsEmpty())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOCorridorSwap] %s: ActorsToHide = %d, ActorsToShow = %d (empty list)"),
			*GetName(), ActorsToHide.Num(), ActorsToShow.Num());
	}
}

void ALCOCorridorSwapVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bHasSwapped || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	bPlayerInside = true;
	SetActorTickEnabled(true);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Player entered"), *GetName());
}

void ALCOCorridorSwapVolume::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (!Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	bPlayerInside = false;

	// 바뀐 뒤 대상을 볼 때까지는 볼륨 밖에서도 계속 확인
	if (!bWaitingForSeen)
	{
		SetActorTickEnabled(false);
	}
}

void ALCOCorridorSwapVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 대상을 본 뒤 잠긴 동안: 시점 고정
	if (bPlayerLocked)
	{
		UpdateSeenFocus(DeltaSeconds);
		return;
	}

	// 바뀐 뒤: 대상을 볼 때까지 대기
	if (bWaitingForSeen)
	{
		float SeenAngle = 0.f;
		float SeenHalfFOV = 0.f;
		if (GetCameraYawAngle(SeenAngle, SeenHalfFOV) && IsSwapTargetInView(SeenAngle, SeenHalfFOV))
		{
			bWaitingForSeen = false;

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Swap target seen (Dialogue = %s)"),
				*GetName(), *SeenDialogueID.ToString());

			LockPlayerForSeen();
			// 시점 고정이 있으면 잠긴 동안 계속 틱
			SetActorTickEnabled(bPlayerLocked && bTurnToSeenTarget && IsValid(SwapSeenTarget));
			OnSwapTargetSeen();

			// 대화가 없으면 Delay 뒤 잠금만 풀기
			// 대화가 없으면 SeenFocusDuration 동안 시점만 고정한 뒤 해제
			const float NextDelay = SeenDialogueID.IsNone() ? SeenFocusDuration : SeenDialogueDelay;
			if (NextDelay > 0.f)
			{
				GetWorldTimerManager().SetTimer(SeenDialogueTimer, this, &ThisClass::StartSeenDialogue, NextDelay, false);
			}
			else
			{
				StartSeenDialogue();
			}
		}
		return;
	}

	if (!bPlayerInside || bHasSwapped)
	{
		SetActorTickEnabled(false);
		return;
	}

	float Angle = 0.f;
	float HalfFOV = 0.f;
	if (!GetCameraYawAngle(Angle, HalfFOV))
	{
		return;
	}

	// 1) 먼저 막다른 길을 정면으로 봐야 함 (볼륨에 들어오자마자 바뀌는 것 방지)
	if (!bHasSeenDeadEnd)
	{
		if (Angle <= DeadEndLookAngle)
		{
			bHasSeenDeadEnd = true;

			// Log Test
			UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Dead end seen"), *GetName());
		}
		return;
	}

	// 2) 앞(막다른 길)도 뒤(걸어온 복도)도 화면에 안 보이는 순간 바꿈
	const float ViewLimit = HalfFOV + ViewMargin;
	const bool bFrontInView = Angle < ViewLimit;
	const bool bBackInView = Angle > 180.f - ViewLimit;

	if (!bFrontInView && !bBackInView)
	{
		ApplySwappedState();

		// 대상 / 대화가 지정돼 있으면 볼 때까지 계속 확인
		bWaitingForSeen = IsValid(SwapSeenTarget) || !SeenDialogueID.IsNone();
		SetActorTickEnabled(bWaitingForSeen);

		// 독백 전에 대상에게 먼저 말을 거는 것 방지
		if (bWaitingForSeen)
		{
			SetSeenTargetInteractionBlocked(true);
		}

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Swapped (CameraAngle = %.1f, ViewLimit = %.1f)"),
			*GetName(), Angle, ViewLimit);

		OnCorridorSwapped();
	}
}

bool ALCOCorridorSwapVolume::GetCameraYawAngle(float& OutAngle, float& OutHalfFOV) const
{
	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager)
	{
		return false;
	}

	// 위아래(Pitch)는 무시하고 좌우 방향만 비교
	FVector CameraDir = CameraManager->GetCameraRotation().Vector();
	CameraDir.Z = 0.f;
	FVector DeadEndDir = GetActorForwardVector();
	DeadEndDir.Z = 0.f;

	if (!CameraDir.Normalize() || !DeadEndDir.Normalize())
	{
		return false;
	}

	const float Dot = FMath::Clamp(FVector::DotProduct(CameraDir, DeadEndDir), -1.f, 1.f);
	OutAngle = FMath::RadiansToDegrees(FMath::Acos(Dot));
	OutHalfFOV = CameraManager->GetFOVAngle() * 0.5f;
	return true;
}

bool ALCOCorridorSwapVolume::IsSwapTargetInView(float CameraAngle, float HalfFOV) const
{
	if (IsValid(SwapSeenTarget))
	{
		// 발밑이 아니라 몸 가운데 기준
		FVector Origin;
		FVector Extent;
		SwapSeenTarget->GetActorBounds(false, Origin, Extent);
		return LCOScare::IsLocationInView(this, Origin, 10.f);
	}

	// 대상이 없으면 걸어온 방향(화살표 반대)을 바라볼 때
	return CameraAngle > 180.f - HalfFOV;
}

void ALCOCorridorSwapVolume::StartSeenDialogue()
{
	if (SeenDialogueID.IsNone())
	{
		UnlockPlayerForSeen();
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!DialogueSubsystem)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOCorridorSwap] %s: Dialogue subsystem not found"), *GetName());
		UnlockPlayerForSeen();
		return;
	}

	DialogueSubsystem->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleSeenDialogueFinished);
	const bool bStarted = DialogueSubsystem->StartDialogue(SeenDialogueID, SeenDialogueStartNode, UGameplayStatics::GetPlayerPawn(this, 0));

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: StartDialogue %s / %s (Started = %s)"),
		*GetName(), *SeenDialogueID.ToString(), *SeenDialogueStartNode.ToString(), bStarted ? TEXT("true") : TEXT("false"));

	// 시작 실패 시 갇히지 않게 바로 풀기
	if (!bStarted)
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleSeenDialogueFinished);
		UnlockPlayerForSeen();
	}
}

void ALCOCorridorSwapVolume::HandleSeenDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	if (DialogueID != SeenDialogueID)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	if (ULCODialogueSubsystem* DialogueSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr)
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleSeenDialogueFinished);
	}

	UnlockPlayerForSeen();
}

void ALCOCorridorSwapVolume::LockPlayerForSeen()
{
	if (!bLockPlayerOnSeen || bPlayerLocked)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		return;
	}

	LockedPlayerController = PlayerController;
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController); LCOPC && LCOPC->IsLocalController())
		LCOPC->SetActionRestricted(true, this);
	PlayerController->SetIgnoreMoveInput(true);
	PlayerController->SetIgnoreLookInput(true);
	bPlayerLocked = true;

	// 줌 기준 시야각 기억
	const APawn* PlayerPawn = PlayerController->GetPawn();
	const UCameraComponent* PlayerCamera = PlayerPawn ? PlayerPawn->FindComponentByClass<UCameraComponent>() : nullptr;
	SeenBaseFOV = PlayerCamera ? PlayerCamera->FieldOfView : 0.f;
	SeenCurrentFOV = SeenBaseFOV;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Player locked (TurnToTarget = %s)"),
		*GetName(), bTurnToSeenTarget ? TEXT("true") : TEXT("false"));
}

void ALCOCorridorSwapVolume::UnlockPlayerForSeen()
{
	APlayerController* PlayerController = LockedPlayerController.Get();
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController)) LCOPC->SetActionRestricted(false, this);
	LockedPlayerController.Reset();
	SetSeenTargetInteractionBlocked(false);

	if (!bPlayerLocked)
	{
		return;
	}
	bPlayerLocked = false;
	if (!PlayerController)
	{
		return;
	}

	SetActorTickEnabled(false);

	// 시야각은 플레이어 쪽에서 원래 값으로 서서히 돌아감
	PlayerController->SetIgnoreMoveInput(false);
	PlayerController->SetIgnoreLookInput(false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Player unlocked"), *GetName());
}

void ALCOCorridorSwapVolume::UpdateSeenFocus(float DeltaSeconds)
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	APawn* PlayerPawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	if (!PlayerPawn || !IsValid(SwapSeenTarget) || !bTurnToSeenTarget)
	{
		return;
	}

	UCameraComponent* PlayerCamera = PlayerPawn->FindComponentByClass<UCameraComponent>();
	const FVector CameraLocation = PlayerCamera ? PlayerCamera->GetComponentLocation() : PlayerController->PlayerCameraManager->GetCameraLocation();

	// 바라볼 위치: 대상 머리 뼈 (없으면 대상 중심)
	FVector FocusLocation;
	FVector Extent;
	SwapSeenTarget->GetActorBounds(false, FocusLocation, Extent);
	if (const ACharacter* TargetCharacter = Cast<ACharacter>(SwapSeenTarget))
	{
		const USkeletalMeshComponent* TargetMesh = TargetCharacter->GetMesh();
		if (TargetMesh && TargetMesh->DoesSocketExist(SeenFocusBone))
		{
			FocusLocation = TargetMesh->GetSocketLocation(SeenFocusBone);
		}
	}

	const FRotator DesiredRotation = (FocusLocation - CameraLocation).Rotation();
	PlayerController->SetControlRotation(FMath::RInterpTo(PlayerController->GetControlRotation(), DesiredRotation, DeltaSeconds, SeenTurnSpeed));

	// 플레이어 틱 이후라 여기서 정한 시야각이 화면에 적용됨
	if (PlayerCamera && SeenBaseFOV > 0.f && SeenZoomFOV > 0.f)
	{
		SeenCurrentFOV = FMath::FInterpTo(SeenCurrentFOV, SeenBaseFOV - SeenZoomFOV, DeltaSeconds, SeenZoomSpeed);
		PlayerCamera->SetFieldOfView(SeenCurrentFOV);
	}
}

void ALCOCorridorSwapVolume::SetSeenTargetInteractionBlocked(bool bBlocked)
{
	if (bBlocked)
	{
		if (!IsValid(SwapSeenTarget) || BlockedInteractComponents.Num() > 0)
		{
			return;
		}

		// bInteractionEnabled는 protected라 리플렉션으로 현재 값만 읽음 (원래 꺼져 있던 건 건드리지 않음)
		const FBoolProperty* EnabledProperty = FindFProperty<FBoolProperty>(ULCOInteractComponent::StaticClass(), TEXT("bInteractionEnabled"));

		TArray<ULCOInteractComponent*> InteractComponents;
		SwapSeenTarget->GetComponents(InteractComponents);
		for (ULCOInteractComponent* InteractComponent : InteractComponents)
		{
			if (!InteractComponent)
			{
				continue;
			}

			const bool bWasEnabled = !EnabledProperty || EnabledProperty->GetPropertyValue_InContainer(InteractComponent);
			if (bWasEnabled)
			{
				InteractComponent->SetInteractionEnabled(false);
				BlockedInteractComponents.Add(InteractComponent);
			}
		}
	}
	else
	{
		if (BlockedInteractComponents.Num() == 0)
		{
			return;
		}

		for (ULCOInteractComponent* InteractComponent : BlockedInteractComponents)
		{
			if (IsValid(InteractComponent))
			{
				InteractComponent->SetInteractionEnabled(true);
			}
		}
		BlockedInteractComponents.Reset();
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Target interaction %s"),
		*GetName(), bBlocked ? TEXT("blocked") : TEXT("restored"));
}

void ALCOCorridorSwapVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 맵 이동 등으로 도중에 사라져도 플레이어가 잠긴 채로 남지 않게
	GetWorldTimerManager().ClearTimer(SeenDialogueTimer);
	UnlockPlayerForSeen();

	Super::EndPlay(EndPlayReason);
}

void ALCOCorridorSwapVolume::ApplySwappedState()
{
	bHasSwapped = true;
	SetActorsVisible(ActorsToHide, false);
	SetActorsVisible(ActorsToShow, true);
}

void ALCOCorridorSwapVolume::SetActorsVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible)
{
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			Actor->SetActorHiddenInGame(!bVisible);
			Actor->SetActorEnableCollision(bVisible);
		}
	}
}

FLCOActorSaveState ALCOCorridorSwapVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasSwapped;
	return State;
}

void ALCOCorridorSwapVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 이미 바뀐 기록이면 연출 없이 바뀐 상태로 맞춤
	if (!State.bIsEnabled && !bHasSwapped)
	{
		ApplySwappedState();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOCorridorSwap] %s: Restored as swapped"), *GetName());
	}
}
