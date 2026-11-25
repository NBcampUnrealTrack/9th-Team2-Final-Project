#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCONotificationPopupWidget.generated.h"

class ULCOLocalizationSubsystem;
class UImage;
class USoundBase;
class UTextBlock;
class UTexture2D;
class UWidget;
class ULCONotificationPopupWidget;

DECLARE_DELEGATE_OneParam(FLCONotificationPopupFinished, ULCONotificationPopupWidget*);

/**
 * 알림 한 줄 (WBP_NotificationPopup의 부모)
 * - 생성 / 쌓기 / 제거는 ULCONotificationSubsystem이 처리
 * - 등장(옆에서 미끄러지며 페이드 인) → 유지 → 페이드 아웃 을 위젯이 직접 진행하고, 끝나면 OnFinished 호출
 *   (위젯 Tick 기준이라 수첩 등으로 게임이 일시정지돼도 진행됨)
 *
 * [디자이너 배치 - 이름 그대로]
 *   TextBlock_Notification (필수) : 아이템 이름 / 알림 문구
 *   Img_ItemIcon           (선택) : 아이템 아이콘. 아이콘이 없으면 Collapsed
 *   IconFrame              (선택) : 아이콘 테두리. 있으면 아이콘이 없을 때 이 위젯째 Collapsed
 *   Txt_KeyHint            (선택) : 수첩 알림의 키 안내 (예: J). 없으면 문구 뒤에 "[J]"로 붙여 표시
 *   KeyHintFrame           (선택) : 키 안내 테두리(키캡 모양 등). 키 안내가 없을 때 이 위젯째 Collapsed
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCONotificationPopupWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCONotificationPopupWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notification")
	void SetNotificationId(FName InNotificationId);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notification")
	void SetItemAcquiredNotification(FName InItemID, UTexture2D* InIcon = nullptr);

	// 사진 기록 알림: 폴라로이드 썸네일 + "수첩에 기록됨" + 찍은 대상 이름
	// InPhoto가 없으면 썸네일 칸을 접음. 대상 이름은 언어가 바뀌면 Notebook.csv 번역으로 다시 표시
	UFUNCTION(BlueprintCallable, Category = "LCO|Notification")
	void SetPhotoNotification(FName InEntryID, UTexture2D* InPhoto, const FText& InFallbackTitle);

	// 수첩 기록 알림 (예: "증언 기록" / "증언 2건 기록" + 키 안내)
	// Count가 2 이상이면 UI.csv의 "<NotificationId>_MULTI" 키({0} = 개수)를 사용
	UFUNCTION(BlueprintCallable, Category = "LCO|Notification")
	void SetNotebookNotification(FName InNotificationId, int32 InCount, const FText& InKeyHint);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notification")
	void RefreshText();

	UFUNCTION(BlueprintPure, Category = "LCO|Notification")
	FName GetNotificationId() const { return NotificationId; }

	// 등장 → HoldTime 동안 유지 → 퇴장 시작
	void StartLifetime(float HoldTime);

	// 오래된 줄일수록 낮아지는 투명도 (서브시스템이 설정). 등장/퇴장 페이드와 곱해서 적용
	void SetStackOpacity(float InStackOpacity);

	// 퇴장 애니메이션까지 끝나면 호출
	FLCONotificationPopupFinished OnFinished;

	// ---- 아래 값은 서브시스템이 이 클래스의 Class Defaults(CDO)에서 읽음 ----

	bool IsNewestAtBottom() const { return bNewestAtBottom; }
	const TSoftObjectPtr<USoundBase>& GetItemAcquiredSound() const { return ItemAcquiredSound; }
	float GetItemAcquiredSoundMinInterval() const { return ItemAcquiredSoundMinInterval; }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TextBlock_Notification;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_ItemIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> IconFrame;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyHintFrame;

	// [사진 알림] 폴라로이드 썸네일 (선택). 없으면 Img_ItemIcon에 사진 표시
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_PhotoThumb;

	// [사진 알림] 폴라로이드 테두리 (선택). 사진 알림이 아닐 때 Collapsed
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> PhotoFrame;

	// [사진 알림] 찍은 대상 이름 (선택). 없으면 문구 뒤에 붙여 표시
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_PhotoTarget;

	// [사진 알림] 문구 UI.csv 키 ("수첩에 기록됨")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Photo")
	FName PhotoNotificationTextKey = TEXT("NOTIFICATION_NOTEBOOK_PHOTO");

	// 등장 시간(초): 이 시간 동안 EnterOffset 위치에서 제자리로 미끄러지며 페이드 인
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Animation", meta = (ClampMin = "0.0"))
	float EnterDuration = 0.2f;

	// 등장 시작 위치 (제자리 기준 오프셋, px). 음수 X = 왼쪽에서 들어옴
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Animation")
	FVector2D EnterOffset = FVector2D(-40.0f, 0.0f);

	// 퇴장(페이드 아웃) 시간(초)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Animation", meta = (ClampMin = "0.0"))
	float ExitDuration = 0.35f;

	// true: 새 줄이 맨 아래에 추가 / false: 새 줄이 맨 위에 추가
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Layout")
	bool bNewestAtBottom = true;

	// 아이템 획득 알림이 뜰 때 재생 (일시정지 중에도 들림)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Sound")
	TSoftObjectPtr<USoundBase> ItemAcquiredSound;

	// 이 간격(초) 안에 다시 획득하면 소리는 생략 (연달아 뜰 때 겹침 방지)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notification|Sound", meta = (ClampMin = "0.0"))
	float ItemAcquiredSoundMinInterval = 0.15f;

private:
	enum class EPhase : uint8 { Idle, Enter, Hold, Exit, Done };

	ULCOLocalizationSubsystem* GetLocalizationSubsystem() const;
	FText BuildItemAcquiredText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const;
	FText BuildNotificationText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const;
	void ApplyKeyHint(bool bShow);
	void SetIcon(UTexture2D* InIcon);
	void SetPhotoThumb(UTexture2D* InPhoto);
	FText BuildPhotoTargetText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const;
	void ApplyAnimation(float AnimAlpha, float SlideAlpha);

	UPROPERTY(Transient)
	FName NotificationId;

	UPROPERTY(Transient)
	FName ItemID;

	UPROPERTY(Transient)
	bool bIsItemAcquiredNotification = false;

	UPROPERTY(Transient)
	bool bIsPhotoNotification = false;

	UPROPERTY(Transient)
	FName PhotoEntryID;

	UPROPERTY(Transient)
	FText PhotoFallbackTitle;

	UPROPERTY(Transient)
	int32 NotificationCount = 1;

	UPROPERTY(Transient)
	FText KeyHint;

	EPhase Phase = EPhase::Idle;
	float PhaseTime = 0.0f;
	float HoldDuration = 0.0f;
	float StackOpacity = 1.0f;
};
