#include "UI/LCOObjectiveGuideSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LCOWaypointMarker.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Inventory/InventoryComponent.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOLocationCaptionWidget.h"
#include "UI/LCOObjectiveGuideWidget.h"

namespace
{
	constexpr double CaptionCheckInterval = 0.25;
}

void ULCOObjectiveGuideSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr)
	{
		if (ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->OnStateFlagChanged.AddUniqueDynamic(this, &ThisClass::HandleStateFlagChanged);
		}
		if (ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			Loading->OnLoadingFinished.AddUniqueDynamic(this, &ThisClass::HandleLoadingFinished);
		}
		if (ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
		}
		if (ULCOGameSettingsSubsystem* GameSettings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			GameSettings->OnKeyMappingChanged.AddUniqueDynamic(this, &ThisClass::HandleKeyMappingChanged);
		}
	}

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
		{
			TryStartForWorld(PlayerController->GetWorld());
		}
	}
}

void ULCOObjectiveGuideSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	if (UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr)
	{
		if (ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->OnStateFlagChanged.RemoveDynamic(this, &ThisClass::HandleStateFlagChanged);
		}
		if (ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			Loading->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
		}
		if (ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		}
		if (ULCOGameSettingsSubsystem* GameSettings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			GameSettings->OnKeyMappingChanged.RemoveDynamic(this, &ThisClass::HandleKeyMappingChanged);
		}
	}

	CleanupGuide();
	Super::Deinitialize();
}

void ULCOObjectiveGuideSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	if (NewPlayerController)
	{
		TryStartForWorld(NewPlayerController->GetWorld());
	}
}

void ULCOObjectiveGuideSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	// 맵이 바뀌면 전부 사라짐
	if (ActiveWorld.Get() == World || (GuideWidget && GuideWidget->GetWorld() == World))
	{
		CleanupGuide();
	}
}

void ULCOObjectiveGuideSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	TryStartForWorld(LoadedWorld);
}

void ULCOObjectiveGuideSubsystem::TryStartForWorld(UWorld* World)
{
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	// 같은 맵에서 이미 처리 중이거나 끝났으면 무시 (PostLoadMap / PlayerControllerChanged가 둘 다 올 수 있음)
	if (ActiveWorld.Get() == World && (GuideWidget || bWaitingForFlag || bWaitingForLoading || bWaitingForPawn || bCompletedForWorld))
	{
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || !LocalPlayer->GetPlayerController(World))
	{
		return;
	}

	CleanupGuide();

	ALCOWaypointMarker* FoundMarker = nullptr;
	for (TActorIterator<ALCOWaypointMarker> It(World); It; ++It)
	{
		FoundMarker = *It;
		break;
	}

	if (!FoundMarker)
	{
		return;
	}

	ActiveWorld = World;
	ActiveMarker = FoundMarker;

	const FName RequiredFlag = FoundMarker->GetRequiredStateFlag();
	const UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	const bool bFlagReady = RequiredFlag.IsNone() || (Story && Story->HasStateFlag(RequiredFlag));

	if (!bFlagReady)
	{
		// 새 게임: 택시 도착 대화가 끝나 플래그가 켜질 때 표시
		bWaitingForFlag = true;
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Waiting for state flag %s (%s)"), *RequiredFlag.ToString(), *World->GetMapName());
		return;
	}

	// 이어하기: 플래그가 이미 켜져 있음. 로딩 화면이 남아 있으면 끝난 뒤 표시
	if (IsLoadingScreenActive())
	{
		bWaitingForLoading = true;
		return;
	}

	ShowGuide();
}

void ULCOObjectiveGuideSubsystem::HandleStateFlagChanged(FName FlagName, bool bIsSet)
{
	const ALCOWaypointMarker* Marker = ActiveMarker.Get();
	if (!bIsSet || !bWaitingForFlag || !Marker || Marker->GetRequiredStateFlag() != FlagName)
	{
		return;
	}

	bWaitingForFlag = false;
	if (IsLoadingScreenActive())
	{
		bWaitingForLoading = true;
		return;
	}

	ShowGuide();
}

