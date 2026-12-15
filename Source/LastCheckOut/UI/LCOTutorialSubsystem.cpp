#include "UI/LCOTutorialSubsystem.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LCOWaypointMarker.h"
#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOPhone.h"
#include "Item/LCOFieldItem.h"
#include "Player/LCOSenseComponent.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LastCheckOut.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOPhoneOverlayWidget.h"
#include "UI/LCOLoadingSubsystem.h"
#include "Inventory/InventoryComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCONotebookUISubsystem.h"
#include "UI/LCONotebookWidget.h"

const FName ULCOTutorialSubsystem::CameraTutorialId(TEXT("Camera"));
const FName ULCOTutorialSubsystem::NotebookTutorialId(TEXT("Notebook"));
const FName ULCOTutorialSubsystem::FlashlightTutorialId(TEXT("Flashlight"));
const FName ULCOTutorialSubsystem::UVLightTutorialId(TEXT("UVLight"));
const FName ULCOTutorialSubsystem::PhoneSaveTutorialId(TEXT("PhoneSave"));
const FName ULCOTutorialSubsystem::CombineTutorialId(TEXT("Combine"));
const FName ULCOTutorialSubsystem::MoveTutorialId(TEXT("Move"));
const FName ULCOTutorialSubsystem::CrouchTutorialId(TEXT("Crouch"));

namespace
{
	// 다른 위젯(대화창 등)보다 위
	constexpr int32 TutorialCardZOrder = 900;
	const FName SenseTutorialId(TEXT("Sense"));
	const FName SensePracticePending(TEXT("TUT_SensePracticePending"));
	const FName TrySenseObjective(TEXT("OBJECTIVE_TUTORIAL_TRY_SENSE"));
	const FName TakePracticeItemObjective(TEXT("OBJECTIVE_TUTORIAL_TAKE_SENSE_ITEM"));
	const FName CheckNotebookObjective(TEXT("OBJECTIVE_TUTORIAL_CHECK_NOTEBOOK"));
	const FName CombineLeaveBlockLine(TEXT("TUT_BLOCK_CHECK_NOTEBOOK"));
	const FName CombineCloseBlockLine(TEXT("TUT_BLOCK_COMBINE_FIRST"));

	ALCOFieldItem* SpawnFallbackSensePracticeItem(const ALCOPhone& Phone, const APawn& Pawn)
	{
		UWorld* World = Pawn.GetWorld();
		UClass* ItemClass = LoadClass<ALCOFieldItem>(nullptr,
			TEXT("/Game/Data/Items/FieldItem/BP_FieldItem_CanCoffee.BP_FieldItem_CanCoffee_C"));
		if (!World || !ItemClass) return nullptr;

		FVector Location;
		if (const FVector* ItemOffset = Phone.GetSensePracticeItemOffset())
		{
			Location = Phone.GetActorTransform().TransformPosition(*ItemOffset);
		}
		else
		{
			const FVector PawnLocation = Pawn.GetActorLocation();
			const FVector PawnFeet = PawnLocation - FVector(0.f, 0.f, Pawn.GetSimpleCollisionHalfHeight());
			const FVector PhoneLocation = Phone.GetActorLocation();
			const FVector ToPlayer = PawnLocation - PhoneLocation;
			const double HorizontalDistance = ToPlayer.Size2D();
			const bool bPlayerNearDesk = HorizontalDistance <= 220.0 && FMath::Abs(ToPlayer.Z) < 150.0;
			const FVector DeskSide = HorizontalDistance > UE_SMALL_NUMBER ? ToPlayer.GetSafeNormal2D() : -Pawn.GetActorForwardVector();
			Location = PhoneLocation + DeskSide * FMath::Min(HorizontalDistance * 0.75, 115.0);
			Location.Z = bPlayerNearDesk ? PawnFeet.Z : PhoneLocation.Z - 60.f;
			FHitResult Floor;
			const FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(SensePracticePlacement), false, &Pawn);
			if (World->LineTraceSingleByObjectType(Floor, Location + FVector(0.f, 0.f, 40.f),
				Location - FVector(0.f, 0.f, bPlayerNearDesk ? 80.f : 120.f), FCollisionObjectQueryParams(ECC_WorldStatic), FloorQuery)
				&& Floor.ImpactNormal.Z > 0.65f)
			{
				Location.Z = Floor.ImpactPoint.Z;
			}
			else if (bPlayerNearDesk)
			{
				Location = PawnFeet - 30.f * DeskSide;
			}
			else
			{
				return nullptr;
			}
			Location.Z += 8.f;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<ALCOFieldItem>(ItemClass, Location, FRotator::ZeroRotator, SpawnParams);
	}
}

void ULCOTutorialSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ULCONotebookSubsystem* Notebook = Collection.InitializeDependency<ULCONotebookSubsystem>();
	Collection.InitializeDependency<ULCOStorySubsystem>();
	ULCOLoadingSubsystem* Loading = Collection.InitializeDependency<ULCOLoadingSubsystem>();

	if (Notebook)
	{
		Notebook->OnNotebookEntryAdded.AddUniqueDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}
	if (Loading) Loading->OnLoadingFinished.AddUniqueDynamic(this, &ThisClass::HandleLoadingFinished);
	FWorldDelegates::OnWorldTickStart.AddUObject(this, &ThisClass::HandleWorldTickStart);
	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
}

void ULCOTutorialSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldTickStart.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	CleanupSensePractice(true, false);
	if (UInventoryComponent* Inventory = BoundInventory.Get())
		Inventory->OnItemAdded.RemoveDynamic(this, &ThisClass::HandleInventoryItemAdded);
	if (ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
		Notebook->OnNotebookEntryAdded.RemoveDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	if (ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>())
		Loading->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	CloseCard(true);
	PendingTutorials.Empty();
	Super::Deinitialize();
}

FName ULCOTutorialSubsystem::MakeShownFlag(FName TutorialId)
{
	return FName(*FString::Printf(TEXT("TUT_SHOWN_%s"), *TutorialId.ToString()));
}

bool ULCOTutorialSubsystem::HasShownTutorial(FName TutorialId) const
{
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(MakeShownFlag(TutorialId));
}

void ULCOTutorialSubsystem::RequestTutorial(FName TutorialId)
{
	if (TutorialId.IsNone() || HasShownTutorial(TutorialId) || PendingTutorials.Contains(TutorialId)) return;

	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] RequestTutorial: %s"), *TutorialId.ToString());
	PendingTutorials.Add(TutorialId);
	EnsureTicker();
}

void ULCOTutorialSubsystem::StartSensePractice(ALCOPhone* Phone, APawn* Pawn)
{
	if (!IsValid(Phone) || !IsValid(Pawn) || PracticePhone.IsValid() || HasShownTutorial(SenseTutorialId)) return;

	PracticePhone = Phone;
	PracticeWorld = Phone->GetWorld();
	PracticePawn = Pawn;
	if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		Story->SetStateFlag(SensePracticePending);
	RequestTutorial(SenseTutorialId);
}

// 본관 맵 (Test_Hotel1 = 최적화본으로 교체 중)
static bool IsMainHotelMap(const UWorld* World)
{
	const FString MapName = World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString();
	return MapName == TEXT("Test_Hotel") || MapName == TEXT("Test_Hotel1");
}

bool ULCOTutorialSubsystem::IsSensePracticeActive(const UWorld* World) const
{
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	return World && World->GetGameInstance() == GetGameInstance() && Story && Story->HasStateFlag(SensePracticePending)
		&& (PracticeWorld.Get() == World || IsMainHotelMap(World));
}

FName ULCOTutorialSubsystem::GetSensePracticeBlockerLine(const UWorld* World) const
{
	if (!IsSensePracticeActive(World))
	{
		return NAME_None;
	}

	return PracticeWorld.Get() == World && bPracticeSenseUsed
		? FName(TEXT("HOTEL_BLOCK_SENSE_PICKUP"))
		: FName(TEXT("HOTEL_BLOCK_SENSE_TRY"));
}

void ULCOTutorialSubsystem::ResumeSensePractice()
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	if (PracticePhone.IsValid() || !World || !IsMainHotelMap(World)
		|| !Story || !Story->HasStateFlag(SensePracticePending)) return;

	for (TActorIterator<ALCOPhone> It(World); It; ++It)
	{
		if (!It->SupportsWorkSeniorCalls()) continue;
		PracticePhone = *It;
		PracticeWorld = World;
		PracticePawn = Pawn;
		if (HasShownTutorial(SenseTutorialId)) SpawnSensePracticeItem(PC);
		else RequestTutorial(SenseTutorialId);
		break;
	}
}

