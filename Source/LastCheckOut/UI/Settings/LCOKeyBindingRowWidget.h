#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Commands/InputChord.h"
#include "LCOKeyBindingRowWidget.generated.h"

class UTextBlock;
class UInputKeySelector;
class ULCOGamepadGlyph;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOKeyBindingRowKeySelected, FName, MappingName, FKey, NewKey);

UCLASS()
class LASTCHECKOUT_API ULCOKeyBindingRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetKeyBinding(FName InMappingName, const FText& InDisplayName, const FKey& InKey, const FText& KeySelectionText, bool bGamepad, bool bEditable);
	void FocusKeySelector();

	FName GetMappingName() const { return MappingName; }
	
	UPROPERTY(BlueprintAssignable, Category = "LCO|Settings")
	FOnLCOKeyBindingRowKeySelected OnKeySelected;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ActionNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UInputKeySelector> KeySelector;

private:
	UFUNCTION()
	void HandleKeySelected(FInputChord SelectedKey);

	// 패드 줄이면 키 이름 글자 대신 버튼 그림 (키를 고르는 중에는 글자)
	void RefreshPadGlyph();

	UPROPERTY(Transient)
	TObjectPtr<ULCOGamepadGlyph> PadGlyph;

	FName MappingName;
	FKey CurrentKey;
	bool bGamepadRow = false;
	bool bGlyphShown = false;
	bool bHasOriginalTextStyle = false;
	FTextBlockStyle OriginalTextStyle;
	bool bUpdatingKey = false;
};
