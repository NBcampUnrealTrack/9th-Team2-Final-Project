#pragma once

#include "CoreMinimal.h"
#include "UI/Settings/LCOSettingsPanelBase.h"
#include "InputCoreTypes.h"
#include "LCOControlsSettingsPanel.generated.h"

class UButton;
class UPanelWidget;
class UInputMappingContext;
class ULCOKeyBindingRowWidget;
class USoundBase;

// 설정창 조작 탭
UCLASS()
class LASTCHECKOUT_API ULCOControlsSettingsPanel : public ULCOSettingsPanelBase
{
	GENERATED_BODY()

protected:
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

	void RegisterKeyBindingMappingContexts();
	void RefreshKeyBindings();
	void UnbindKeyBindingRows();
	FText GetKeyBindingDisplayName(FName MappingName, const FText& Fallback) const;
	void SetKeyBindingMessage(const FText& Message);
	void PlayKeyRemapConfirmSound();

	UPROPERTY()
	TArray<TObjectPtr<ULCOKeyBindingRowWidget>> KeyBindingRows;
};