void ULCOTutorialSubsystem::SpawnSensePracticeItem(APlayerController* PC)
{
	ALCOPhone* Phone = PracticePhone.Get();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	if (!Phone || !World || Phone->GetWorld() != World || PracticeItem.IsValid()) return;

	ULCOSenseComponent* Sense = Pawn->FindComponentByClass<ULCOSenseComponent>();
	if (!Sense) return;

	ALCOFieldItem* Item = nullptr;
	for (TActorIterator<ALCOFieldItem> It(World); It; ++It)
	{
		if (!It->IsSensePracticeItem()) continue;
		if (It->IsPickedUp())
		{
			if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
				Story->ClearStateFlag(SensePracticePending);
			return;
		}
		Item = *It;
		break;
	}

	if (!Item) Item = SpawnFallbackSensePracticeItem(*Phone, *Pawn);

	ULCOInteractComponent* Interaction = Item ? Item->FindComponentByClass<ULCOInteractComponent>() : nullptr;
	if (!Interaction)
	{
		if (Item && !Item->IsSensePracticeItem()) Item->Destroy();
		return;
	}

	PracticePawn = Pawn;
	PracticeSense = Sense;
	PracticeItem = Item;
	if (Item->IsSensePracticeItem()) Item->SetSensePracticeState(true, false);
	else Interaction->SetInteractionEnabled(false);
	Sense->SetPracticeTarget(Item);
	Sense->OnSenseUsed.AddUniqueDynamic(this, &ThisClass::HandlePracticeSenseUsed);
	Item->OnPickedUpDelegate.AddUniqueDynamic(this, &ThisClass::HandlePracticeItemPickedUp);
	UpdateSensePracticeObjective(TrySenseObjective);
}

void ULCOTutorialSubsystem::HandlePracticeSenseUsed(bool bSuccess)
{
	ALCOFieldItem* Item = PracticeItem.Get();
	if (!bSuccess || !Item || bPracticeSenseUsed) return;

	bPracticeSenseUsed = true;
	if (Item->IsSensePracticeItem()) Item->SetSensePracticeState(true, true);
	else if (ULCOInteractComponent* Interaction = Item->FindComponentByClass<ULCOInteractComponent>())
		Interaction->SetInteractionEnabled(true);

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	ALCOWaypointMarker* Marker = Item->GetWorld()->SpawnActor<ALCOWaypointMarker>(
		Item->GetActorLocation(), FRotator::ZeroRotator, SpawnParams);
	if (Marker)
	{
		const ALCOPhone* Phone = PracticePhone.Get();
		const FVector MarkerOffset = Phone ? Phone->GetSensePracticeMarkerOffset() : FVector(0.f, 0.f, 38.f);
		Marker->SetTemporaryTarget(Item, MarkerOffset);
	}
	PracticeMarker = Marker;
	UpdateSensePracticeObjective(TakePracticeItemObjective, Marker);
}

void ULCOTutorialSubsystem::HandlePracticeItemPickedUp(ALCOFieldItem* Item, AActor* Interactor, FName ItemID, int32 Quantity)
{
	if (Item != PracticeItem.Get() || Interactor != PracticePawn.Get()) return;
	if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		Story->ClearStateFlag(SensePracticePending);
	CleanupSensePractice(false);
}

void ULCOTutorialSubsystem::UpdateSensePracticeObjective(FName ObjectiveKey, ALCOWaypointMarker* Marker)
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (ULCOObjectiveGuideSubsystem* Guide = ULocalPlayer::GetSubsystem<ULCOObjectiveGuideSubsystem>(PC ? PC->GetLocalPlayer() : nullptr))
		Guide->SetTutorialObjective(ObjectiveKey, Marker);
}