void ULCOObjectiveGuideSubsystem::HandleLoadingFinished(bool bSuccess)
{
	// 이어하기: 수첩 복원이 끝난 뒤 달성한 목표 중 수첩에 없는 것 보충 (이 기능 이전 세이브 등)
	SyncNotebookObjectives();

	if (bWaitingForLoading)
	{
		bWaitingForLoading = false;
		ShowGuide();
		return;
	}

	// PostLoadMap 시점에 플레이어가 없었던 경우 대비
	if (!GuideWidget && !bWaitingForFlag)
	{
		if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
		{
			if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
			{
				TryStartForWorld(PlayerController->GetWorld());
			}
		}
	}
}

void ULCOObjectiveGuideSubsystem::ShowGuide()
{
	UWorld* World = ActiveWorld.Get();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = (World && LocalPlayer) ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (!PlayerController || GuideWidget || bCompletedForWorld)
	{
		return;
	}

	const ALCOWaypointMarker* Marker = ActiveMarker.Get();

	// 이미 달성한 목표면 표시하지 않음 (목표 문구 / 마커 / 조작키 안내 모두)
	// 이어하기는 세이브 복원이 끝난 뒤(로딩 화면 종료 후) 이 함수가 불리므로 복원된 기록으로 판정됨
	const FName ObjectiveKey = GetMarkerObjectiveKey(Marker);
	if (!ObjectiveKey.IsNone() && IsGuideObjectiveCompleted(ObjectiveKey))
	{
		bWaitingForPawn = false;
		bCompletedForWorld = true;
		SyncNotebookObjectives();
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] %s already completed -> objective skipped (%s)"),
			*ObjectiveKey.ToString(), *World->GetMapName());
		return;
	}

	// 달성 아이템이 있는 목표는 캐릭터의 인벤토리를 확인한 뒤 표시 (캐릭터가 아직 없으면 Tick에서 다시 시도)
	const bool bNeedsItemCheck = Marker && !Marker->GetCompleteWhenHasItem().IsNone();
	APawn* Pawn = PlayerController->GetPawn();
	if (bNeedsItemCheck && !Pawn)
	{
		bWaitingForPawn = true;
		return;
	}
	bWaitingForPawn = false;

	// 이미 가지고 있으면 이 맵에서는 표시하지 않음 (이어하기: E01을 받은 뒤 저장한 경우 등)
	if (bNeedsItemCheck && HasCompleteItem(Pawn))
	{
		bCompletedForWorld = true;
		RecordGuideObjectiveCompleted(Marker);
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Already has %s -> objective skipped (%s)"),
			*Marker->GetCompleteWhenHasItem().ToString(), *World->GetMapName());
		return;
	}

	TSubclassOf<ULCOObjectiveGuideWidget> WidgetClass = GuideWidgetClass.LoadSynchronous();
	if (!WidgetClass)
	{
		// WBP가 지정되지 않았으면 C++ 기본 구성으로라도 표시
		WidgetClass = ULCOObjectiveGuideWidget::StaticClass();
		UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] GuideWidgetClass is not set in DefaultGame.ini - using native class"));
	}

	GuideWidget = CreateWidget<ULCOObjectiveGuideWidget>(PlayerController, WidgetClass);
	if (!GuideWidget)
	{
		return;
	}

	GuideWidget->AddToViewport(ViewportZOrder);
	GuideWidget->SetSuppressed(IsGuideSuppressed());
	GuideWidget->StartGuide(ActiveMarker.Get());

	// 화면에 표시되는 목표를 수첩 목표 탭에도 추가
	SyncNotebookObjectives(Marker);

	if (bNeedsItemCheck)
	{
		BindInventory(Pawn);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Guide shown (%s)"), *World->GetMapName());
}

void ULCOObjectiveGuideSubsystem::CleanupGuide()
{
	UnbindInventory();

	if (GuideWidget)
	{
		GuideWidget->RemoveFromParent();
		GuideWidget = nullptr;
	}

	ActiveWorld.Reset();
	ActiveMarker.Reset();
	bWaitingForFlag = false;
	bWaitingForLoading = false;
	bWaitingForPawn = false;
	bCompletedForWorld = false;
	bCaptionVisible = false;
	NextCaptionCheckTime = 0.0;
}

bool ULCOObjectiveGuideSubsystem::IsLoadingScreenActive() const
{
	const UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCOLoadingSubsystem* Loading = GameInstance ? GameInstance->GetSubsystem<ULCOLoadingSubsystem>() : nullptr;
	return Loading && Loading->IsLoading();
}

