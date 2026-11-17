#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCONotificationSubsystem.generated.h"

class APlayerController;
class ULCONotificationPopupWidget;
class UPanelWidget;
class UTexture2D;
class UUserWidget;
class UWorld;

USTRUCT()
struct FLCONotificationEntry
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	FName NotificationId;

	UPROPERTY(Transient)
	TObjectPtr<ULCONotificationPopupWidget> Widget = nullptr;
};

UCLASS(Config = Game)
class LASTCHECKOUT_API ULCONotificationSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	ULCONotificationSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	UFUNCTION(BlueprintCallable, Category = "LCO|Notification", meta = (DisplayName = "Show Notification", CPP_Default_DisplayTime = "3.0"))
	bool ShowNotification(FName NotificationId, float DisplayTime = 3.0f);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notification", meta = (DisplayName = "Show Item Acquired Notification", CPP_Default_DisplayTime = "3.0"))
	bool ShowItemAcquiredNotification(FName ItemID, float DisplayTime = 3.0f);

private:
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	bool TryResolveNotificationContainer(APlayerController* PlayerController);

	// 위젯 생성 + 컨테이너에 추가 (bNewestAtBottom에 따라 맨 아래/맨 위). 내용 설정 후 StartLifetime은 호출한 쪽에서
	ULCONotificationPopupWidget* CreateNotificationWidget();
	void StartNotification(ULCONotificationPopupWidget* NotificationWidget, FName EntryId, float DisplayTime);

	void CleanupNotifications();
	void RemoveNotification(ULCONotificationPopupWidget* NotificationWidget);
	void RefreshActiveNotifications();
	void RefreshNotificationOpacities();

	// 팝업 클래스의 Class Defaults (순서 / 효과음 설정을 여기서 읽음)
	const ULCONotificationPopupWidget* GetPopupDefaults() const;

	// 플레이어 InventoryComponent의 아이템 데이터에서 아이콘 조회 (LCOContainerWidget::ResolveItemIcon과 같은 방식)
	UTexture2D* ResolveItemIcon(FName ItemID) const;

	void PlayItemAcquiredSound();

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	TSoftClassPtr<ULCONotificationPopupWidget> NotificationPopupWidgetClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	FName HudWidgetName = TEXT("WBP_TestHUD");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	FName NotificationContainerName = TEXT("VerticalBox_Notifications");

	UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Notification", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float OpacityStep = 0.2f;

	UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Notification", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumOpacity = 0.2f;

	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> NotificationContainer;

	// 0번이 가장 최근 알림 (화면에 쌓이는 순서와 무관하게 나이순)
	UPROPERTY(Transient)
	TArray<FLCONotificationEntry> ActiveNotifications;

	// 마지막 획득 효과음 재생 시각 (실제 시간, 일시정지 영향 없음)
	double LastItemAcquiredSoundTime = -1.0;
};
