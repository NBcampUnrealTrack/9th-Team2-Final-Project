#include "UI/LCONotificationSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/PanelWidget.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Inventory/InventoryComponent.h"
#include "Item/ItemData.h"
#include "Kismet/GameplayStatics.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Sound/SoundBase.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCONotificationPopupWidget.h"
#include "UI/LCOUIWidgetLookup.h"
#include "UObject/UObjectGlobals.h"

ULCONotificationSubsystem::ULCONotificationSubsystem()
{
	NotificationPopupWidgetClass = TSoftClassPtr<ULCONotificationPopupWidget>(
		FSoftObjectPath(TEXT("/Game/UI/HUD/WBP_NotificationPopup.WBP_NotificationPopup_C")));

	// 증언은 대화 중 조용히 수첩에 기록되므로 알림으로 알려 줌 (다른 분류는 각자 표시 방법이 있음)
	NotebookNotificationIds.Add(ELCONotebookCategory::Testimony, TEXT("NOTIFICATION_NOTEBOOK_TESTIMONY"));
}

void ULCONotificationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UGameInstance* GameInstance = LocalPlayer->GetGameInstance())
		{
			if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
			{
				LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
				LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
			}
		}

		APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld());
		TryResolveNotificationContainer(PlayerController);
		BindToPlayerController(PlayerController);
	}

	BindToNotebook();
}

void ULCONotificationSubsystem::Deinitialize()
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UGameInstance* GameInstance = LocalPlayer->GetGameInstance())
		{
			if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
			{
				LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
			}
		}
	}

	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	UnbindFromPlayerController();
	UnbindFromNotebook();

	if (PendingFlushHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PendingFlushHandle);
		PendingFlushHandle.Reset();
	}
	for (FTSTicker::FDelegateHandle& Handle : PhotoDelayHandles)
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Handle);
	}
	PhotoDelayHandles.Empty();
	PendingItemIDs.Empty();
	PendingPhotoIDs.Empty();
	PendingNotebookCounts.Empty();

	CleanupNotifications();
	NotificationContainer = nullptr;
	PhotoNotificationContainer = nullptr;

	Super::Deinitialize();
}

void ULCONotificationSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	CleanupNotifications();
	NotificationContainer = nullptr;
	PhotoNotificationContainer = nullptr;
	TryResolveNotificationContainer(NewPlayerController);
	BindToPlayerController(NewPlayerController);
}

bool ULCONotificationSubsystem::ShowNotification(FName NotificationId, float DisplayTime)
{
	if (NotificationId.IsNone() || DisplayTime <= 0.0f)
	{
		return false;
	}

	ULCONotificationPopupWidget* NotificationWidget = CreateNotificationWidget();
	if (!NotificationWidget)
	{
		return false;
	}

	NotificationWidget->SetNotificationId(NotificationId);
	StartNotification(NotificationWidget, NotificationId, DisplayTime);
	return true;
}

bool ULCONotificationSubsystem::ShowItemAcquiredNotification(FName ItemID, float DisplayTime)
{
	UE_LOG(LogTemp, Log, TEXT("[LCONotification] ShowItemAcquiredNotification called. ItemID=%s DisplayTime=%.2f"),
		*ItemID.ToString(),
		DisplayTime);

	if (ItemID.IsNone() || DisplayTime <= 0.0f)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] ShowItemAcquiredNotification rejected invalid args. ItemID=%s DisplayTime=%.2f"),
			*ItemID.ToString(),
			DisplayTime);
		return false;
	}

	ULCONotificationPopupWidget* NotificationWidget = CreateNotificationWidget();
	if (!NotificationWidget)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] ShowItemAcquiredNotification failed to create popup. ItemID=%s"),
			*ItemID.ToString());
		return false;
	}

	UTexture2D* Icon = ResolveItemIcon(ItemID);
	NotificationWidget->SetItemAcquiredNotification(ItemID, Icon);
	StartNotification(NotificationWidget, ItemID, DisplayTime);
	PlayItemAcquiredSound();

	UE_LOG(LogTemp, Log, TEXT("[LCONotification] ShowItemAcquiredNotification succeeded. ItemID=%s Icon=%s Widget=%s"),
		*ItemID.ToString(),
		*GetNameSafe(Icon),
		*GetNameSafe(NotificationWidget));
	return true;
}

