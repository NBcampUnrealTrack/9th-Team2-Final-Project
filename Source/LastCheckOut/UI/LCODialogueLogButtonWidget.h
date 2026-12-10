#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCODialogueLogButtonWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;

/**
 * 대화 중 화면 왼쪽 아래의 "기록 [L]" 버튼 (클릭하면 대화 로그 창)
 * - ULCODialogueWidget이 대화를 열 때 띄우고 닫을 때 내림 (화면 순서 22)
 * - 포커스를 받지 않는 Border + 마우스 처리로 만듦 (UButton은 클릭 시 포커스를 가져가 대화창의 F 입력이 끊길 수 있음)
 * - 위젯 트리는 C++ 구성. 위치는 ButtonOffset으로 조정 (왼쪽 아래 기준)
 */
UCLASS()
class LASTCHECKOUT_API ULCODialogueLogButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCODialogueLogButtonWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// 왼쪽 아래 모서리에서 떨어진 거리 (X: 오른쪽, Y: 위쪽)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FVector2D ButtonOffset = FVector2D(40.f, 40.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	TSoftObjectPtr<UObject> FontObject;

private:
	void BuildWidgetTree();
	void RefreshLogAvailability();
	void RefreshLogKeycap();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> LogButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> KeyText;
};
