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
#include "UI/LCODialogueSubsystem.h"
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
	// 대화 종료(첫 대화 완료 조건) 감지용. 같은 LocalPlayer 서브시스템이라 먼저 만들어지도록
	ULCODialogueSubsystem* Dialogue = Collection.InitializeDependency<ULCODialogueSubsystem>();

	Super::Initialize(Collection);

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (Dialogue)
	{
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	}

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
		if (ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>())
		{
			Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::HandleNotebookChanged);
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

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		}
	}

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
		if (ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>())
		{
			Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::HandleNotebookChanged);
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

	// 같은 맵이면 다시 판정만 (PostLoadMap / PlayerControllerChanged가 둘 다 올 수 있음)
	if (ActiveWorld.Get() == World)
	{
		RefreshGuide();
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || !LocalPlayer->GetPlayerController(World))
	{
		return;
	}

	CleanupGuide();

	TArray<ALCOWaypointMarker*> Found;
	for (TActorIterator<ALCOWaypointMarker> It(World); It; ++It)
	{
		Found.Add(*It);
	}
	if (Found.IsEmpty())
	{
		return;
	}

	// Order 순 (같으면 이름 순으로 항상 같은 결과)
	Found.Sort([](const ALCOWaypointMarker& A, const ALCOWaypointMarker& B)
	{
		return A.GetOrder() != B.GetOrder() ? A.GetOrder() < B.GetOrder() : A.GetName() < B.GetName();
	});

	ActiveWorld = World;
	for (ALCOWaypointMarker* Marker : Found)
	{
		WorldMarkers.Add(Marker);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] %d marker(s) in %s"), WorldMarkers.Num(), *World->GetMapName());
	RefreshGuide();
}

FName ULCOObjectiveGuideSubsystem::GetMarkerObjectiveKey(const ALCOWaypointMarker* Marker)
{
	return Marker ? Marker->GetObjectiveTextKey() : NAME_None;
}

bool ULCOObjectiveGuideSubsystem::IsShowConditionMet(const ALCOWaypointMarker* Marker) const
{
	if (!Marker)
	{
		return false;
	}

	const FName RequiredFlag = Marker->GetRequiredStateFlag();
	if (!RequiredFlag.IsNone())
	{
		const UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
		const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
		if (!Story || !Story->HasStateFlag(RequiredFlag))
		{
			return false;
		}
	}

	const FName RequiredObjective = Marker->GetRequiredCompletedObjective();
	return RequiredObjective.IsNone() || IsGuideObjectiveCompleted(RequiredObjective);
}

bool ULCOObjectiveGuideSubsystem::IsCompleteConditionMet(const ALCOWaypointMarker* Marker, bool& bOutNeedsPawn) const
{
	bOutNeedsPawn = false;
	if (!Marker)
	{
		return false;
	}

	const FName Value = Marker->GetCompleteValue();
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;

	switch (Marker->GetCompleteCondition())
	{
	case ELCOWaypointCompleteCondition::HasItem:
	{
		const UWorld* World = ActiveWorld.Get();
		const APlayerController* PlayerController = (LocalPlayer && World) ? LocalPlayer->GetPlayerController(World) : nullptr;
		const APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
		if (!Pawn)
		{
			bOutNeedsPawn = true;
			return false;
		}
		const UInventoryComponent* Inventory = Pawn->FindComponentByClass<UInventoryComponent>();
		return Inventory && !Value.IsNone() && Inventory->HasItem(Value);
	}

	case ELCOWaypointCompleteCondition::NotebookEntry:
	{
		const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		return Notebook && !Value.IsNone() && Notebook->HasEntry(Value);
	}

	case ELCOWaypointCompleteCondition::FirstConversationCompleted:
	{
		const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		return Dialogue && !Value.IsNone() && Dialogue->GetCompletedFirstConversations().Contains(Value);
	}

	case ELCOWaypointCompleteCondition::StateFlag:
	{
		const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
		return Story && !Value.IsNone() && Story->HasStateFlag(Value);
	}

	case ELCOWaypointCompleteCondition::DialogueEvent:
	{
		const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		return Notebook && Notebook->HasReceivedDialogueEvent(Value);
	}

	case ELCOWaypointCompleteCondition::None:
	default:
		return false;
	}
}