bool ULCONotificationSubsystem::ShowPhotoNotification(FName EntryID)
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;

	FLCONotebookEntry Entry;
	if (!Notebook || !Notebook->FindEntry(EntryID, Entry))
	{
		return false;
	}

	ULCONotificationPopupWidget* NotificationWidget = CreateNotificationWidget(true);
	if (!NotificationWidget)
	{
		return false;
	}

	const ULCOPhotoSubsystem* PhotoSubsystem = GameInstance->GetSubsystem<ULCOPhotoSubsystem>();
	UTexture2D* Photo = PhotoSubsystem ? PhotoSubsystem->GetEntryImage(Entry) : Entry.Image.Get();

	NotificationWidget->SetPhotoNotification(EntryID, Photo, Entry.Title);
	StartNotification(NotificationWidget, EntryID, PhotoNotificationDisplayTime);
	return true;
}

void ULCONotificationSubsystem::QueuePhotoNotification(FName EntryID)
{
	auto ShowOrDefer = [this](FName InEntryID)
	{
		if (ShouldDeferNotifications())
		{
			PendingPhotoIDs.Add(InEntryID);
			RequestPendingFlush();
			return;
		}
		ShowPhotoNotification(InEntryID);
	};

	if (PhotoNotificationDelay <= 0.0f)
	{
		ShowOrDefer(EntryID);
		return;
	}

	// 코어 티커: 게임 시간이 느려지거나 멈춰도(퀵슬롯 휠 0.3배 등) 실제 시간 기준으로 뜸
	TSharedRef<FTSTicker::FDelegateHandle> HandleRef = MakeShared<FTSTicker::FDelegateHandle>();
	*HandleRef = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
		[this, EntryID, ShowOrDefer, HandleRef](float) -> bool
		{
			// 실사진(스크린샷)이 아직 안 왔으면 조금 더 기다림 (스크린샷 시간 초과가 상한)
			const ULocalPlayer* LocalPlayer = GetLocalPlayer();
			const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
			const ULCOPhotoSubsystem* PhotoSubsystem = GameInstance ? GameInstance->GetSubsystem<ULCOPhotoSubsystem>() : nullptr;
			if (PhotoSubsystem && PhotoSubsystem->IsPhotoPending(EntryID))
			{
				return true;
			}

			PhotoDelayHandles.Remove(*HandleRef);
			ShowOrDefer(EntryID);
			return false; // 한 번만
		}), PhotoNotificationDelay);
	PhotoDelayHandles.Add(*HandleRef);
}

void ULCONotificationSubsystem::StartNotification(ULCONotificationPopupWidget* NotificationWidget, FName EntryId, float DisplayTime)
{
	FLCONotificationEntry Entry;
	Entry.NotificationId = EntryId;
	Entry.Widget = NotificationWidget;
	ActiveNotifications.Insert(Entry, 0);

	// 수명은 위젯이 직접 진행 (등장 → DisplayTime 유지 → 퇴장). 끝나면 제거
	NotificationWidget->OnFinished.BindUObject(this, &ThisClass::RemoveNotification);
	NotificationWidget->StartLifetime(DisplayTime);
	RefreshNotificationOpacities();
}

const ULCONotificationPopupWidget* ULCONotificationSubsystem::GetPopupDefaults() const
{
	const UClass* LoadedClass = NotificationPopupWidgetClass.Get();
	return LoadedClass ? GetDefault<ULCONotificationPopupWidget>(LoadedClass) : nullptr;
}

UTexture2D* ULCONotificationSubsystem::ResolveItemIcon(FName ItemID) const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const APlayerController* PlayerController = LocalPlayer ? LocalPlayer->GetPlayerController(GetWorld()) : nullptr;
	const APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	const UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	return ItemData ? ItemData->Icon.Get() : nullptr;
}

