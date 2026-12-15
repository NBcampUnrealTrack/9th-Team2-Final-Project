#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ScrollBox.h"
#include "UI/Settings/LCOSettingsRowHighlight.h"
#include "LCOSettingsPanelBase.generated.h"

class UTextBlock;
class UScrollBox;
class ULCOLocalizationSubsystem;
class ULCOGameSettingsSubsystem;

// 설정창 탭 패널 공통 부모 (그래픽 / 게임플레이 / 오디오 / 조작)
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOSettingsPanelBase : public UUserWidget
{
	GENERATED_BODY()

protected:
	// 줄 구분선(Img_Div_*)을 2px로 (1px 선은 설정창이 작게 줄어들면 일부 줄에서 사라짐)
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 패널 안 ScrollBox: 내용이 다 보이면 포커스가 움직여도 스크롤하지 않고, 넘칠 때만 포커스를 따라 스크롤
	// (포커스가 바뀔 때만 불림. 바깥쪽 위젯이 먼저 불리므로 ScrollBox가 스크롤 여부를 정하기 전에 모드를 맞춤)
	// + 포커스가 들어 있는 줄 강조
	virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

	// 마우스가 올라간 줄 강조 (마우스가 움직일 때만, Tick 없음)
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
	
	virtual void RefreshLocalizedTexts() {}

	ULCOLocalizationSubsystem* GetLocalizationSubsystem() const;
	ULCOGameSettingsSubsystem* GetGameSettingsSubsystem() const;
	
	FText GetUIText(FName Key) const;

	void SetUIText(UTextBlock* TextBlock, FName Key) const;

private:
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	// WBP에 지정한 원래 스크롤 모드 (넘칠 때 되돌릴 값)
	TMap<TWeakObjectPtr<UScrollBox>, EScrollWhenFocusChanges> OriginalScrollModes;

	// 줄 강조 (이 패널 안 줄 Border(*Row) / 하단 버튼)
	FLCOSettingsRowHighlight RowHighlight;
};
