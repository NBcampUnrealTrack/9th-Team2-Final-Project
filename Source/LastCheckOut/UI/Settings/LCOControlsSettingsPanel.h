#pragma once

#include "CoreMinimal.h"
#include "UI/Settings/LCOSettingsPanelBase.h"
#include "InputCoreTypes.h"
#include "LCOControlsSettingsPanel.generated.h"

class UButton;
class UHorizontalBox;
class UVerticalBox;
class UPanelWidget;
class UInputMappingContext;
class ULCOKeyBindingRowWidget;
class USoundBase;

// 설정창 조작 탭
UCLASS()
class LASTCHECKOUT_API ULCOControlsSettingsPanel : public ULCOSettingsPanelBase
{
	GENERATED_BODY()

public:
	bool HasPendingGamepadSwap() const { return !PendingAction.IsNone(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void RefreshLocalizedTexts() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ControlsTitleText;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> KeyBindingList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyBindingMessageText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetKeysButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ResetKeysButtonText;
	
	UPROPERTY(EditAnywhere, Category = "LCO|Settings")
	TSubclassOf<ULCOKeyBindingRowWidget> KeyBindingRowClass;
	
	UPROPERTY(EditAnywhere, Category = "LCO|Settings")
	TArray<TObjectPtr<UInputMappingContext>> KeyBindingMappingContexts;

	// 키 변경이 성공했을 때(변경 / 교체)만 재생. 같은 키·막힌 키·실패는 소리 없음. 비우면 소리 없음
	UPROPERTY(EditAnywhere, Category = "LCO|Settings|Sound")
	TSoftObjectPtr<USoundBase> KeyRemapConfirmSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/SFX/UI/SCue_UI_Select.SCue_UI_Select")));

	UPROPERTY(EditAnywhere, Category = "LCO|Settings|Sound", meta = (ClampMin = "0.0"))
	float KeyRemapConfirmVolume = 1.f;

private:
	UFUNCTION()
	void HandleKeyBindingRowKeySelected(FName MappingName, FKey NewKey);

	UFUNCTION()
	void HandleResetKeysClicked();

	UFUNCTION()
	void ShowKeyboardBindings();

	UFUNCTION()
	void ShowGamepadBindings();

	UFUNCTION()
	void ConfirmGamepadSwap();

	UFUNCTION()
	void CancelGamepadSwap();

	// 패드 버튼 표시 방식 드롭다운 (패드 탭에서만)
	UFUNCTION()
	void ToggleGamepadStyleList();
	UFUNCTION()
	void SelectGamepadStyleXbox();
	UFUNCTION()
	void SelectGamepadStylePlayStation();
	UFUNCTION()
	void SelectGamepadStyleNintendo();
	void SelectGamepadStyle(uint8 Style);
	void RefreshGamepadStyleRow();

	void SelectDeviceTab(bool bUseGamepad);
	void HandleGamepadKeySelected(FName Action, const FKey& Key);
	void ApplyGamepadKey(FName Action, const FKey& Key, bool bAllowSwap);
	void RefreshGamepadSwap();
	void ResolveGamepadSwap(bool bApply);
	UButton* AddHeaderButton(UHorizontalBox* Row, TObjectPtr<UTextBlock>& Label, FName FocusRowName = NAME_None);

	void RegisterKeyBindingMappingContexts();
	void RefreshKeyBindings();
	void UnbindKeyBindingRows();
	FText GetKeyBindingDisplayName(FName MappingName, const FText& Fallback) const;
	void SetKeyBindingMessage(const FText& Message);
	void PlayKeyRemapConfirmSound();

	UPROPERTY()
	TArray<TObjectPtr<ULCOKeyBindingRowWidget>> KeyBindingRows;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> DeviceHeader;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> SwapBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> KeyboardTabLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GamepadTabLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SwapQuestion;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ConfirmLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DeclineLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> DeclineButton;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> GamepadStyleBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GamepadStyleCaption;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GamepadStyleValue;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> GamepadStyleList;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> GamepadStyleOptionLabels;

	FName PendingAction;
	FName PendingOtherAction;
	FKey PendingKey;
	bool bShowGamepad = false;
};