void ULCONotificationSubsystem::PlayItemAcquiredSound()
{
	const ULCONotificationPopupWidget* PopupDefaults = GetPopupDefaults();
	if (!PopupDefaults || PopupDefaults->GetItemAcquiredSound().IsNull())
	{
		return;
	}

	// 짧은 간격 안의 연속 획득은 소리 한 번만
	const double Now = FPlatformTime::Seconds();
	if (LastItemAcquiredSoundTime >= 0.0 && Now - LastItemAcquiredSoundTime < PopupDefaults->GetItemAcquiredSoundMinInterval())
	{
		return;
	}

	USoundBase* Sound = PopupDefaults->GetItemAcquiredSound().LoadSynchronous();
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = LocalPlayer ? LocalPlayer->GetPlayerController(GetWorld()) : nullptr;
	if (!Sound || !PlayerController)
	{
		return;
	}

	LastItemAcquiredSoundTime = Now;
	// bIsUISound = true : 수첩 등으로 일시정지된 상태에서도 재생
	UGameplayStatics::PlaySound2D(PlayerController, Sound, 1.0f, 1.0f, 0.0f, nullptr, nullptr, /*bIsUISound*/ true);
}

void ULCONotificationSubsystem::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshActiveNotifications();
}

void ULCONotificationSubsystem::HandleWorldCleanup(UWorld* World, bool /*bSessionEnded*/, bool /*bCleanupResources*/)
{
	if (NotificationContainer && NotificationContainer->GetWorld() == World)
	{
		CleanupNotifications();
		NotificationContainer = nullptr;
		PhotoNotificationContainer = nullptr;
	}

	const APlayerController* PlayerController = BoundPlayerController.Get();
	if (!PlayerController || PlayerController->GetWorld() == World)
	{
		UnbindFromPlayerController();
	}
}

void ULCONotificationSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	NotificationContainer = nullptr;
	PhotoNotificationContainer = nullptr;

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		APlayerController* PlayerController = LocalPlayer->GetPlayerController(LoadedWorld);
		TryResolveNotificationContainer(PlayerController);
		BindToPlayerController(PlayerController);
	}
}

bool ULCONotificationSubsystem::TryResolveNotificationContainer(APlayerController* PlayerController)
{
	if (NotificationContainer)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCONotification] Notification container already cached: %s"),
			*GetNameSafe(NotificationContainer));
		return true;
	}

	if (!PlayerController || !PlayerController->IsLocalPlayerController() || NotificationContainerName.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] Cannot resolve container. PlayerController=%s IsLocal=%s ContainerName=%s"),
			*GetNameSafe(PlayerController),
			PlayerController && PlayerController->IsLocalPlayerController() ? TEXT("true") : TEXT("false"),
			*NotificationContainerName.ToString());
		return false;
	}

	// HUD(HudWidgetName) 안을 먼저 보고, 없으면 플레이어의 모든 위젯에서 찾음
	NotificationContainer = LCOUIWidgetLookup::FindChildInPlayerWidgets<UPanelWidget>(PlayerController, HudWidgetName, NotificationContainerName);
	if (NotificationContainer)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCONotification] Found notification container: %s"), *GetNameSafe(NotificationContainer));
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCONotification] Notification container not found. HudWidgetName=%s ContainerName=%s"),
		*HudWidgetName.ToString(),
		*NotificationContainerName.ToString());
	return false;
}

UPanelWidget* ULCONotificationSubsystem::ResolvePhotoNotificationContainer(APlayerController* PlayerController)
{
	if (PhotoNotificationContainer)
	{
		return PhotoNotificationContainer;
	}

	if (!PlayerController || !PlayerController->IsLocalPlayerController() || PhotoNotificationContainerName.IsNone())
	{
		return nullptr;
	}

	PhotoNotificationContainer = LCOUIWidgetLookup::FindChildInPlayerWidgets<UPanelWidget>(PlayerController, HudWidgetName, PhotoNotificationContainerName);
	return PhotoNotificationContainer;
}