void ULCOTutorialSubsystem::CleanupSensePractice(bool bDestroyItem, bool bClearObjective)
{
	if (ULCOSenseComponent* Sense = PracticeSense.Get())
	{
		Sense->OnSenseUsed.RemoveDynamic(this, &ThisClass::HandlePracticeSenseUsed);
		Sense->SetPracticeTarget(nullptr);
	}
	if (ALCOFieldItem* Item = PracticeItem.Get())
	{
		Item->OnPickedUpDelegate.RemoveDynamic(this, &ThisClass::HandlePracticeItemPickedUp);
		if (bDestroyItem)
		{
			if (Item->IsSensePracticeItem()) Item->SetSensePracticeState(false, false);
			else Item->Destroy();
		}
	}
	if (ALCOWaypointMarker* Marker = PracticeMarker.Get()) Marker->Destroy();
	PracticeItem.Reset();
	PracticeMarker.Reset();
	PracticeSense.Reset();
	PracticePawn.Reset();
	PracticePhone.Reset();
	PracticeWorld.Reset();
	bPracticeSenseUsed = false;
	if (bClearObjective) UpdateSensePracticeObjective(NAME_None);
}

void ULCOTutorialSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (PracticeWorld.Get() == World)
	{
		PendingTutorials.Remove(SenseTutorialId);
		CleanupSensePractice(false, false);
	}
	if (bCombinePracticeActive && CombineWorld.Get() == World)
	{
		EndCombinePractice(false);
	}
}

void ULCOTutorialSubsystem::HandleNotebookEntryAdded(const FLCONotebookEntry& Entry)
{
	if (!NotebookTutorialTriggerEntry.IsNone() && Entry.EntryID == NotebookTutorialTriggerEntry)
		RequestTutorial(NotebookTutorialId);
}

void ULCOTutorialSubsystem::HandleInventoryItemAdded(FName ItemID, int32 /*Quantity*/)
{
	if (!NotebookTutorialTriggerEntry.IsNone() && ItemID == NotebookTutorialTriggerEntry)
		RequestTutorial(NotebookTutorialId);
	CheckLightTutorials();
}

void ULCOTutorialSubsystem::HandleWorldTickStart(UWorld* World, ELevelTick /*TickType*/, float /*DeltaTime*/)
{
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance()) return;
	BindInventory(World);
	ConfinePracticePawn(World);
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (PC && PC->GetWorld() == World && !HasShownTutorial(PhoneSaveTutorialId)
		&& !PendingTutorials.Contains(PhoneSaveTutorialId) && IsNearReportPhone(PC))
	{
		RequestTutorial(PhoneSaveTutorialId);
	}
}

void ULCOTutorialSubsystem::ConfinePracticePawn(UWorld* World)
{
	// 단서 조합 연습: E02 촬영 지점 둘레 (수첩이 열려 있으면 일시정지라 상관없음)
	if (bCombinePracticeActive && CombineWorld.Get() == World)
	{
		APawn* Pawn = CombinePawn.Get();
		if (Pawn && Pawn->GetWorld() == World && ConfineToCircle(Pawn, CombineCenter, CombineRadius))
		{
			ShowPracticeLine(Pawn, CombineLeaveBlockLine, true);
		}
	}

	if (!IsSensePracticeActive(World)) return;
	const ALCOPhone* Phone = PracticePhone.Get();
	APawn* Pawn = PracticePawn.Get();
	if (!Phone || !Pawn || Pawn->GetWorld() != World || Phone->GetWorld() != World) return;

	// 반지름 = 직감 최대 범위 - 1m (수평 거리만 봄)
	const ULCOSenseComponent* Sense = Pawn->FindComponentByClass<ULCOSenseComponent>();
	const double Radius = FMath::Max(100.0, static_cast<double>(Sense ? Sense->GetScanRadius() : 1440.f) - 100.0);
	if (ConfineToCircle(Pawn, Phone->GetActorLocation(), Radius))
	{
		// 막는 대사 (기존 직감 연습 대사)
		ShowPracticeLine(Pawn, GetSensePracticeBlockerLine(World), true);
	}

	CheckCrouchTutorialVolume(World, Pawn);
}

