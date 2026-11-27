#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOInteractionWidget.generated.h"

class UTextBlock;

UCLASS()
class LASTCHECKOUT_API ULCOInteractionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Interaction UI")
	void ShowInteraction(const FText& Prompt);

	UFUNCTION(BlueprintCallable, Category = "LCO|Interaction UI")
	void HideInteraction();

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PromptTextBlock;

	// 나타나고 사라지는 시간 (초, 0 = 바로)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Interaction UI", meta = (ClampMin = "0.0"))
	float FadeTime = 0.15f;

	// 나타날 때 아래에서 올라오는 거리 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Interaction UI")
	float SlideDistance = 6.f;

private:
	void ApplyFadePose();

	bool bWantShown = false;
	float FadeAlpha = 0.f;
};
