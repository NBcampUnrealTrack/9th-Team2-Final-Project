#include "Player/LCOSenseComponent.h"
#include "Core/LCOAudio.h"

#include "CameraCapture/LCOCameraCapturePointComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Interaction/LCOContainer.h"
#include "Interaction/LCODrawerContainer.h"
#include "Interaction/LCOInteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Item/LCOFieldItem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOStaminaComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "UObject/ConstructorHelpers.h"

ULCOSenseComponent::ULCOSenseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 감각 발동 사운드 기본값 (BP Class Defaults에서 덮어쓸 수 있음)
	static ConstructorHelpers::FObjectFinder<USoundBase> SenseActivateSoundFinder(TEXT("/Game/Audio/SFX/Sense/SFX_Sense_Activate.SFX_Sense_Activate"));
	if (SenseActivateSoundFinder.Succeeded())
	{
		SenseActivateSound = SenseActivateSoundFinder.Object;
	}

	// 감각 거부 사운드 기본값 (횟수 0 / 스태미나 부족)
	static ConstructorHelpers::FObjectFinder<USoundBase> SenseDeniedSoundFinder(TEXT("/Game/Audio/SFX/Sense/SFX_Sense_Denied.SFX_Sense_Denied"));
	if (SenseDeniedSoundFinder.Succeeded())
	{
		SenseDeniedSound = SenseDeniedSoundFinder.Object;
	}
}

void ULCOSenseComponent::BeginPlay()
{
	Super::BeginPlay();

	CurrentSenseCharges = MaxSenseCharges;
}

void ULCOSenseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearSenseHighlights();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::EndPlay(EndPlayReason);
}

// ---------- 사용 횟수 ----------

void ULCOSenseComponent::SetSenseCharges(int32 NewCharges)
{
	const int32 Clamped = FMath::Clamp(NewCharges, 0, MaxSenseCharges);
	if (Clamped == CurrentSenseCharges)
	{
		return;
	}

	CurrentSenseCharges = Clamped;
	UpdateRechargeTimer();
	OnSenseChargesChanged.Broadcast(CurrentSenseCharges, MaxSenseCharges);
}

void ULCOSenseComponent::RestoreSenseCharges(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	SetSenseCharges(CurrentSenseCharges + Amount);
}

void ULCOSenseComponent::UpdateRechargeTimer()
{
	UWorld* World = GetWorld();
	if (!World || !HasBegunPlay()) return;

	FTimerManager& Timers = World->GetTimerManager();
	if (CurrentSenseCharges >= MaxSenseCharges)
	{
		Timers.ClearTimer(SenseRechargeTimer);
	}
	else if (!Timers.TimerExists(SenseRechargeTimer))
	{
		Timers.SetTimer(SenseRechargeTimer, this, &ThisClass::RechargeOneSenseCharge, SenseRechargeInterval);
	}
}

void ULCOSenseComponent::RechargeOneSenseCharge()
{
	GetWorld()->GetTimerManager().ClearTimer(SenseRechargeTimer);
	RestoreSenseCharges(1);
}

float ULCOSenseComponent::GetRechargeTimeRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimerManager().GetTimerRemaining(SenseRechargeTimer) : -1.f;
}

void ULCOSenseComponent::RestoreRechargeTime(float RemainingTime)
{
	UWorld* World = GetWorld();
	if (World && CurrentSenseCharges < MaxSenseCharges && RemainingTime >= 0.f)
	{
		const float Delay = FMath::Clamp(RemainingTime, 0.01f, SenseRechargeInterval);
		World->GetTimerManager().SetTimer(SenseRechargeTimer, this, &ThisClass::RechargeOneSenseCharge, Delay);
	}
}

// ---------- 사용 ----------

int32 ULCOSenseComponent::GetCurrentStamina() const
{
	const AActor* Owner = GetOwner();
	const ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr;
	return Stamina ? Stamina->GetCurrentStamina() : 0;
}

int32 ULCOSenseComponent::GetRequiredStamina() const
{
	// 최대 스태미나 버프와 관계없이 기본 최대치 기준 (버프 정보는 캐릭터가 가지고 있음)
	if (const ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		return Character->GetBaseMaxStamina();
	}

	const AActor* Owner = GetOwner();
	const ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr;
	return Stamina ? Stamina->GetMaxStamina() : 0;
}