void ULCOTutorialSubsystem::CheckCrouchTutorialVolume(UWorld* World, APawn* Pawn)
{
	// 능력을 쓴 뒤 ~ 아이템을 줍기 전, 한 번만
	if (!bPracticeSenseUsed || !PracticeItem.IsValid() || HasShownTutorial(CrouchTutorialId)
		|| PendingTutorials.Contains(CrouchTutorialId) || ActiveTutorialId == CrouchTutorialId) return;

	if (CrouchVolumesWorld.Get() != World)
	{
		CrouchVolumesWorld = World;
		CrouchVolumes.Reset();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(TEXT("TutorialCrouch"))) CrouchVolumes.Add(*It);
		}
	}
	// 캡슐 중심이 아니라 몸 전체(캡슐 범위)가 볼륨에 닿으면 (서 있으면 중심이 볼륨 위로 나가서 앉아야만 뜨던 문제)
	const FBox PawnBox = Pawn->GetComponentsBoundingBox(false);
	for (const TWeakObjectPtr<AActor>& Weak : CrouchVolumes)
	{
		const AActor* Volume = Weak.Get();
		if (!Volume) continue;
		// 충돌 모양(상자)만으로 범위 계산 (에디터 아이콘 등 제외)
		const FBox Box = Volume->GetComponentsBoundingBox(false);
		if (Box.IsValid && PawnBox.IsValid && Box.Intersect(PawnBox))
		{
			RequestTutorial(CrouchTutorialId);
			return;
		}
	}
}

bool ULCOTutorialSubsystem::ConfineToCircle(APawn* Pawn, const FVector& Center, double Radius)
{
	if (!Pawn) return false;
	FVector Location = Pawn->GetActorLocation();
	const FVector2D Offset(Location.X - Center.X, Location.Y - Center.Y);
	const double Distance = Offset.Size();
	if (Distance <= Radius || Distance < KINDA_SMALL_NUMBER) return false;

	// 원 가장자리로 되돌리고 바깥 방향 속도만 지움 (벽에 미끄러지듯 둘레를 따라 걸을 수 있음)
	const FVector2D Dir = Offset / Distance;
	Location.X = Center.X + Dir.X * Radius;
	Location.Y = Center.Y + Dir.Y * Radius;
	Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::None);

	const FVector Outward(Dir.X, Dir.Y, 0.0);
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			const double OutSpeed = FVector::DotProduct(Movement->Velocity, Outward);
			if (OutSpeed > 0.0) Movement->Velocity -= Outward * OutSpeed;
		}
	}
	return true;
}

void ULCOTutorialSubsystem::ShowPracticeLine(APawn* Pawn, FName LineKey, bool bThrottle)
{
	if (!Pawn || LineKey.IsNone()) return;
	// 일시정지 중(수첩)에도 연타 방지가 되도록 실제 시간 기준
	const double Now = FPlatformTime::Seconds();
	if (bThrottle && Now - LastConfineLineTime < 3.0) return;
	LastConfineLineTime = Now;

	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!Localization) return;
	FText Line = Localization->GetDialogueText(LineKey);
	if (Line.IsEmpty() || Line.ToString().Equals(LineKey.ToString())) Line = Localization->GetUIText(LineKey);
	ULCOMonologueSubsystem::ShowMonologueImmediate(Pawn, Line);
}

void ULCOTutorialSubsystem::StartCombinePractice(APawn* Pawn, const FVector& Center, float Radius, FName EntryA, FName EntryB, FName ResultEntry, FSimpleDelegate OnFinished)
{
	if (!Pawn || ResultEntry.IsNone()) return;
	bCombinePracticeActive = true;
	bCombineCardShown = false;
	CombinePawn = Pawn;
	CombineWorld = Pawn->GetWorld();
	CombineCenter = Center;
	CombineRadius = FMath::Max(100.0, static_cast<double>(Radius));
	CombineEntryA = EntryA;
	CombineEntryB = EntryB;
	CombineResult = ResultEntry;
	OnCombinePracticeFinished = MoveTemp(OnFinished);
	UpdateSensePracticeObjective(CheckNotebookObjective);

	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] Combine practice start: %s + %s -> %s (Radius %.0f)"),
		*EntryA.ToString(), *EntryB.ToString(), *ResultEntry.ToString(), CombineRadius);
}

bool ULCOTutorialSubsystem::HasCombinePracticeResult() const
{
	const ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>();
	return Notebook && Notebook->HasEntry(CombineResult);
}

