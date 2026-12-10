#pragma once

#include "Blueprint/UserWidget.h"
#include "LCOEndingRouteWidget.generated.h"

class SButton;
class SScrollBox;
class UFont;

UCLASS()
class LASTCHECKOUT_API ULCOEndingRouteWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(FName InEndingID);
	FSimpleDelegate OnMainMenu;
	TDelegate<bool()> OnRetry;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event,
		const FNavigationReply& DefaultReply) override;

private:
	FText Text(FName Key, const FText& Fallback) const;
	FText EntryTitle(FName Entry) const;
	FText EndingTitle(FName ID) const;
	TSharedRef<SWidget> BuildRoute(const FSlateFontInfo& BodyFont, const FSlateFontInfo& HeadingFont);
	TSharedPtr<SButton> NavigationTarget(int32 Step, int32 UserIndex) const;
	void FocusCurrentPage();
	void PanRoute(float Delta);
	UFUNCTION()
	void HandleLoadingFinished(bool bSuccess);
	FReply TogglePage();
	FReply ChooseOption(int32 Index);

	UPROPERTY(Transient)
	TObjectPtr<UFont> MenuFont;

	FName EndingID;
	TSharedPtr<SButton> BackButton;
	TSharedPtr<SScrollBox> RouteScrollBox;
	TArray<TSharedPtr<SButton>> OptionButtons;
	bool bShowingOptions = false;
	bool bLeaving = false;
	bool bRetryFailed = false;
	bool bRetryRequested = false;
};
