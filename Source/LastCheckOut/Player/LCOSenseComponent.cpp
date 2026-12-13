#include "Player/LCOSenseComponent.h"
#include "Core/LCOAudio.h"

#include "CameraCapture/LCOCameraCapturePointComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Game/LCOPropaneLeakEvent.h"
#include "Interaction/LCOContainer.h"
#include "Interaction/LCODrawerContainer.h"
#include "Interaction/LCOInspectSpot.h"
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
#include "Sound/SoundAttenuation.h"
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

	// 감지음 기본값 (대상마다 그 위치에서 3D로 재생)
	static ConstructorHelpers::FObjectFinder<USoundBase> SenseDetectSoundFinder(TEXT("/Game/Audio/SFX/Sense/SFX_Sense_Detect.SFX_Sense_Detect"));
	if (SenseDetectSoundFinder.Succeeded())
	{
		SenseDetectSound = SenseDetectSoundFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> SenseDetectAttenuationFinder(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (SenseDetectAttenuationFinder.Succeeded())
	{
		SenseDetectAttenuation = SenseDetectAttenuationFinder.Object;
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

	bSenseWaveAwaitingResult = true;
	bSenseWaveRevealedTarget = HasRevealedTargets();
	const bool bSuccess = StartSenseWave();

	UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense %s, charges %d/%d"),
		bSuccess ? TEXT("Targets found") : TEXT("No targets"), CurrentSenseCharges, MaxSenseCharges);

	OnSenseUsed.Broadcast(bSuccess);
	UpdateSenseWave();
}

namespace
{
	int32 GetSenseStencil(ELCOSenseOutlineKind Kind, float Opacity)
	{
		// M_PP_Outline decodes stencil values 64–191 as four groups of 32 opacity steps.
		return 64 + (static_cast<int32>(Kind) - 1) * 32 + FMath::RoundToInt(Opacity * 31.f);
	}

	ELCOSenseOutlineKind GetSenseItemKind(const ALCOPlayerCharacter& Player, const ULCONotebookSubsystem* Notebook, FName ItemID)
	{
		const UInventoryComponent* Inventory = Player.GetInventory();
		const FItemData* Item = Inventory && !ItemID.IsNone() ? Inventory->GetItemData(ItemID) : nullptr;
		if (!Item || !Inventory->CanAddItem(ItemID)) return ELCOSenseOutlineKind::None;

		static const FName FuseItemID(TEXT("Fuse"));
		if (ItemID == FuseItemID) return ELCOSenseOutlineKind::SpecialItem;

		if (Item->ItemType == EItemType::Evidence)
		{
			return Notebook && Notebook->HasEntry(ItemID) ? ELCOSenseOutlineKind::None : ELCOSenseOutlineKind::Evidence;
		}
		const bool bIsConsumable = Item->ItemType == EItemType::Consumable && !ItemID.ToString().StartsWith(TEXT("Chess_"));
		return bIsConsumable ? ELCOSenseOutlineKind::Consumable : ELCOSenseOutlineKind::SpecialItem;
	}

	ELCOSenseOutlineKind GetSenseActorKind(AActor& Actor, ALCOPlayerCharacter& Player, const ULCONotebookSubsystem* Notebook)
	{
		if (Actor.IsHidden()) return ELCOSenseOutlineKind::None;
		if (const ALCOInspectSpot* InspectSpot = Cast<ALCOInspectSpot>(&Actor))
		{
			return InspectSpot->CanRevealWithSense() ? ELCOSenseOutlineKind::InspectSpot : ELCOSenseOutlineKind::None;
		}
		if (const ALCOFieldItem* FieldItem = Cast<ALCOFieldItem>(&Actor))
		{
			return FieldItem->IsInteractionLocked_Implementation(nullptr, &Player) ? ELCOSenseOutlineKind::None
				: GetSenseItemKind(Player, Notebook, FieldItem->GetItemID());
		}
		ELCOSenseOutlineKind Kind = ELCOSenseOutlineKind::None;
		if (const ALCOContainer* Container = Cast<ALCOContainer>(&Actor))
		{
			for (const FLCOContainerItem& Item : Container->GetContainedItems())
			{
				if (Item.Quantity > 0) Kind = FMath::Max(Kind, GetSenseItemKind(Player, Notebook, Item.ItemID));
				if (Kind == ELCOSenseOutlineKind::Evidence) break;
			}
		}
		return Kind;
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

	bool IsSenseVolumeAvailable(const TWeakObjectPtr<UPrimitiveComponent>& Volume)
	{
		const UPrimitiveComponent* Component = Volume.Get();
		return Volume.IsExplicitlyNull() || (Component && Component->IsQueryCollisionEnabled());
	}

	bool IsAboveSenseFloor(const UWorld& World, const AActor& Target, const AActor& Player, double FeetZ, const FVector& Location)
	{
		// An upper-floor slab may sit within the 4 m band. Look down for it above normal tabletop height.
		constexpr double MinFloorSeparation = 220.0;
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

	const bool bOutdoor = UWorld::RemovePIEPrefix(World->GetMapName()) == TEXT("Test_OutdoorSetting");
	if (AActor* Target = PracticeTarget.Get())
	{
		const double Distance = FVector::Dist2D(ScanOrigin, Target->GetActorLocation());
		const double ArrivalDelay = SenseScanDuration * FMath::Min(Distance / Radius, 1.0);
		PendingSenseTargets.Add({ Target, nullptr, Now + ArrivalDelay, false });
	}
	const auto GetArrival = [&](const FVector& Location) -> TOptional<double>
	{
		const double Height = Location.Z - ScanOrigin.Z;
		const double DistanceSquared = bOutdoor
			? FVector::DistSquared(Location, ScanOrigin)
			: FVector::DistSquared2D(Location, ScanOrigin);
		if (DistanceSquared > RadiusSquared || (!bOutdoor && (Height < -4.0 || Height > 400.0)))
		{
			return {};
		}
		return Now + SenseScanDuration * FMath::Sqrt(DistanceSquared) / Radius;
	};

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor& Actor = **It;
		if (const ALCOPropaneLeakEvent* GasEvent = Cast<ALCOPropaneLeakEvent>(&Actor))
		{
			GasEvent->ForEachAvailableTool([&](AActor& Tool, ULCOInteractComponent& Volume)
			{
				const FVector Location = Volume.GetComponentLocation();
				const TOptional<double> Arrival = GetArrival(Location);
				if (Arrival.IsSet() && (bOutdoor || !IsAboveSenseFloor(*World, Tool, *Player, ScanOrigin.Z, Location)))
				{
					PendingSenseTargets.Add({ &Tool, nullptr, Arrival.GetValue(), false, &Volume });
				}
			});
			continue;
		}

		const FVector Location = Actor.GetActorLocation();
		const TOptional<double> Arrival = GetArrival(Location);
		if (!Arrival.IsSet()) continue;

		const bool bActorTarget = GetSenseActorKind(Actor, *Player, Notebook) != ELCOSenseOutlineKind::None;
		TInlineComponentArray<ULCOCameraCapturePointComponent*> PhotoPoints;
		if (Story) Actor.GetComponents(PhotoPoints);
		PhotoPoints.RemoveAll([Story, Notebook, Photos, PhotoQuest](const ULCOCameraCapturePointComponent* Point)
		{
			return !Story->IsDeductionEvidence(Point->CaptureID) || !IsSensePhotoTarget(*Point, Notebook, Photos, PhotoQuest);
		});
		if ((!bActorTarget && PhotoPoints.IsEmpty()) || (!bOutdoor && IsAboveSenseFloor(*World, Actor, *Player, ScanOrigin.Z, Location))) continue;

		if (bActorTarget && PracticeTarget.Get() != &Actor) PendingSenseTargets.Add({ &Actor, nullptr, Arrival.GetValue(), false });
		for (ULCOCameraCapturePointComponent* Point : PhotoPoints)
		{
			PendingSenseTargets.Add({ &Actor, Point, Arrival.GetValue(), true });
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
	return true;
}

bool ULCOSenseComponent::HasRevealedTargetsInHold() const
{
	const UWorld* World = GetWorld();
	if (!World) return false;
	const double Now = World->GetTimeSeconds();
	for (const auto& Reveal : RevealedPrimitives) if (Reveal.Key.IsValid() && Reveal.Value.HoldUntil > Now) return true;
	for (const auto& Reveal : RevealedPhotoPoints) if (Reveal.Key.IsValid() && Reveal.Value > Now) return true;
	return false;
}

float ULCOSenseComponent::GetRevealOpacity(double HoldUntil) const
{
	const UWorld* World = GetWorld();
	if (!World) return 0.f;
	const float FadeProgress = static_cast<float>((World->GetTimeSeconds() - HoldUntil) / GetRevealFadeDuration());
	return 1.f - FMath::SmoothStep(0.f, 1.f, FMath::Clamp(FadeProgress, 0.f, 1.f));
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
	// 외곽선 맥동: 사진 마커와 같은 주기로 숨쉬듯 밝기 변화
	const float PulseWave = 0.5f - 0.5f * FMath::Cos(2.f * PI * static_cast<float>(Now) / FMath::Max(SenseOutlinePulsePeriod, 0.1f));
	const float Pulse = FMath::Lerp(FMath::Clamp(SenseOutlinePulseMin, 0.f, 1.f), 1.f, PulseWave);
	UpdateOutlineWidthPulse(RevealedPrimitives.IsEmpty() ? 1.f : FMath::Lerp(1.f, FMath::Max(SenseOutlineWidthPulseMax, 1.f), PulseWave));
	for (auto It = RevealedPrimitives.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* Primitive = It.Key().Get();
		const AActor* Owner = Primitive ? Primitive->GetOwner() : nullptr;
		const float Opacity = GetRevealOpacity(It.Value().HoldUntil);
		if (!Primitive || Opacity <= 0.f || (Owner && Owner->IsHidden()) || !IsSenseVolumeAvailable(It.Value().RequiredVolume))
		{
			ULCOInteractComponent::RemoveSenseOutline(It.Key());
			It.RemoveCurrent();
		}
		else
		{
			const int32 Stencil = GetSenseStencil(It.Value().Kind, Opacity * Pulse);
			if (Primitive->CustomDepthStencilValue != Stencil) Primitive->SetCustomDepthStencilValue(Stencil);
		}
	}
	for (auto It = RevealedPhotoPoints.CreateIterator(); It; ++It)
	{
		const ULCOCameraCapturePointComponent* Point = It.Key().Get();
		if (!Point || !Point->CanCapture() || GetRevealOpacity(It.Value()) <= 0.f) It.RemoveCurrent();
	}

	if (!PendingSenseTargets.IsEmpty() && PendingSenseTargets.Last().RevealTime <= Now)
	{
		const UGameInstance* Instance = World->GetGameInstance();
		const ULCONotebookSubsystem* Notebook = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		const ULCOPhotoSubsystem* Photos = ULCOPhotoSubsystem::Get(this);
		const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this);
		const double HoldUntil = Now + SenseRevealDuration;
		do
		{
			const FSenseWaveTarget Target = PendingSenseTargets.Pop(EAllowShrinking::No);
			AActor* Actor = Target.Actor.Get();
			if (!Actor || !IsSenseVolumeAvailable(Target.RequiredVolume)) continue;
			if (UPrimitiveComponent* Volume = Target.RequiredVolume.Get())
			{
				if (!Actor->IsHidden() && AddSenseOutline(*Actor, HoldUntil, ELCOSenseOutlineKind::InspectSpot, Volume))
				{
					NotifySenseDetected(*Actor, ELCOSenseOutlineKind::InspectSpot, Volume);
				}
			}
			else if (Target.bIsPhoto)
			{
				ULCOCameraCapturePointComponent* Point = Target.PhotoPoint.Get();
				if (!Point || !IsSensePhotoTarget(*Point, Notebook, Photos, PhotoQuest)) continue;
				if (Actor->IsHidden() || !AddSenseOutline(*Actor, HoldUntil, ELCOSenseOutlineKind::Evidence))
				{
					RevealedPhotoPoints.Add(Point, HoldUntil);
				}
				NotifySenseDetected(*Actor, ELCOSenseOutlineKind::Evidence);
			}
			else
			{
				const ALCOFieldItem* PracticeItem = PracticeTarget.Get() == Actor ? Cast<ALCOFieldItem>(Actor) : nullptr;
				const ELCOSenseOutlineKind Kind = PracticeItem && !PracticeItem->IsHidden() && !PracticeItem->IsPickedUp()
					? GetSenseItemKind(*Player, Notebook, PracticeItem->GetItemID())
					: GetSenseActorKind(*Actor, *Player, Notebook);
				if (Kind == ELCOSenseOutlineKind::None) continue;
				if (const ALCOInspectSpot* InspectSpot = Cast<ALCOInspectSpot>(Actor))
				{
					for (AActor* HighlightActor : InspectSpot->GetSenseHighlightActors())
					{
						if (IsValid(HighlightActor) && !HighlightActor->IsHidden()) AddSenseOutline(*HighlightActor, HoldUntil, Kind);
					}
					NotifySenseDetected(*Actor, Kind);
				}
				else
				{
					const double TargetHoldUntil = PracticeTarget.Get() == Actor ? TNumericLimits<double>::Max() : HoldUntil;
					if (AddSenseOutline(*Actor, TargetHoldUntil, Kind)) NotifySenseDetected(*Actor, Kind);
				}
			}
		} while (!PendingSenseTargets.IsEmpty() && PendingSenseTargets.Last().RevealTime <= Now);
	}

	if (PendingSenseTargets.IsEmpty() && RevealedPrimitives.IsEmpty() && RevealedPhotoPoints.IsEmpty())
	{
		World->GetTimerManager().ClearTimer(SenseRevealTimer);
		UpdateOutlineWidthPulse(1.f);
	}
	if (bSenseWaveAwaitingResult)
	{
		bSenseWaveRevealedTarget |= HasRevealedTargets();
		if (PendingSenseTargets.IsEmpty())
		{
			bSenseWaveAwaitingResult = false;
			OnSenseWaveFinished.Broadcast(bSenseWaveRevealedTarget);
		}
	}
}

FLinearColor ULCOSenseComponent::GetSenseKindColor(ELCOSenseOutlineKind Kind)
{
	switch (Kind)
	{
	case ELCOSenseOutlineKind::Consumable:	return FLinearColor(0.28f, 0.91f, 0.42f);
	case ELCOSenseOutlineKind::SpecialItem:	return FLinearColor(0.72f, 0.42f, 0.98f);
	case ELCOSenseOutlineKind::InspectSpot:	return FLinearColor(0.24f, 0.62f, 1.f);
	default:								return FLinearColor(1.f, 0.23f, 0.27f);
	}
}

bool ULCOSenseComponent::HasActiveDetectPings() const
{
	const UWorld* World = GetWorld();
	if (!World || DetectPings.IsEmpty()) return false;
	return DetectPings.Last().StartTime + GetDetectPingDuration() > World->GetTimeSeconds();
}

void ULCOSenseComponent::NotifySenseDetected(const AActor& Actor, ELCOSenseOutlineKind Kind, const USceneComponent* AtComponent)
{
	UWorld* World = GetWorld();
	if (!World) return;

	FVector Location;
	if (AtComponent)
	{
		Location = AtComponent->Bounds.Origin;
	}
	else
	{
		FVector Extent;
		Actor.GetActorBounds(true, Location, Extent);
		if (Extent.IsNearlyZero()) Location = Actor.GetActorLocation();
	}

	const double Now = World->GetTimeSeconds();
	const double Duration = GetDetectPingDuration();
	DetectPings.RemoveAll([Now, Duration](const FSenseDetectPing& Ping) { return Ping.StartTime + Duration <= Now; });
	DetectPings.Add({ Location, Kind, Now });

	if (SenseDetectSound)
	{
		const float PitchMin = FMath::Min(SenseDetectPitchMin, SenseDetectPitchMax);
		const float PitchMax = FMath::Max(SenseDetectPitchMin, SenseDetectPitchMax);
		UGameplayStatics::PlaySoundAtLocation(this, SenseDetectSound, Location, FRotator::ZeroRotator,
			SenseDetectVolume, FMath::FRandRange(PitchMin, PitchMax), 0.f, SenseDetectAttenuation);
	}
}

bool ULCOSenseComponent::AddSenseOutline(AActor& Actor, double HoldUntil, ELCOSenseOutlineKind Kind, UPrimitiveComponent* RequiredVolume)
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
		if (FRevealedPrimitive* Existing = RevealedPrimitives.Find(Primitive))
		{
			Existing->Kind = FMath::Max(Existing->Kind, Kind);
			Existing->HoldUntil = HoldUntil;
			Existing->RequiredVolume = RequiredVolume;
			Mesh->SetCustomDepthStencilValue(GetSenseStencil(Existing->Kind, 1.f));
		}
		else
		{
			RevealedPrimitives.Add(Primitive, { HoldUntil, Kind, RequiredVolume });
			ULCOInteractComponent::AddSenseOutline(Mesh, GetSenseStencil(Kind, 1.f));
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
	for (const auto& Entry : RevealedPrimitives)
	{
		ULCOInteractComponent::RemoveSenseOutline(Entry.Key);
	}
	PendingSenseTargets.Reset();
	bSenseWaveAwaitingResult = false;
	bSenseWaveRevealedTarget = false;
	RevealedPrimitives.Reset();
	RevealedPhotoPoints.Reset();
	UpdateOutlineWidthPulse(1.f);
}

void ULCOSenseComponent::UpdateOutlineWidthPulse(float WidthScale)
{
	static const FName OutlineWidthParam(TEXT("OutlineWidth"));
	UWorld* World = GetWorld();
	if (!World) return;

	// 처음 한 번(또는 맵이 바뀌었을 때): 외곽선 블렌더블을 MID로 교체. 레벨 인스턴스 안의 볼륨도 포함
	if (OutlineMIDWorld.Get() != World || (OutlineMIDs.IsEmpty() && WidthScale != 1.f))
	{
		OutlineMIDs.Reset();
		OutlineBaseWidths.Reset();
		OutlineMIDWorld = World;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			for (FWeightedBlendable& Blendable : It->Settings.WeightedBlendables.Array)
			{
				UMaterialInterface* Material = Cast<UMaterialInterface>(Blendable.Object);
				const UMaterial* Base = Material ? Material->GetBaseMaterial() : nullptr;
				if (!Base || Base->GetFName() != FName(TEXT("M_PP_Outline"))) continue;

				UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Material);
				if (!MID)
				{
					MID = UMaterialInstanceDynamic::Create(Material, *It);
					Blendable.Object = MID;
				}
				float BaseWidth = 2.f;
				MID->GetScalarParameterValue(OutlineWidthParam, BaseWidth);
				OutlineMIDs.Add(MID);
				OutlineBaseWidths.Add(MID, BaseWidth);
			}
		}
	}

	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : OutlineMIDs)
	{
		if (UMaterialInstanceDynamic* MID = Weak.Get())
		{
			const float* BaseWidth = OutlineBaseWidths.Find(Weak);
			MID->SetScalarParameterValue(OutlineWidthParam, (BaseWidth ? *BaseWidth : 2.f) * WidthScale);
		}
	}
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
