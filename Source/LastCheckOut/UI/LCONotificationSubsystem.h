#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Notebook/LCONotebookTypes.h"
#include "LCONotificationSubsystem.generated.h"

class APawn;
class APlayerController;
class UInventoryComponent;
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

/**
 * HUD 알림 팝업 (아이템 획득 / 수첩 기록 등)
 * - 기능 쪽 이벤트를 받아서 띄움. 기능 코드가 이 서브시스템을 직접 부르지 않아도 됨
 *   UInventoryComponent::OnItemAdded      → 아이템 획득 알림 (필드 아이템 / 수납장 / 대화 지급 모두)
 *   ULCONotebookSubsystem::OnNotebookEntryAdded → NotebookNotificationIds에 있는 분류만 알림 (기본: 증언)
 *   사진 분류(카메라 촬영)는 bShowPhotoNotification이면 PhotoNotificationDelay 뒤 썸네일 알림 ("수첩에 기록됨" + 대상 이름)
 * - 대화 중에 생긴 알림은 모아 두었다가 대화가 끝나면 표시 (대사를 읽는 동안 놓치지 않도록)
 *   수첩 알림은 같은 분류끼리 한 줄로 합침 (예: "증언 2건 기록  [J]")
 * - 세이브 불러오기는 인벤토리 직접 복원 / 수첩 RestoreEntries를 쓰므로 알림이 뜨지 않음
 * - 팝업은 HUD(HudWidgetName) 안의 NotificationContainerName 패널에 쌓임
 */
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

	// 사진 기록 알림 (실사진 → 없으면 수첩 항목 Image). 수첩에 없는 EntryID면 false
	UFUNCTION(BlueprintCallable, Category = "LCO|Notification", meta = (DisplayName = "Show Photo Notification"))
	bool ShowPhotoNotification(FName EntryID);

private:
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	// ---------- 기능 이벤트 수신 ----------

	UFUNCTION()
	void HandleInventoryItemAdded(FName ItemID, int32 Quantity);

	UFUNCTION()
	void HandleNotebookEntryAdded(const FLCONotebookEntry& Entry);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void BindToPlayerController(APlayerController* PlayerController);
	void UnbindFromPlayerController();
	void BindToPawn(APawn* Pawn);
	void UnbindFromInventory();
	void BindToNotebook();
	void UnbindFromNotebook();

	// ---------- 대화 중 알림 보류 ----------

	// 지금 알림을 미뤄야 하는지 (대화 진행 중)
	bool ShouldDeferNotifications() const;

	// 보류 중인 알림을 다음 틱부터 확인해서 표시 (같은 프레임에 들어온 수첩 기록도 한 줄로 합쳐짐)
	void RequestPendingFlush();
	bool TickPendingFlush(float DeltaTime);
	void FlushPendingNotifications();

	// PhotoNotificationDelay 뒤 사진 알림 (대화 중이면 보류)
	void QueuePhotoNotification(FName EntryID);
	TArray<FTSTicker::FDelegateHandle> PhotoDelayHandles;

	// 수첩 알림 키 안내 (키 설정의 NotebookKeyMappingName 키 이름, 없으면 빈 칸)
	FText GetNotebookKeyHint() const;

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	bool TryResolveNotificationContainer(APlayerController* PlayerController);

	// 사진 알림 전용 패널 (없으면 nullptr → 일반 패널 사용)
	UPanelWidget* ResolvePhotoNotificationContainer(APlayerController* PlayerController);

	// 위젯 생성 + 컨테이너에 추가 (bNewestAtBottom에 따라 맨 아래/맨 위). 내용 설정 후 StartLifetime은 호출한 쪽에서
	// bPhoto면 사진 알림 패널(PhotoNotificationContainerName)에 추가 - 모양은 같고 위치만 다름
	ULCONotificationPopupWidget* CreateNotificationWidget(bool bPhoto = false);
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

	// 알림 패널이 들어 있는 HUD 위젯 블루프린트 에셋 이름. 못 찾으면 플레이어의 모든 위젯에서 NotificationContainerName을 찾음
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	FName HudWidgetName = TEXT("WBP_HUD");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	FName NotificationContainerName = TEXT("VerticalBox_Notifications");

	// "수첩에 기록됨" 사진 알림 전용 패널 이름 (같은 HUD 안). 카메라를 들면 이 패널만 뷰파인더에 맞춰 움직임
	// 없으면 일반 알림 패널에 같이 쌓임
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification|Photo")
	FName PhotoNotificationContainerName = TEXT("VerticalBox_PhotoNotifications");

	UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Notification", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float OpacityStep = 0.2f;

	UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Notification", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumOpacity = 0.2f;

	// 인벤토리에 아이템이 들어오면 자동으로 획득 알림 (끄면 ShowItemAcquiredNotification을 직접 불러야 함)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	bool bShowItemAcquiredOnInventoryAdd = true;

	// 수첩 분류 → 알림 문구 키(UI.csv). 여기 있는 분류만 기록 시 알림
	// (단서 = 아이템 획득 알림, 사진 = 아래 사진 알림, 목표 = 이정표, 추리 = 독백으로 이미 표시되므로 기본은 증언만)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	TMap<ELCONotebookCategory, FName> NotebookNotificationIds;

	// 사진 분류가 수첩에 기록되면 "수첩에 기록됨" 사진 알림 (카메라 촬영 / 자동 촬영)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification|Photo")
	bool bShowPhotoNotification = true;

	// 사진 알림이 뜨기까지 지연(초): 촬영 플래시가 빠진 뒤 뜨도록
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification|Photo", meta = (ClampMin = "0.0"))
	float PhotoNotificationDelay = 0.35f;

	// 사진 알림 표시 시간(초)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification|Photo", meta = (ClampMin = "0.1"))
	float PhotoNotificationDisplayTime = 3.0f;

	// 대화 중 알림을 대화가 끝난 뒤로 미룰지
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	bool bDeferDuringDialogue = true;

	// 수첩 알림에 붙일 키 안내의 키 설정 이름 (None이면 키 안내 없음)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notification")
	FName NotebookKeyMappingName = TEXT("Notebook");

	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> NotificationContainer;

	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> PhotoNotificationContainer;

	// 보류 중인 알림 (들어온 순서)
	TArray<FName> PendingItemIDs;
	TArray<FName> PendingPhotoIDs;
	TArray<TPair<ELCONotebookCategory, int32>> PendingNotebookCounts;
	FTSTicker::FDelegateHandle PendingFlushHandle;

	TWeakObjectPtr<APlayerController> BoundPlayerController;
	TWeakObjectPtr<UInventoryComponent> BoundInventory;
	bool bNotebookBound = false;

	// 0번이 가장 최근 알림 (화면에 쌓이는 순서와 무관하게 나이순)
	UPROPERTY(Transient)
	TArray<FLCONotificationEntry> ActiveNotifications;

	// 마지막 획득 효과음 재생 시각 (실제 시간, 일시정지 영향 없음)
	double LastItemAcquiredSoundTime = -1.0;
};