bool ULCOTutorialSubsystem::IsCombinePracticeEntry(FName EntryID) const
{
	return bCombinePracticeActive && !EntryID.IsNone() && (EntryID == CombineEntryA || EntryID == CombineEntryB)
		&& !HasCombinePracticeResult();
}

bool ULCOTutorialSubsystem::BlockNotebookCloseWithHint(const UObject* WorldContextObject)
{
	if (!bCombinePracticeActive || HasCombinePracticeResult()) return false;
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (CombineWorld.Get() != World) return false;
	ShowPracticeLine(CombinePawn.Get(), CombineCloseBlockLine, false);
	return true;
}

void ULCOTutorialSubsystem::NotifyNotebookOpened(APlayerController* PC)
{
	if (!bCombinePracticeActive || bCombineCardShown || !PC || PC->GetWorld() != CombineWorld.Get() || ActiveCard) return;
	bCombineCardShown = true;
	bCombineCardPending = true;
	CombineCardShowTime = FPlatformTime::Seconds() + 0.35;
	CombineCardPC = PC;
	EnsureTicker();
}

void ULCOTutorialSubsystem::NotifyNotebookClosed()
{
	if (bCombinePracticeActive && HasCombinePracticeResult())
	{
		EndCombinePractice(true);
	}
}

void ULCOTutorialSubsystem::EndCombinePractice(bool bNotify)
{
	if (!bCombinePracticeActive) return;
	bCombinePracticeActive = false;
	bCombineCardShown = false;
	bCombineCardPending = false;
	CombinePawn.Reset();
	CombineWorld.Reset();
	UpdateSensePracticeObjective(NAME_None);
	FSimpleDelegate Finished = MoveTemp(OnCombinePracticeFinished);
	OnCombinePracticeFinished.Unbind();
	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] Combine practice end (Notify = %s)"), bNotify ? TEXT("true") : TEXT("false"));
	if (bNotify) Finished.ExecuteIfBound();
}

void ULCOTutorialSubsystem::BindInventory(UWorld* World)
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	APawn* Pawn = PC && PC->GetWorld() == World ? PC->GetPawn() : nullptr;
	UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (Inventory == BoundInventory.Get()) return;
	if (UInventoryComponent* Previous = BoundInventory.Get())
		Previous->OnItemAdded.RemoveDynamic(this, &ThisClass::HandleInventoryItemAdded);
	BoundInventory = Inventory;
	if (PracticeItem.IsValid() && Pawn && PracticeWorld.Get() == World && PracticePawn.Get() != Pawn)
	{
		CleanupSensePractice(true);
	}
	if (Inventory)
	{
		Inventory->OnItemAdded.AddUniqueDynamic(this, &ThisClass::HandleInventoryItemAdded);
		const ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>();
		if (!Loading || !Loading->IsLoading())
		{
			CheckNotebookTutorial();
			CheckLightTutorials();
			ResumeSensePractice();
		}
	}
}

void ULCOTutorialSubsystem::HandleLoadingFinished(bool bSuccess)
{
	if (!bSuccess) return;
	BindInventory(GetWorld());
	CheckNotebookTutorial();
	CheckLightTutorials();
	ResumeSensePractice();
}

void ULCOTutorialSubsystem::CheckNotebookTutorial()
{
	if (NotebookTutorialTriggerEntry.IsNone() || HasShownTutorial(NotebookTutorialId)) return;
	const ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>();
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	if ((Notebook && Notebook->HasEntry(NotebookTutorialTriggerEntry))
		|| (Inventory && Inventory->HasItem(NotebookTutorialTriggerEntry)))
	{
		RequestTutorial(NotebookTutorialId);
	}
}

void ULCOTutorialSubsystem::CheckLightTutorials()
{
	const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const ULCOQuickSlotComponent* QuickSlot = Pawn ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr;
	if (!QuickSlot) return;

	if (QuickSlot->HasFlashlight()) RequestTutorial(FlashlightTutorialId);
	if (QuickSlot->HasUVLight()) RequestTutorial(UVLightTutorialId);
}