ULCONotificationPopupWidget* ULCONotificationSubsystem::CreateNotificationWidget(bool bPhoto)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] CreateNotificationWidget failed: invalid world"));
		return nullptr;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (!TryResolveNotificationContainer(PlayerController) || !NotificationContainer)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] CreateNotificationWidget failed: container unresolved. LocalPlayer=%s PlayerController=%s"),
			*GetNameSafe(LocalPlayer),
			*GetNameSafe(PlayerController));
		return nullptr;
	}

	if (NotificationPopupWidgetClass.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] CreateNotificationWidget failed: NotificationPopupWidgetClass is null"));
		return nullptr;
	}

	TSubclassOf<ULCONotificationPopupWidget> LoadedWidgetClass = NotificationPopupWidgetClass.LoadSynchronous();
	if (!LoadedWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] CreateNotificationWidget failed: class load failed. Path=%s"),
			*NotificationPopupWidgetClass.ToString());
		return nullptr;
	}
	UE_LOG(LogTemp, Log, TEXT("[LCONotification] Notification popup class loaded. Class=%s Path=%s"),
		*GetNameSafe(LoadedWidgetClass),
		*NotificationPopupWidgetClass.ToString());

	ULCONotificationPopupWidget* NotificationWidget = CreateWidget<ULCONotificationPopupWidget>(PlayerController, LoadedWidgetClass);
	if (!NotificationWidget)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] CreateNotificationWidget failed: CreateWidget returned null. Class=%s PlayerController=%s"),
			*GetNameSafe(LoadedWidgetClass),
			*GetNameSafe(PlayerController));
		return nullptr;
	}
	UE_LOG(LogTemp, Log, TEXT("[LCONotification] Notification popup widget created. Widget=%s"),
		*GetNameSafe(NotificationWidget));

	// 사진 알림은 전용 패널 (없으면 일반 패널)
	UPanelWidget* TargetContainer = NotificationContainer;
	if (bPhoto)
	{
		if (UPanelWidget* PhotoContainer = ResolvePhotoNotificationContainer(PlayerController))
		{
			TargetContainer = PhotoContainer;
		}
	}

	// 새 줄을 맨 아래(AddChild) 또는 맨 위(InsertChildAt 0)에 추가
	const ULCONotificationPopupWidget* PopupDefaults = GetDefault<ULCONotificationPopupWidget>(LoadedWidgetClass);
	const bool bNewestAtBottom = PopupDefaults && PopupDefaults->IsNewestAtBottom();
	UPanelSlot* NewSlot = bNewestAtBottom
		? TargetContainer->AddChild(NotificationWidget)
		: TargetContainer->InsertChildAt(0, NotificationWidget);

	// 컨테이너가 VerticalBox면 줄마다 왼쪽 정렬 (배경 띠 길이가 이름 길이를 따라가도록)
	if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(NewSlot))
	{
		VerticalSlot->SetHorizontalAlignment(HAlign_Left);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCONotification] Notification popup added to container. Widget=%s Container=%s Children=%d NewestAtBottom=%s"),
		*GetNameSafe(NotificationWidget),
		*GetNameSafe(TargetContainer),
		TargetContainer->GetChildrenCount(),
		bNewestAtBottom ? TEXT("true") : TEXT("false"));

	return NotificationWidget;
}

void ULCONotificationSubsystem::CleanupNotifications()
{
	for (FLCONotificationEntry& Entry : ActiveNotifications)
	{
		if (Entry.Widget)
		{
			Entry.Widget->OnFinished.Unbind();
			Entry.Widget->RemoveFromParent();
		}
	}

	ActiveNotifications.Empty();
}

void ULCONotificationSubsystem::RemoveNotification(ULCONotificationPopupWidget* NotificationWidget)
{
	if (!NotificationWidget)
	{
		return;
	}

	NotificationWidget->OnFinished.Unbind();

	for (int32 Index = ActiveNotifications.Num() - 1; Index >= 0; --Index)
	{
		FLCONotificationEntry& Entry = ActiveNotifications[Index];
		if (Entry.Widget == NotificationWidget)
		{
			NotificationWidget->RemoveFromParent();
			ActiveNotifications.RemoveAt(Index);
			RefreshNotificationOpacities();
			return;
		}
	}

	NotificationWidget->RemoveFromParent();
}

