#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOSenseWidget.generated.h"

class ALCOPlayerCharacter;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UWidget;

/**
 * Sense HUD base widget.
 * BP supplies the visual layout; this class only pushes charge/hold state.
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOSenseWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCOSenseWidget(const FObjectInitializer& ObjectInitializer);

	void BindToCharacter(ALCOPlayerCharacter* Character);
	void UnbindFromCharacter();

	void NotifySenseInputStarted();
	void NotifySenseInputReleased();
	void RefreshHoldState();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnChargesChanged(int32 CurrentCharges, int32 MaxCharges);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnChargesVisibilityChanged(bool bVisible);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnHoldProgressChanged(float Progress);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnHoldVisibilityChanged(bool bVisible);

	// Tab을 눌렀지만 쓸 수 없을 때 (bNoCharges = true: 횟수 0, false: 스태미나 부족). BP 추가 연출용
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnSenseDenied(bool bNoCharges);

	// 횟수 0일 때 횟수 패널(ChargeIconContainer의 이미지, Txt_SenseCharges)을 깜빡일 색
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied")
	FLinearColor NoChargeFlashColor = FLinearColor(1.f, 0.08f, 0.05f, 1.f);

	// 깜빡임 전체 시간(초)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "0.05"))
	float NoChargeFlashDuration = 0.6f;

	// 깜빡임 시간 동안 빨개지는 횟수
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "1"))
	int32 NoChargeFlashCount = 1;

	// 깜빡일 때 횟수 패널(SenseChargesPanel)이 커지는 최대 배율 (1이면 크기 변화 없음)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float NoChargePulseScale = 1.08f;

	// 깜빡일 때 아이콘 불투명도 (횟수 0이면 아이콘이 ChargeInactiveOpacity로 흐려져 있어 빨간색이 잘 안 보이므로 올려 줌)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoChargeFlashIconOpacity = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0"))
	float ChargesVisibleDuration = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChargeActiveOpacity = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChargeInactiveOpacity = 0.25f;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SenseChargesPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ChargeIconContainer;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_SenseCharges;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SenseHoldPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_SenseHold;

private:
	UFUNCTION()
	void HandleSenseChargesChanged(int32 CurrentCharges, int32 MaxCharges);

	UFUNCTION()
	void HandleSenseUsed(bool bSuccess);

	UFUNCTION()
	void HandleSenseDenied(bool bNoCharges);

	// 횟수 패널을 보이고 ChargesVisibleDuration 뒤 숨김
	void ShowChargesTemporarily();

	// 횟수 0 깜빡임
	void StartNoChargeFlash();
	void StopNoChargeFlash();
	void UpdateNoChargeFlash(float DeltaTime);
	void ApplyNoChargeFlashTint(float Alpha);

	void SetChargesVisible(bool bVisible);
	void SetHoldVisible(bool bVisible);
	void HideCharges();
	void SyncChargesFromCharacter();
	void UpdateCharges(int32 CurrentCharges, int32 MaxCharges);
	void UpdateHoldProgress(float Progress);

	FTimerHandle ChargesVisibilityTimer;

	TWeakObjectPtr<ALCOPlayerCharacter> BoundCharacter;
	bool bChargesVisible = false;
	bool bHoldVisible = false;

	// 깜빡임 상태 (시작 전 원래 색을 저장해 두고 끝나면 복구)
	bool bNoChargeFlashActive = false;
	float NoChargeFlashElapsed = 0.f;
	TArray<FLinearColor> FlashOriginalIconColors;
	FSlateColor FlashOriginalTextColor;
	FVector2D FlashOriginalPanelScale = FVector2D(1.f, 1.f);
};