bool ULCOTutorialSubsystem::IsNearReportPhone(APlayerController* PC) const
{
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const ULCOObjectiveGuideSubsystem* Guide = ULocalPlayer::GetSubsystem<ULCOObjectiveGuideSubsystem>(PC ? PC->GetLocalPlayer() : nullptr);
	static const FName ReportCompanyObjective(TEXT("OBJECTIVE_C1_REPORT_COMPANY"));
	if (!Pawn || !Guide || Guide->GetCurrentObjectiveKeys().FindRef(ELCOObjectiveTrack::Main) != ReportCompanyObjective)
		return false;

	const ULCOPlayerInteractionComponent* Interaction = Pawn->FindComponentByClass<ULCOPlayerInteractionComponent>();
	const ULCOInteractComponent* Focus = Interaction ? Interaction->GetFocusedComponent() : nullptr;
	const AActor* FocusTarget = Focus ? Focus->GetInteractionTarget() : nullptr;
	constexpr float TutorialDistance = 180.f;
	for (TActorIterator<ALCOPhone> It(Pawn->GetWorld()); It; ++It)
	{
		if (!It->IsMenuOpen() && !It->IsInCall() && It->SupportsWorkSeniorCalls()
			&& (FocusTarget == *It || FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation()) <= FMath::Square(TutorialDistance)))
		{
			return true;
		}
	}
	return false;
}

void ULCOTutorialSubsystem::EnsureTicker()
{
	if (TickerHandle.IsValid()) return;
	// 코어 티커: 게임 일시정지·레벨 이동과 상관없이 매 프레임 확인
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Tick));
}

APlayerController* ULCOTutorialSubsystem::GetReadyPlayerController() const
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PC || !PC->GetPawn() || !PC->IsLocalController()) return nullptr;

	UWorld* World = PC->GetWorld();
	if (!World || !World->IsGameWorld() || UGameplayStatics::IsGamePaused(World)) return nullptr;

	// 수첩·인벤토리·메뉴 등 마우스 커서를 쓰는 UI가 열려 있으면 대기
	if (PC->bShowMouseCursor) return nullptr;
	if (const ALCOPlayerController* LCOController = Cast<ALCOPlayerController>(PC);
		LCOController && (LCOController->IsActionRestricted() || LCOController->IsInPuzzleView())) return nullptr;
	if (const ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>();
		Loading && (Loading->IsLoading() || Loading->IsLoadingScreenVisible())) return nullptr;

	// 대화 중이면 대화가 끝난 뒤에
	if (const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
	{
		if (const ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			if (Dialogue->IsDialogueActive()) return nullptr;
		}
	}
	return PC;
}

bool ULCOTutorialSubsystem::Tick(float DeltaTime)
{
	if (ActiveCard)
	{
		// 카드 위젯이 레벨 이동 등으로 사라졌으면 상태만 정리
		if (!ActivePlayerController.IsValid() || !ActiveCard->IsInViewport())
		{
			CloseCard(true);
		}
		else if (bCloseRequested)
		{
			CloseCard();
		}
		return true;
	}

	// 단서 조합 카드 (수첩 위)
	if (bCombineCardPending)
	{
		if (FPlatformTime::Seconds() < CombineCardShowTime) return true;
		bCombineCardPending = false;
		APlayerController* PC = CombineCardPC.Get();
		ULCONotebookUISubsystem* NotebookUI = PC ? ULocalPlayer::GetSubsystem<ULCONotebookUISubsystem>(PC->GetLocalPlayer()) : nullptr;
		const ULCONotebookWidget* Notebook = NotebookUI ? NotebookUI->GetNotebookWidget() : nullptr;
		if (bCombinePracticeActive && Notebook && Notebook->IsNotebookOpen())
		{
			ShowCard(PC, CombineTutorialId);
			return true;
		}
		bCombineCardShown = false;	// 그사이 닫혔으면 다음에 열 때 다시
	}

	// 이미 본 튜토리얼은 대기열에서 제거
	PendingTutorials.RemoveAll([this](FName Id) { return HasShownTutorial(Id); });
	if (PendingTutorials.Num() == 0)
	{
		TickerHandle.Reset();
		return false;	// 티커 해제
	}

	if (APlayerController* PC = GetReadyPlayerController())
	{
		const FName Id = PendingTutorials[0];
		PendingTutorials.RemoveAt(0);
		if (Id == FlashlightTutorialId || Id == UVLightTutorialId)
		{
			const ULCOQuickSlotComponent* QuickSlot = PC->GetPawn()->FindComponentByClass<ULCOQuickSlotComponent>();
			if (!QuickSlot || !(Id == FlashlightTutorialId ? QuickSlot->HasFlashlight() : QuickSlot->HasUVLight()))
			{
				return true;
			}
		}
		if (Id == PhoneSaveTutorialId && !IsNearReportPhone(PC)) return true;
		if (Id == SenseTutorialId)
		{
			if (!PracticePhone.IsValid() || PracticePhone->GetWorld() != PC->GetWorld()) return true;
			SpawnSensePracticeItem(PC);
		}
		ShowCard(PC, Id);
	}
	return true;
}