namespace
{
	// 플레이어가 직접 조작 중인지 (대화 / 택시 인트로 / 컷신 / 로딩 / UI 중이면 false)
	bool IsOwnerInDirectControl(const UActorComponent* Component)
	{
		const APawn* OwnerPawn = Component ? Cast<APawn>(Component->GetOwner()) : nullptr;
		const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
		const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		const ULCOInteractionPromptSubsystem* Prompt = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>() : nullptr;
		return !Prompt || Prompt->IsPlayerInDirectControl();
	}
}

bool ULCOSenseComponent::CanUseSense() const
{
	return CurrentSenseCharges >= 1 && GetCurrentStamina() >= GetRequiredStamina();
}

bool ULCOSenseComponent::IsSenseHolding() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(SenseHoldTimer);
}

float ULCOSenseComponent::GetSenseHoldProgress() const
{
	if (!IsSenseHolding())
	{
		return 0.f;
	}

	return FMath::Clamp(GetWorld()->GetTimerManager().GetTimerElapsed(SenseHoldTimer) / SenseHoldTime, 0.f, 1.f);
}

void ULCOSenseComponent::BeginSenseHold()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 대화 / 인트로 / 컷신 중에는 아무 반응 없이 무시 (거부 연출도 없음)
	if (!IsOwnerInDirectControl(this))
	{
		return;
	}

	// 조건이 안 되면 홀드도 시작하지 않음 (자원 소모 / 결과 브로드캐스트 없음)
	if (!CanUseSense())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense unavailable (Charges %d, Stamina %d / Required %d)"),
			CurrentSenseCharges, GetCurrentStamina(), GetRequiredStamina());
		NotifySenseDenied();
		return;
	}

	World->GetTimerManager().SetTimer(SenseHoldTimer, this, &ThisClass::ActivateSense, SenseHoldTime, false);
}

void ULCOSenseComponent::CancelSenseHold()
{
	if (!IsSenseHolding())
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(SenseHoldTimer);
	UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense canceled"));
}

void ULCOSenseComponent::ActivateSense()
{
	// 홀드하는 동안 상태가 바뀌었을 수 있으므로 다시 확인 (달리기로 스태미나 소모, 메뉴 열림 등)
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ALCOPlayerController* PC = OwnerPawn ? Cast<ALCOPlayerController>(OwnerPawn->GetController()) : nullptr;
	if ((PC && PC->IsInUIMode()) || !IsOwnerInDirectControl(this) || !CanUseSense())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense blocked on activate"));
		return;
	}

	SetSenseCharges(CurrentSenseCharges - 1);

	const AActor* Owner = GetOwner();
	if (ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr)
	{
		Stamina->ConsumeStamina(GetRequiredStamina());
	}

	if (SenseActivateSound)
	{
		LCOAudio::PlayGameplaySound2D(this, SenseActivateSound);
	}

	const bool bSuccess = StartSenseWave();

	UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense %s, charges %d/%d"),
		bSuccess ? TEXT("Targets found") : TEXT("No targets"), CurrentSenseCharges, MaxSenseCharges);

	OnSenseUsed.Broadcast(bSuccess);
}

namespace
{
	bool IsSenseItem(const ALCOPlayerCharacter& Player, const ULCONotebookSubsystem* Notebook, FName ItemID)
	{
		const UInventoryComponent* Inventory = Player.GetInventory();
		const FItemData* Item = Inventory && !ItemID.IsNone() ? Inventory->GetItemData(ItemID) : nullptr;
		return Item && (Item->ItemType == EItemType::Consumable
			|| (Item->ItemType == EItemType::Evidence && Inventory->CanAddItem(ItemID)
				&& (!Notebook || !Notebook->HasEntry(ItemID))));
	}

	bool IsSenseItemTarget(AActor& Actor, ALCOPlayerCharacter& Player, const ULCONotebookSubsystem* Notebook)
	{
		if (Actor.IsHidden()) return false;
		if (const ALCOFieldItem* FieldItem = Cast<ALCOFieldItem>(&Actor))
		{
			return !FieldItem->IsInteractionLocked_Implementation(nullptr, &Player)
				&& IsSenseItem(Player, Notebook, FieldItem->GetItemID());
		}
		if (const ALCOContainer* Container = Cast<ALCOContainer>(&Actor))
		{
			return Container->GetContainedItems().ContainsByPredicate([&Player, Notebook](const FLCOContainerItem& Item)
			{
				return Item.Quantity > 0 && IsSenseItem(Player, Notebook, Item.ItemID);
			});
		}
		return false;
	}

