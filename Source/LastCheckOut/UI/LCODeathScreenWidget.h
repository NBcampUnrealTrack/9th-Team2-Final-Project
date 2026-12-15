#pragma once

#include "Blueprint/UserWidget.h"
#include "LCODeathScreenWidget.generated.h"

class UFont;

UCLASS()
class LASTCHECKOUT_API ULCODeathScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(float MinimumDisplaySeconds);
	void AllowContinue();
	FSimpleDelegate OnContinue;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	bool CanContinue() const;
	FReply Continue();
	void FocusScreen();

	UPROPERTY(Transient)
	TObjectPtr<UFont> MenuFont;

	double ShownAt = 0.0;
	double ContinueAt = 0.0;
	bool bContinuing = false;
};