void ULCONotificationSubsystem::RefreshActiveNotifications()
{
	for (int32 Index = ActiveNotifications.Num() - 1; Index >= 0; --Index)
	{
		ULCONotificationPopupWidget* NotificationWidget = ActiveNotifications[Index].Widget;
		if (!IsValid(NotificationWidget))
		{
			ActiveNotifications.RemoveAt(Index);
			continue;
		}

		NotificationWidget->RefreshText();
	}
}

void ULCONotificationSubsystem::RefreshNotificationOpacities()
{
	for (int32 Index = ActiveNotifications.Num() - 1; Index >= 0; --Index)
	{
		ULCONotificationPopupWidget* NotificationWidget = ActiveNotifications[Index].Widget;
		if (!IsValid(NotificationWidget))
		{
			ActiveNotifications.RemoveAt(Index);
		}
	}

	// ActiveNotifications는 항상 0번이 최신 → 화면에서 위/아래 어느 쪽에 쌓이든 오래된 줄일수록 흐려짐
	for (int32 Index = 0; Index < ActiveNotifications.Num(); ++Index)
	{
		if (ULCONotificationPopupWidget* NotificationWidget = ActiveNotifications[Index].Widget)
		{
			const float Opacity = FMath::Max(MinimumOpacity, 1.0f - (OpacityStep * Index));
			NotificationWidget->SetStackOpacity(Opacity);
		}
	}
}

// ---------- 기능 이벤트 수신 ----------

void ULCONotificationSubsystem::BindToPlayerController(APlayerController* PlayerController)
{
	if (BoundPlayerController.Get() != PlayerController)
	{
		UnbindFromPlayerController();
	}

	if (!PlayerController || !PlayerController->IsLocalPlayerController())
	{
		return;
	}

	// 캐릭터가 바뀌면(리스폰 / 맵 이동 후 빙의) 새 캐릭터의 인벤토리로 다시 연결
	PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	PlayerController->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	BoundPlayerController = PlayerController;

	BindToPawn(PlayerController->GetPawn());
}

void ULCONotificationSubsystem::UnbindFromPlayerController()
{
	if (APlayerController* PlayerController = BoundPlayerController.Get())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}

	BoundPlayerController = nullptr;
	UnbindFromInventory();
}

void ULCONotificationSubsystem::HandlePossessedPawnChanged(APawn* /*OldPawn*/, APawn* NewPawn)
{
	BindToPawn(NewPawn);
}

void ULCONotificationSubsystem::BindToPawn(APawn* Pawn)
{
	UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (BoundInventory.Get() == Inventory)
	{
		return;
	}

	UnbindFromInventory();

	if (Inventory)
	{
		Inventory->OnItemAdded.AddUniqueDynamic(this, &ThisClass::HandleInventoryItemAdded);
		BoundInventory = Inventory;
	}
}

void ULCONotificationSubsystem::UnbindFromInventory()
{
	if (UInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->OnItemAdded.RemoveDynamic(this, &ThisClass::HandleInventoryItemAdded);
	}

	BoundInventory = nullptr;
}

