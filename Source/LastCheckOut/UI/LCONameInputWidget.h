#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "LCONameInputWidget.generated.h"

class UFont;
class SButton;
class SLCONameEditableText;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCONameConfirmed);

// Native modal: no widget Blueprint or asset changes are required.
UCLASS()
class LASTCHECKOUT_API ULCONameInputWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Called after AddToViewport, when Slate can resolve the editor focus path.
	void FocusNameInput();

	UPROPERTY(BlueprintAssignable, Category = "LCO|PlayerName")
	FOnLCONameConfirmed OnNameConfirmed;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	FText GetUIText(FName Key) const;
	FText GetConfirmationQuestion() const;
	FText GetCancelKeycap() const;
	EVisibility GetInputVisibility() const;
	EVisibility GetConfirmationVisibility() const;
	FReply ConfirmName();
	FReply AcceptName();
	FReply ReturnToInput();
	void ShowNameConfirmation(const FString& Name = FString());
	void FinishName(const FString& Name);
	void FocusConfirmationChoice();
	void RestoreModalFocus();
	bool IsOpeningInputBlocked() const;

	UPROPERTY(Transient)
	TObjectPtr<UFont> NameFont;

	TSharedPtr<SLCONameEditableText> NameEditor;
	TSharedPtr<SButton> ConfirmYesButton;
	TSharedPtr<SButton> ConfirmNoButton;
	TWeakPtr<SWidget> PreviousFocus;
	FSlateBrush InputBrush;
	FSlateBrush KeycapBrush;
	FEditableTextStyle NameEditorStyle;
	FString PendingName;
	double InputAcceptTime = 0.0;
	bool bInitialFocusPending = false;
	bool bAskingConfirmation = false;
	bool bConfirmYesSelected = true;
	bool bCompleted = false;
	bool bModalInputApplied = false;
	bool bPreviousCursor = false;
};