	bool IsSensePhotoTarget(const ULCOCameraCapturePointComponent& Point, const ULCONotebookSubsystem* Notebook,
		const ULCOPhotoSubsystem* Photos, const ULCOPhotoQuestSubsystem* PhotoQuest)
	{
		const FName ID = Point.CaptureID;
		if (ID.IsNone() || !Point.CanCapture() || (Notebook && Notebook->HasEntry(ID)) || (Photos && Photos->HasPhoto(ID)))
		{
			return false;
		}
		const ELCOPhotoSpotState Spot = PhotoQuest ? PhotoQuest->GetSpotState(ID) : ELCOPhotoSpotState::NotQuestSpot;
		return Spot == ELCOPhotoSpotState::NotQuestSpot || Spot == ELCOPhotoSpotState::Allowed;
	}

	bool IsAboveSenseFloor(const UWorld& World, const AActor& Target, const AActor& Player, double FeetZ)
	{
		// An upper-floor slab may sit within the 4 m band. Look down for it above normal tabletop height.
		constexpr double MinFloorSeparation = 220.0;
		const FVector Location = Target.GetActorLocation();
		if (Location.Z + 5.0 <= FeetZ + MinFloorSeparation) return false;

		FCollisionQueryParams Query(SCENE_QUERY_STAT(SenseFloor), true, &Player);
		Query.AddIgnoredActor(&Target);
		if (const AActor* Parent = Target.GetParentActor()) Query.AddIgnoredActor(Parent);
		FHitResult Hit;
		return World.LineTraceSingleByObjectType(Hit, Location + FVector(0.0, 0.0, 5.0),
			FVector(Location.X, Location.Y, FeetZ + MinFloorSeparation),
			FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Hit.ImpactNormal.Z >= 0.65;
	}
}

bool ULCOSenseComponent::StartSenseWave()
{
	UWorld* World = GetWorld();
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetOwner());
	if (!World || !Player) return false;

	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	ScanOrigin = Capsule->GetComponentLocation() - FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight());
	const UGameInstance* Instance = World->GetGameInstance();
	const ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	const ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	const ULCOPhotoSubsystem* Photos = ULCOPhotoSubsystem::Get(this);
	const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this);
	const double Now = World->GetTimeSeconds();
	const float Radius = SenseScanRadius;
	const double RadiusSquared = FMath::Square(static_cast<double>(Radius));
	const int32 PreviousTargetCount = PendingSenseTargets.Num();

	constexpr double ScanHeight = 400.0;
	constexpr double FloorPlacementTolerance = 4.0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor& Actor = **It;
		const FVector Location = Actor.GetActorLocation();
		const double Height = Location.Z - ScanOrigin.Z;
		const double DistanceSquared = FVector::DistSquared2D(Location, ScanOrigin);
		if (DistanceSquared > RadiusSquared || Height < -FloorPlacementTolerance || Height > ScanHeight) continue;

		const bool bItemTarget = IsSenseItemTarget(Actor, *Player, Notebook);
		TInlineComponentArray<ULCOCameraCapturePointComponent*> PhotoPoints;
		if (Story) Actor.GetComponents(PhotoPoints);
		PhotoPoints.RemoveAll([Story, Notebook, Photos, PhotoQuest](const ULCOCameraCapturePointComponent* Point)
		{
			return !Story->IsDeductionEvidence(Point->CaptureID) || !IsSensePhotoTarget(*Point, Notebook, Photos, PhotoQuest);
		});
		if ((!bItemTarget && PhotoPoints.IsEmpty()) || IsAboveSenseFloor(*World, Actor, *Player, ScanOrigin.Z)) continue;

		const double Arrival = Now + SenseScanDuration * FMath::Sqrt(DistanceSquared) / Radius;
		if (bItemTarget) PendingSenseTargets.Add({ &Actor, nullptr, Arrival, false });
		for (ULCOCameraCapturePointComponent* Point : PhotoPoints)
		{
			PendingSenseTargets.Add({ &Actor, Point, Arrival, true });
		}
	}

	if (PendingSenseTargets.Num() == PreviousTargetCount) return false;

	// Keep the next arrival at the end of the queue. A later cast can overlap an earlier wave.
	PendingSenseTargets.Sort([](const FSenseWaveTarget& A, const FSenseWaveTarget& B) { return A.RevealTime > B.RevealTime; });
	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.TimerExists(SenseRevealTimer))
	{
		Timers.SetTimer(SenseRevealTimer, this, &ThisClass::UpdateSenseWave, 0.05f, true);
	}
	UpdateSenseWave();
	return true;
}

