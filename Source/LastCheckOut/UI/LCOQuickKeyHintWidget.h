#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOQuickKeyHintWidget.generated.h"

class UCanvasPanel;
class UHorizontalBox;
class UTextBlock;

/**
 * 평소(직접 조작 중) 왼쪽 아래에 뜨는 키 안내: [I] 인벤토리  [M] 지도
 * - 패드 모드면 키캡 글자가 패드 버튼 그림으로 바뀜 (ULCOGamepadGlyph::SyncTextBlocks)
 * - 보이기 / 숨기기는 ULCOInteractionPromptSubsystem이 조준점과 같은 기준으로 SetShown 호출
 */
UCLASS()
class LASTCHECKOUT_API ULCOQuickKeyHintWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// bInstant: 페이드 없이 바로 (인벤토리 / 지도 / 옵션 등 창이 열릴 때)
	void SetShown(bool bInShown, bool bInstant = false);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildWidgetTree();
	void RefreshTexts();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	// 키 설정이 바뀌면 인벤토리 키 글자 갱신
	UFUNCTION()
	void HandleSettingsChanged();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> HintRow;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Keycap_Inventory;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Label_Inventory;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Keycap_Map;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Label_Map;

	// 키캡 테두리 (테두리 선은 위젯 투명도를 따르지 않아 직접 같이 흐리게 함)
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UBorder>> KeyCaps;

	void ApplyAlpha();

	bool bShown = false;
	float ShownAlpha = 0.f;
};
