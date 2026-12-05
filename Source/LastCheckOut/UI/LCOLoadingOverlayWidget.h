#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOLoadingOverlayWidget.generated.h"

struct FLCOLoadingScreenState;

// A native UMG host for exactly the same Slate design as the MoviePlayer screen.
// Mounted directly in the viewport overlay to avoid a second UMG DPI scale.
UCLASS()
class LASTCHECKOUT_API ULCOLoadingOverlayWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeLoadingScreen(const FText& InTipText, double InStartTime, const TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe>& InScreenState);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY(Transient)
	FText TipText;

	double StartTime = 0.0;
	TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe> ScreenState;
};
