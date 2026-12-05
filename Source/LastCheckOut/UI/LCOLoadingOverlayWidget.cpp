#include "UI/LCOLoadingOverlayWidget.h"

#include "UI/SLCOLoadingScreen.h"

void ULCOLoadingOverlayWidget::InitializeLoadingScreen(const FText& InTipText, double InStartTime, const TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe>& InScreenState)
{
	TipText = InTipText;
	StartTime = InStartTime;
	ScreenState = InScreenState;
}

TSharedRef<SWidget> ULCOLoadingOverlayWidget::RebuildWidget()
{
	return SNew(SLCOLoadingScreen).TipText(TipText).StartTime(StartTime).ScreenState(ScreenState);
}
