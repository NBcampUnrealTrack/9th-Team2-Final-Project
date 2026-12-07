#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOKeyHintBarWidget.generated.h"

class UCanvasPanel;
class UTextBlock;

UCLASS()
class LASTCHECKOUT_API ULCOKeyHintBarWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void RefreshKeyHints();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CancelKeyText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BackLabel;
};