bool ULCOObjectiveGuideSubsystem::IsGuideSuppressed()
{
	if (IsLoadingScreenActive())
	{
		return true;
	}

	// 상호작용 문구와 같은 기준 (대화 / 인벤토리 / 캐비닛 / 일시정지 / 마우스 커서 표시 등)
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const ULCOInteractionPromptSubsystem* Prompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			if (Prompt->IsHUDSuppressed())
			{
				return true;
			}
		}
	}

	// 카메라 모드(1번, 뷰파인더)가 켜져 있으면 이정표 전체를 숨김 (카메라 UI 쪽 상태를 읽기만 함)
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>())
		{
			const ULCOCameraUIWidget* CameraWidget = CameraUI->GetCameraUIWidget();
			if (CameraWidget && CameraWidget->IsCameraMode())
			{
				return true;
			}
		}
	}

	// 장소 자막 (BlockingWidget에 등록되지 않으므로 직접 확인)
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextCaptionCheckTime)
	{
		NextCaptionCheckTime = Now + CaptionCheckInterval;
		bCaptionVisible = false;

		if (UWorld* World = ActiveWorld.Get())
		{
			TArray<UUserWidget*> Captions;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Captions, ULCOLocationCaptionWidget::StaticClass(), true);
			for (const UUserWidget* Caption : Captions)
			{
				if (Caption && Caption->IsInViewport())
				{
					bCaptionVisible = true;
					break;
				}
			}
		}
	}

	return bCaptionVisible;
}

void ULCOObjectiveGuideSubsystem::Tick(float DeltaTime)
{
	if (bWaitingForPawn)
	{
		ShowGuide();
		return;
	}

	if (!GuideWidget)
	{
		return;
	}

	// 달성 연출까지 끝났으면 제거 (이 맵에서는 다시 표시하지 않음)
	if (GuideWidget->IsFinished())
	{
		UnbindInventory();
		GuideWidget->RemoveFromParent();
		GuideWidget = nullptr;
		bCompletedForWorld = true;
		return;
	}

	GuideWidget->SetSuppressed(IsGuideSuppressed());

	// 카메라 사진 팝업(우측 중단)이 떠 있으면 같은 자리의 조작키 패널만 잠깐 숨김
	bool bPhotoVisible = false;
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>())
		{
			const ULCOCameraUIWidget* CameraWidget = CameraUI->GetCameraUIWidget();
			bPhotoVisible = CameraWidget && CameraWidget->IsPhotoVisible();
		}
	}
	GuideWidget->SetControlsOccluded(bPhotoVisible);
}

bool ULCOObjectiveGuideSubsystem::HasCompleteItem(const APawn* Pawn) const
{
	const ALCOWaypointMarker* Marker = ActiveMarker.Get();
	const UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	return Marker && Inventory && !Marker->GetCompleteWhenHasItem().IsNone() && Inventory->HasItem(Marker->GetCompleteWhenHasItem());
}

void ULCOObjectiveGuideSubsystem::BindInventory(APawn* Pawn)
{
	UnbindInventory();

	UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		return;
	}

	BoundInventory = Inventory;
	Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::HandleInventoryChanged);
}

void ULCOObjectiveGuideSubsystem::UnbindInventory()
{
	if (UInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::HandleInventoryChanged);
	}
	BoundInventory.Reset();
}

void ULCOObjectiveGuideSubsystem::HandleInventoryChanged()
{
	const UInventoryComponent* Inventory = BoundInventory.Get();
	if (!GuideWidget || !Inventory || !Inventory->GetOwner())
	{
		return;
	}

	if (HasCompleteItem(Cast<APawn>(Inventory->GetOwner())))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Objective complete (got %s)"), *ActiveMarker->GetCompleteWhenHasItem().ToString());
		UnbindInventory();
		RecordGuideObjectiveCompleted(ActiveMarker.Get());
		GuideWidget->CompleteObjective();
	}
}

FName ULCOObjectiveGuideSubsystem::GetMarkerObjectiveKey(const ALCOWaypointMarker* Marker)
{
	return Marker ? Marker->GetObjectiveTextKey() : NAME_None;
}

