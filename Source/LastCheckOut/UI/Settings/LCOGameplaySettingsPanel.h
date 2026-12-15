#pragma once

#include "CoreMinimal.h"
#include "UI/Settings/LCOSettingsPanelBase.h"
#include "LCOGameplaySettingsPanel.generated.h"

class UButton;
class USlider;
class UCheckBox;
class ULCOSaveSlotsWidget;

// 설정창 게임플레이 탭
UCLASS()
class LASTCHECKOUT_API ULCOGameplaySettingsPanel : public ULCOSettingsPanelBase
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& Event) override;
	virtual void RefreshLocalizedTexts() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GameplayTitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LookSensitivityText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USlider> LookSensitivitySlider;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LookSensitivityValueText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InvertLookYText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCheckBox> InvertLookYCheckBox;

	// 화면 흔들림 (Y축 반전 아래 줄)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CameraShakeText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCheckBox> CameraShakeCheckBox;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetDefaultsButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ResetDefaultsButtonText;

private:
	UFUNCTION()
	void HandleLookSensitivityChanged(float Value);

	UFUNCTION()
	void HandleInvertLookYChanged(bool bIsChecked);

	UFUNCTION()
	void HandleCameraShakeChanged(bool bIsChecked);

	UFUNCTION()
	void HandleHideGameplayUIChanged(bool bIsChecked);

	UFUNCTION()
	void RefreshGameplayToggles();

	UFUNCTION()
	void HandleGamepadControlHintsChanged(bool bIsChecked);

	// 조작 모드: 키보드 → PlayStation → Xbox → Nintendo 순으로 넘김 (패드 버튼 표시 설정 통합)
	UFUNCTION()
	void CycleControlMode();
	UFUNCTION()
	void HandleControlModeSelected(FString SelectedItem, ESelectInfo::Type SelectionType);
	void BuildControlModeButton();
	void RefreshControlModeValue();
	void ApplyControlMode(int32 Mode);
	int32 GetCurrentControlMode() const;

	UFUNCTION()
	void HandleResetDefaultsClicked();

	void BuildGameplayToggleRow(FName RowName, int32 RowOffset,
		TObjectPtr<UTextBlock>& Label, TObjectPtr<UCheckBox>& CheckBox);
	void BindControls();
	void UnbindControls();
	void InitializeControls();
	void RefreshSensitivityValueText();

	UFUNCTION()
	void OpenSaveDeletion();
	void CloseSaveDeletion();
	UPROPERTY(Transient)
	TObjectPtr<UButton> DeleteSaveButton;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DeleteSaveText;
	UPROPERTY(Transient)
	TObjectPtr<ULCOSaveSlotsWidget> SaveDeletionWidget;
	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> HideGameplayUICheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HideGameplayUIText;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> GamepadControlHintsCheckBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GamepadControlHintsText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ControlModeButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ControlModeValue;

	// 언어 선택 상자와 같은 모양의 드롭다운 (언어 상자를 찾으면 복제해서 씀, 못 찾으면 버튼)
	UPROPERTY(Transient)
	TObjectPtr<class UComboBoxString> ControlModeCombo;

	bool bUpdatingControls = false;
};