void ULCOSenseComponent::UpdateSenseWave()
{
	UWorld* World = GetWorld();
	ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetOwner());
	if (!World || !Player)
	{
		ClearSenseHighlights();
		return;
	}

	const double Now = World->GetTimeSeconds();
	for (auto It = RevealedPrimitives.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Value() <= Now)
		{
			ULCOInteractComponent::RemoveSenseOutline(It.Key());
			It.RemoveCurrent();
		}
	}
	for (auto It = RevealedPhotoPoints.CreateIterator(); It; ++It)
	{
		const ULCOCameraCapturePointComponent* Point = It.Key().Get();
		if (!Point || !Point->CanCapture() || It.Value() <= Now) It.RemoveCurrent();
	}

	if (!PendingSenseTargets.IsEmpty() && PendingSenseTargets.Last().RevealTime <= Now)
	{
		const UGameInstance* Instance = World->GetGameInstance();
		const ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		const ULCOPhotoSubsystem* Photos = ULCOPhotoSubsystem::Get(this);
		const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this);
		const double ExpireTime = Now + SenseRevealDuration;
		do
		{
			const FSenseWaveTarget Target = PendingSenseTargets.Pop(EAllowShrinking::No);
			AActor* Actor = Target.Actor.Get();
			if (!Actor) continue;
			if (Target.bIsPhoto)
			{
				ULCOCameraCapturePointComponent* Point = Target.PhotoPoint.Get();
				if (!Point || !IsSensePhotoTarget(*Point, Notebook, Photos, PhotoQuest)) continue;
				if (Actor->IsHidden() || !AddSenseOutline(*Actor, ExpireTime))
				{
					RevealedPhotoPoints.Add(Point, ExpireTime);
				}
			}
			else if (IsSenseItemTarget(*Actor, *Player, Notebook))
			{
				AddSenseOutline(*Actor, ExpireTime);
			}
		} while (!PendingSenseTargets.IsEmpty() && PendingSenseTargets.Last().RevealTime <= Now);
	}

	if (PendingSenseTargets.IsEmpty() && RevealedPrimitives.IsEmpty() && RevealedPhotoPoints.IsEmpty())
	{
		World->GetTimerManager().ClearTimer(SenseRevealTimer);
	}
}

bool ULCOSenseComponent::AddSenseOutline(AActor& Actor, double ExpireTime)
{
	const ALCODrawerContainer* Drawer = Cast<ALCODrawerContainer>(&Actor);
	const TInlineComponentArray<UMeshComponent*> Meshes(&Actor);
	bool bHasVisibleMesh = false;
	for (UMeshComponent* Mesh : Meshes)
	{
		if (!Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame) continue;
		if (const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Mesh); StaticMesh && !StaticMesh->GetStaticMesh()) continue;
		if (const ULCOInteractComponent* Interact = Cast<ULCOInteractComponent>(Mesh);
			Interact && (Interact->IsHitboxOnly() || (Drawer && Drawer->IsContentsComponent(Interact))))
		{
			continue;
		}

		bHasVisibleMesh = true;
		const TWeakObjectPtr<UPrimitiveComponent> Primitive(Mesh);
		if (double* ExistingExpiry = RevealedPrimitives.Find(Primitive))
		{
			*ExistingExpiry = ExpireTime;
		}
		else
		{
			RevealedPrimitives.Add(Primitive, ExpireTime);
			ULCOInteractComponent::AddSenseOutline(Mesh);
		}
	}
	return bHasVisibleMesh;
}

void ULCOSenseComponent::ClearSenseHighlights()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SenseRevealTimer);
	}
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, double>& Entry : RevealedPrimitives)
	{
		ULCOInteractComponent::RemoveSenseOutline(Entry.Key);
	}
	PendingSenseTargets.Reset();
	RevealedPrimitives.Reset();
	RevealedPhotoPoints.Reset();
}

void ULCOSenseComponent::NotifySenseDenied()
{
	// CanUseSense가 false인 이유: 횟수 0 또는 스태미나 부족
	const bool bNoCharges = CurrentSenseCharges < 1;

	if (SenseDeniedSound)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastSenseDeniedSoundTime >= SenseDeniedSoundInterval)
		{
			LastSenseDeniedSoundTime = Now;
			UGameplayStatics::PlaySound2D(this, SenseDeniedSound);
		}
	}

	// 스태미나 부족일 때만 독백 (기존 큐 / 반복 쿨다운 그대로 사용). 횟수 0은 HUD 강조로 대신함
	if (!bNoCharges)
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, SenseNotReadyMonologueKey);
	}

	OnSenseDenied.Broadcast(bNoCharges);
}
