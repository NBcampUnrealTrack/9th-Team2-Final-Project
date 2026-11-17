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
#include "Localization/LCOLocalizationSubsystem.h"
#include "Sound/SoundBase.h"
#include "UI/LCONotificationPopupWidget.h"
#include "UObject/UObjectGlobals.h"

ULCONotificationSubsystem::ULCONotificationSubsystem()
{
	NotificationPopupWidgetClass = TSoftClassPtr<ULCONotificationPopupWidget>(
		FSoftObjectPath(TEXT("/Game/UI/HUD/WBP_NotificationPopup.WBP_NotificationPopup_C")));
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

		TryResolveNotificationContainer(LocalPlayer->GetPlayerController(GetWorld()));
	}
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

	CleanupNotifications();
	NotificationContainer = nullptr;

	Super::Deinitialize();
}

void ULCONotificationSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	CleanupNotifications();
	NotificationContainer = nullptr;
	TryResolveNotificationContainer(NewPlayerController);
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
	}
}

void ULCONotificationSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	NotificationContainer = nullptr;

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		TryResolveNotificationContainer(LocalPlayer->GetPlayerController(LoadedWorld));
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

	TArray<UUserWidget*> ExistingWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PlayerController, ExistingWidgets, UUserWidget::StaticClass(), false);
	UE_LOG(LogTemp, Log, TEXT("[LCONotification] Searching notification container. Widgets=%d HudWidgetName=%s ContainerName=%s"),
		ExistingWidgets.Num(),
		*HudWidgetName.ToString(),
		*NotificationContainerName.ToString());

	for (UUserWidget* ExistingWidget : ExistingWidgets)
	{
		if (!IsValid(ExistingWidget) || ExistingWidget->GetOwningPlayer() != PlayerController)
		{
			continue;
		}

		if (!HudWidgetName.IsNone() && ExistingWidget->GetFName() != HudWidgetName)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[LCONotification] Skipping widget by HUD name. Widget=%s Expected=%s"),
				*GetNameSafe(ExistingWidget),
				*HudWidgetName.ToString());
			continue;
		}

		if (UPanelWidget* FoundContainer = Cast<UPanelWidget>(ExistingWidget->GetWidgetFromName(NotificationContainerName)))
		{
			NotificationContainer = FoundContainer;
			UE_LOG(LogTemp, Log, TEXT("[LCONotification] Found notification container in HUD widget. HUD=%s Container=%s"),
				*GetNameSafe(ExistingWidget),
				*GetNameSafe(NotificationContainer));
			return true;
		}

		UE_LOG(LogTemp, Warning, TEXT("[LCONotification] HUD widget found but container missing. HUD=%s ContainerName=%s"),
			*GetNameSafe(ExistingWidget),
			*NotificationContainerName.ToString());
	}

	for (UUserWidget* ExistingWidget : ExistingWidgets)
	{
		if (!IsValid(ExistingWidget) || ExistingWidget->GetOwningPlayer() != PlayerController)
		{
			continue;
		}

		if (UPanelWidget* FoundContainer = Cast<UPanelWidget>(ExistingWidget->GetWidgetFromName(NotificationContainerName)))
		{
			NotificationContainer = FoundContainer;
			UE_LOG(LogTemp, Log, TEXT("[LCONotification] Found notification container by fallback search. Widget=%s Container=%s"),
				*GetNameSafe(ExistingWidget),
				*GetNameSafe(NotificationContainer));
			return true;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCONotification] Notification container not found in any widget. ContainerName=%s Widgets=%d"),
		*NotificationContainerName.ToString(),
		ExistingWidgets.Num());
	return false;
}

ULCONotificationPopupWidget* ULCONotificationSubsystem::CreateNotificationWidget()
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

	// 새 줄을 맨 아래(AddChild) 또는 맨 위(InsertChildAt 0)에 추가
	const ULCONotificationPopupWidget* PopupDefaults = GetDefault<ULCONotificationPopupWidget>(LoadedWidgetClass);
	const bool bNewestAtBottom = PopupDefaults && PopupDefaults->IsNewestAtBottom();
	UPanelSlot* NewSlot = bNewestAtBottom
		? NotificationContainer->AddChild(NotificationWidget)
		: NotificationContainer->InsertChildAt(0, NotificationWidget);

	// 컨테이너가 VerticalBox면 줄마다 왼쪽 정렬 (배경 띠 길이가 이름 길이를 따라가도록)
	if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(NewSlot))
	{
		VerticalSlot->SetHorizontalAlignment(HAlign_Left);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCONotification] Notification popup added to container. Widget=%s Container=%s Children=%d NewestAtBottom=%s"),
		*GetNameSafe(NotificationWidget),
		*GetNameSafe(NotificationContainer),
		NotificationContainer->GetChildrenCount(),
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