void ULCOObjectiveGuideSubsystem::RefreshGuide()
{
	UWorld* World = ActiveWorld.Get();
	if (!World || bRefreshing)
	{
		return;
	}
	TGuardValue<bool> RefreshGuard(bRefreshing, true);

	// 이어하기 / 맵 이동: 로딩 화면이 끝난 뒤 판정 (세이브 복원이 끝난 상태로 판정하기 위해)
	if (IsLoadingScreenActive())
	{
		bWaitingForLoading = true;
		return;
	}
	bWaitingForLoading = false;

	// 인벤토리 변화 감지 (아이템 조건용)
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr)
	{
		if (!BoundInventory.IsValid() || BoundInventory->GetOwner() != Pawn)
		{
			BindInventory(Pawn);
		}
	}

	// 표시 중: 달성했는지만 확인 (연출이 끝나면 Tick에서 다음 마커)
	if (GuideWidget)
	{
		ALCOWaypointMarker* Marker = ActiveMarker.Get();
		bool bNeedsPawn = false;
		if (!bActiveCompleted && Marker && IsCompleteConditionMet(Marker, bNeedsPawn))
		{
			UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Objective complete: %s"), *GetMarkerObjectiveKey(Marker).ToString());
			bActiveCompleted = true;
			RecordGuideObjectiveCompleted(Marker);
			GuideWidget->CompleteObjective();
		}
		return;
	}

	// 다음에 표시할 마커: 표시 조건을 만족하고 아직 달성하지 않은 것 중 Order가 가장 작은 것
	// 이미 달성 조건을 만족하면 연출 없이 기록만 남기고 다음으로
	bWaitingForPawn = false;
	for (const TWeakObjectPtr<ALCOWaypointMarker>& MarkerPtr : WorldMarkers)
	{
		ALCOWaypointMarker* Marker = MarkerPtr.Get();
		const FName ObjectiveKey = GetMarkerObjectiveKey(Marker);
		if (ObjectiveKey.IsNone() || IsGuideObjectiveCompleted(ObjectiveKey) || !IsShowConditionMet(Marker))
		{
			continue;
		}

		bool bNeedsPawn = false;
		if (IsCompleteConditionMet(Marker, bNeedsPawn))
		{
			UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] %s already satisfied -> recorded without display (%s)"),
				*ObjectiveKey.ToString(), *World->GetMapName());
			RecordGuideObjectiveCompleted(Marker);
			continue;
		}
		if (bNeedsPawn)
		{
			// 아이템 보유 여부를 확인한 뒤 표시해야 해서 캐릭터를 기다림
			bWaitingForPawn = true;
			return;
		}

		ShowMarker(Marker);
		return;
	}
}

void ULCOObjectiveGuideSubsystem::ShowMarker(ALCOWaypointMarker* Marker)
{
	UWorld* World = ActiveWorld.Get();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = (World && LocalPlayer) ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (!PlayerController || !Marker || GuideWidget)
	{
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

	ActiveMarker = Marker;
	bActiveCompleted = false;

	GuideWidget->AddToViewport(ViewportZOrder);
	GuideWidget->SetSuppressed(IsGuideSuppressed());
	GuideWidget->StartGuide(Marker);

	// 화면에 표시되는 목표를 수첩 목표 탭에도 추가
	SyncNotebookObjectives(Marker);

	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Guide shown: %s (Order %d, %s)"),
		*GetMarkerObjectiveKey(Marker).ToString(), Marker->GetOrder(), *World->GetMapName());
}

void ULCOObjectiveGuideSubsystem::RemoveGuideWidget()
{
	if (GuideWidget)
	{
		GuideWidget->RemoveFromParent();
		GuideWidget = nullptr;
	}
	ActiveMarker.Reset();
	bActiveCompleted = false;
}

void ULCOObjectiveGuideSubsystem::CleanupGuide()
{
	UnbindInventory();
	RemoveGuideWidget();

	ActiveWorld.Reset();
	WorldMarkers.Reset();
	bWaitingForLoading = false;
	bWaitingForPawn = false;
	bCaptionVisible = false;
	NextCaptionCheckTime = 0.0;
}

void ULCOObjectiveGuideSubsystem::HandleStateFlagChanged(FName FlagName, bool bIsSet)
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleLoadingFinished(bool bSuccess)
{
	// 이어하기: 수첩 복원이 끝난 뒤 달성한 목표 중 수첩에 없는 것 보충 (이 기능 이전 세이브 등)
	SyncNotebookObjectives();

	if (ActiveWorld.IsValid())
	{
		RefreshGuide();
		return;
	}

	// PostLoadMap 시점에 플레이어가 없었던 경우 대비
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
		{
			TryStartForWorld(PlayerController->GetWorld());
		}
	}
}

void ULCOObjectiveGuideSubsystem::HandleInventoryChanged()
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleNotebookChanged()
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	// 첫 대화 완료 기록은 이 알림 전에 반영됨 (LCODialogueSubsystem::HandleDialogueClosed)
	RefreshGuide();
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
		RefreshGuide();
		return;
	}

	if (!GuideWidget)
	{
		return;
	}

	// 달성 연출까지 끝났으면 제거하고 같은 맵의 다음 마커로
	if (GuideWidget->IsFinished())
	{
		RemoveGuideWidget();
		RefreshGuide();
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
	RestartCurrentWorld();
}

void ULCOObjectiveGuideSubsystem::ResetCompletedGuideObjectives()
{
	CompletedGuideObjectives.Reset();
	RestartCurrentWorld();
}

void ULCOObjectiveGuideSubsystem::RestartCurrentWorld()
{
	// 기록이 바뀌기 전(새 게임 / 이어하기 적용 전, 이전 플레이의 기록)으로 판정한 결과를 버리고 처음부터 다시 판정
	UWorld* World = ActiveWorld.Get();
	if (!World)
	{
		return;
	}

	CleanupGuide();
	TryStartForWorld(World);
}

void ULCOObjectiveGuideSubsystem::NotifyLeavingMapByTransition()
{
	// 지금 화면에 목표가 표시되어 있을 때만 (달성 연출 중은 제외)
	const ALCOWaypointMarker* Marker = ActiveMarker.Get();
	if (!Marker || !GuideWidget || bActiveCompleted || GuideWidget->IsFinished())
	{
		return;
	}

	// 달성 조건 없는 목표 + 마커에서 맵을 떠날 때 달성을 켠 경우만 (예: 호텔로 들어가자)
	// 다른 맵으로 길을 안내하는 마커(출구 안내)나 조건이 있는 목표(E01, E02 등)는 맵을 떠나도 달성 아님
	if (!Marker->ShouldCompleteOnLeaveMap())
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