void ULCOObjectiveGuideSubsystem::RecordGuideObjectiveCompleted(const ALCOWaypointMarker* Marker)
{
	const FName ObjectiveKey = GetMarkerObjectiveKey(Marker);
	if (ObjectiveKey.IsNone() || CompletedGuideObjectives.Contains(ObjectiveKey))
	{
		return;
	}

	CompletedGuideObjectives.Add(ObjectiveKey);
	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Objective recorded as completed: %s"), *ObjectiveKey.ToString());

	// 수첩 목표 탭 (처음 보는 목표면 여기서 추가, 이미 있으면 완료 판정만 바뀜)
	SyncNotebookObjectives();
}

void ULCOObjectiveGuideSubsystem::SyncNotebookObjectives(const ALCOWaypointMarker* ShownMarker)
{
	for (const FName& ObjectiveKey : CompletedGuideObjectives)
	{
		AddNotebookObjective(ObjectiveKey, false);
	}

	const FName ShownKey = GetMarkerObjectiveKey(ShownMarker);
	if (!ShownKey.IsNone())
	{
		AddNotebookObjective(ShownKey, true);
	}
}

void ULCOObjectiveGuideSubsystem::AddNotebookObjective(FName ObjectiveKey, bool bIsNew)
{
	UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	if (ObjectiveKey.IsNone() || !Notebook || Notebook->HasEntry(ObjectiveKey))
	{
		return;
	}

	FLCONotebookEntry Entry;
	Entry.EntryID = ObjectiveKey;
	Entry.Category = ELCONotebookCategory::Objective;
	Entry.bIsNew = bIsNew;

	// 제목 / 설명은 Notebook.csv의 <키>_TITLE / <키>_DESC를 수첩이 언어별로 찾음. 아래는 CSV에 없을 때의 대체 문구
	if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText UIText = Localization->GetUIText(ObjectiveKey);
		Entry.Title = UIText.ToString() == ObjectiveKey.ToString() ? FText::FromName(ObjectiveKey) : UIText;
	}

	Notebook->AddEntry(Entry);
}

void ULCOObjectiveGuideSubsystem::RestoreCompletedGuideObjectives(const TArray<FName>& InCompleted)
{
	CompletedGuideObjectives.Reset();
	for (const FName& ObjectiveKey : InCompleted)
	{
		if (!ObjectiveKey.IsNone())
		{
			CompletedGuideObjectives.AddUnique(ObjectiveKey);
		}
	}
	ReevaluateSkippedGuide();
}

void ULCOObjectiveGuideSubsystem::ResetCompletedGuideObjectives()
{
	CompletedGuideObjectives.Reset();
	ReevaluateSkippedGuide();
}

void ULCOObjectiveGuideSubsystem::ReevaluateSkippedGuide()
{
	// 기록이 바뀌기 전(새 게임 / 이어하기 적용 전, 이전 플레이의 기록)으로 이 맵 목표를 건너뛰었으면 다시 판정
	// 화면에 표시 중이거나 대기 중인 경우는 그대로 둠
	UWorld* World = ActiveWorld.Get();
	if (!World || GuideWidget || !bCompletedForWorld)
	{
		return;
	}

	CleanupGuide();
	TryStartForWorld(World);
}

void ULCOObjectiveGuideSubsystem::NotifyLeavingMapByTransition()
{
	// 지금 화면에 목표가 표시되어 있을 때만 (플래그 대기 중 / 이미 달성 / 달성 연출 중은 제외)
	const ALCOWaypointMarker* Marker = ActiveMarker.Get();
	if (!Marker || !GuideWidget || bCompletedForWorld || GuideWidget->IsFinished())
	{
		return;
	}

	// 아이템으로 달성하는 목표(예: E01 → 지배인을 만나자)는 맵을 떠나도 달성이 아님
	if (!Marker->GetCompleteWhenHasItem().IsNone())
	{
		return;
	}

	RecordGuideObjectiveCompleted(Marker);
}

TStatId ULCOObjectiveGuideSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULCOObjectiveGuideSubsystem, STATGROUP_Tickables);
}

bool ULCOObjectiveGuideSubsystem::IsTickable() const
{
	return (GuideWidget != nullptr || bWaitingForPawn) && !IsTemplate();
}

void ULCOObjectiveGuideSubsystem::HandleLanguageChanged(FName NewLanguage)
{
	if (GuideWidget)
	{
		GuideWidget->RefreshTexts();
	}
}

void ULCOObjectiveGuideSubsystem::HandleKeyMappingChanged(FName MappingName, FName SwappedMappingName)
{
	if (GuideWidget)
	{
		GuideWidget->RefreshTexts();
	}
}