void ULCOTutorialSubsystem::ShowCard(APlayerController* PC, FName TutorialId)
{
	ULCOPhoneOverlayWidget* Card = CreateWidget<ULCOPhoneOverlayWidget>(PC);
	if (!Card) return;

	Card->ConfigureTutorial(TutorialId, false);
	// 상호작용(F)으로 증거를 줍다가 뜬 경우: F를 한 번 뗀 뒤부터 홀드 인정
	const FKey InteractKey = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Interact"), EKeys::F);
	const bool bFHeld = (InteractKey != EKeys::LeftMouseButton && PC->IsInputKeyDown(InteractKey))
		|| PC->IsInputKeyDown(ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("Interact")));
	Card->BeginStandaloneHold(HoldToCloseSeconds, bFHeld, FSimpleDelegate::CreateUObject(this, &ThisClass::HandleCardHoldComplete),
		TutorialId == PhoneSaveTutorialId);
	Card->AddToViewport(TutorialCardZOrder);

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Card->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(InputMode);
	PC->FlushPressedKeys();
	PC->SetShowMouseCursor(false);

	bPausedByCard = !UGameplayStatics::IsGamePaused(PC);
	if (bPausedByCard) UGameplayStatics::SetGamePaused(PC, true);

	ActiveCard = Card;
	ActiveTutorialId = TutorialId;
	ActivePlayerController = PC;
	bCloseRequested = false;

	// 본 것으로 기록 (세이브 대상)
	if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		Story->SetStateFlag(MakeShownFlag(TutorialId));
	}
	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] ShowCard: %s"), *TutorialId.ToString());
}

void ULCOTutorialSubsystem::HandleCardHoldComplete()
{
	// 위젯 틱 안에서 불리므로 실제 닫기는 다음 티커에서
	bCloseRequested = true;
}

void ULCOTutorialSubsystem::CloseCard(bool bImmediate)
{
	if (ActiveCard && !bImmediate && ActiveCard->IsInViewport() && !ActiveCard->IsTutorialFadeOutFinished())
	{
		bCloseRequested = true;
		ActiveCard->BeginTutorialFadeOut();
		if (!ActiveCard->IsTutorialFadeOutFinished()) return;
	}
	if (ActiveCard)
	{
		ActiveCard->RemoveFromParent();
		ActiveCard = nullptr;
	}

	if (APlayerController* PC = ActivePlayerController.Get())
	{
		if (bPausedByCard) UGameplayStatics::SetGamePaused(PC, false);
		// 수첩 위에 뜬 카드(단서 조합): 닫으면 수첩 조작으로 돌아감
		ULCONotebookUISubsystem* NotebookUI = ULocalPlayer::GetSubsystem<ULCONotebookUISubsystem>(PC->GetLocalPlayer());
		ULCONotebookWidget* Notebook = NotebookUI ? NotebookUI->GetNotebookWidget() : nullptr;
		if (Notebook && Notebook->IsNotebookOpen())
		{
			Notebook->RestoreInputAfterOverlay();
		}
		else
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
		PC->FlushPressedKeys();
	}

	// The hold used to dismiss the practice card can cross the return to game input.
	if (!bImmediate && ActiveTutorialId == SenseTutorialId)
	{
		if (ALCOPhone* Phone = PracticePhone.Get()) Phone->BlockInteractionAfterCall();
	}
	ActiveTutorialId = NAME_None;
	ActivePlayerController.Reset();
	bPausedByCard = false;
	bCloseRequested = false;
}