void ULCONotificationSubsystem::BindToNotebook()
{
	if (bNotebookBound)
	{
		return;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	if (ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
	{
		Notebook->OnNotebookEntryAdded.AddUniqueDynamic(this, &ThisClass::HandleNotebookEntryAdded);
		bNotebookBound = true;
	}
}

void ULCONotificationSubsystem::UnbindFromNotebook()
{
	if (!bNotebookBound)
	{
		return;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	if (ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr)
	{
		Notebook->OnNotebookEntryAdded.RemoveDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}

	bNotebookBound = false;
}

void ULCONotificationSubsystem::HandleInventoryItemAdded(FName ItemID, int32 /*Quantity*/)
{
	if (!bShowItemAcquiredOnInventoryAdd || ItemID.IsNone())
	{
		return;
	}

	if (ShouldDeferNotifications())
	{
		PendingItemIDs.Add(ItemID);
		RequestPendingFlush();
		return;
	}

	ShowItemAcquiredNotification(ItemID);
}

void ULCONotificationSubsystem::HandleNotebookEntryAdded(const FLCONotebookEntry& Entry)
{
	// 사진: 플래시가 빠진 뒤 썸네일 알림 (같은 분류 합치기 없이 장마다)
	if (Entry.Category == ELCONotebookCategory::Photo && bShowPhotoNotification)
	{
		QueuePhotoNotification(Entry.EntryID);
		return;
	}

	const FName* NotificationId = NotebookNotificationIds.Find(Entry.Category);
	if (!NotificationId || NotificationId->IsNone())
	{
		return;
	}

	// 같은 분류는 한 줄로 합치기 위해 항상 모았다가 표시
	TPair<ELCONotebookCategory, int32>* Existing = PendingNotebookCounts.FindByPredicate(
		[&Entry](const TPair<ELCONotebookCategory, int32>& Pair) { return Pair.Key == Entry.Category; });
	if (Existing)
	{
		++Existing->Value;
	}
	else
	{
		PendingNotebookCounts.Emplace(Entry.Category, 1);
	}

	RequestPendingFlush();
}

// ---------- 대화 중 알림 보류 ----------

bool ULCONotificationSubsystem::ShouldDeferNotifications() const
{
	if (!bDeferDuringDialogue)
	{
		return false;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	return Dialogue && Dialogue->IsDialogueActive();
}

void ULCONotificationSubsystem::RequestPendingFlush()
{
	if (PendingFlushHandle.IsValid())
	{
		return;
	}

	// 코어 티커: 대화 / 수첩으로 게임이 일시정지돼도 돌아감
	PendingFlushHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickPendingFlush), 0.1f);
}

bool ULCONotificationSubsystem::TickPendingFlush(float /*DeltaTime*/)
{
	if (ShouldDeferNotifications())
	{
		return true; // 대화가 끝날 때까지 계속 확인
	}

	PendingFlushHandle.Reset();
	FlushPendingNotifications();
	return false;
}

void ULCONotificationSubsystem::FlushPendingNotifications()
{
	const TArray<FName> ItemIDs = MoveTemp(PendingItemIDs);
	const TArray<FName> PhotoIDs = MoveTemp(PendingPhotoIDs);
	PendingPhotoIDs.Reset();
	const TArray<TPair<ELCONotebookCategory, int32>> NotebookCounts = MoveTemp(PendingNotebookCounts);
	PendingItemIDs.Reset();
	PendingNotebookCounts.Reset();

	for (const FName& ItemID : ItemIDs)
	{
		ShowItemAcquiredNotification(ItemID);
	}

	for (const FName& PhotoID : PhotoIDs)
	{
		ShowPhotoNotification(PhotoID);
	}

	const FText KeyHint = GetNotebookKeyHint();
	for (const TPair<ELCONotebookCategory, int32>& Pair : NotebookCounts)
	{
		const FName* NotificationId = NotebookNotificationIds.Find(Pair.Key);
		if (!NotificationId || NotificationId->IsNone())
		{
			continue;
		}

		if (ULCONotificationPopupWidget* NotificationWidget = CreateNotificationWidget())
		{
			NotificationWidget->SetNotebookNotification(*NotificationId, Pair.Value, KeyHint);
			StartNotification(NotificationWidget, *NotificationId, 3.0f);
		}
	}
}

FText ULCONotificationSubsystem::GetNotebookKeyHint() const
{
	if (NotebookKeyMappingName.IsNone())
	{
		return FText::GetEmpty();
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	const ULCOGameSettingsSubsystem* GameSettings = GameInstance ? GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
	if (!GameSettings)
	{
		return FText::GetEmpty();
	}

	// 키 설정에서 바꾼 키가 그대로 반영됨 (이정표 조작키 안내와 같은 방식)
	for (const FLCOKeyMappingInfo& Mapping : GameSettings->GetKeyMappings())
	{
		if (Mapping.MappingName == NotebookKeyMappingName && Mapping.CurrentKey.IsValid())
		{
			return Mapping.CurrentKey.GetDisplayName(false);
		}
	}

	return FText::GetEmpty();
}
