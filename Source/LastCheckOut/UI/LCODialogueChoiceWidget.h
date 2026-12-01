#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "LCODialogueChoiceWidget.generated.h"

class UButton;
class USoundBase;
class UTextBlock;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCODialogueChoiceSelected, FName, ChoiceID);

/**
 * 대화 선택지 한 줄
 * - 선택 줄 강조: 설정창 줄 강조와 같은 테두리 (1px #D8D4CC 0.6) + 어두운 배경(HighlightFillColor) + 밝은 글자(HighlightTextColor) + 왼쪽 ChoiceMarker(▶)
 *   (선택지 뒤에 띠가 없어서 밝은 바닥에서도 읽히도록 배경을 어둡게)
 * - 마우스를 올리면 그 줄로 키보드 포커스를 옮김 → 강조는 항상 한 줄 (마우스 / 키보드 공통)
 * - 포커스가 옮겨질 때 FocusSound (버튼 스타일의 Hovered 소리는 비워 둠. 누름 소리는 버튼 스타일 그대로)
 * - Enter / Space = 버튼 기본 처리, F = 여기서 처리 (ConfirmSound)
 * - 선택지가 뜬 직후 SelectInputDelay 동안은 선택 입력 무시 (대사 넘기던 F 연타로 바로 골라지지 않게)
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCODialogueChoiceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	void SetChoice(FName InChoiceID, const FText& InChoiceText);

	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueChoiceSelected OnChoiceSelected;

	// 이 선택지 버튼으로 키보드 포커스 (bPlaySound = 포커스 이동 소리)
	void FocusChoice(bool bPlaySound);

	UButton* GetChoiceButton() const { return Button_Choice; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Button_Choice;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_Choice;

	// 선택 줄 왼쪽 표시 (▶). 강조 중에만 보임 (안 보일 때도 자리는 유지)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ChoiceMarker;

	// 선택 줄 테두리 색 (설정창 줄 강조와 같은 #D8D4CC)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice")
	FLinearColor HighlightColor = FLinearColor(FColor(0xD8, 0xD4, 0xCC));

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HighlightOutlineAlpha = 0.6f;

	// 선택 줄 배경 (A = 투명도). 띠가 없으므로 어둡게
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice")
	FLinearColor HighlightFillColor = FLinearColor(0.f, 0.f, 0.f, 0.55f);

	// 선택 줄 글자 색 (안 고른 줄은 WBP의 Text_Choice 색)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice")
	FLinearColor HighlightTextColor = FLinearColor(FColor(0xF2, 0xEE, 0xE6));

	// 포커스가 다른 줄로 옮겨질 때 (마우스 / 키보드). 비우면 소리 없음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice")
	TSoftObjectPtr<USoundBase> FocusSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/SFX/UI/SCue_UI_Hover.SCue_UI_Hover")));

	// F로 고를 때 (Enter / Space / 클릭은 버튼 스타일의 누름 소리)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice")
	TSoftObjectPtr<USoundBase> ConfirmSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/SFX/UI/SCue_UI_Select.SCue_UI_Select")));

	// 선택지가 뜬 직후 선택 입력을 무시하는 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|Choice", meta = (ClampMin = "0.0", Units = "s"))
	float SelectInputDelay = 0.3f;

private:
	UFUNCTION()
	void HandleChoiceClicked();

	UFUNCTION()
	void HandleChoiceHovered();

	bool IsSelectInputLocked() const;
	void SetHighlighted(bool bInHighlighted);
	void PlayChoiceSound(const TSoftObjectPtr<USoundBase>& Sound) const;

	UPROPERTY(Transient)
	FName ChoiceID = NAME_None;

	// WBP에서 지정한 원래 모양 (강조가 끝나면 되돌림)
	FButtonStyle BaseButtonStyle;
	FSlateColor BaseTextColor;
	bool bBaseLookCaptured = false;

	bool bHighlighted = false;
	bool bSuppressNextFocusSound = false;
	double SelectableTime = 0.0;
};
