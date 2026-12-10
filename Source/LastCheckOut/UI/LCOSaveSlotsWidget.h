#pragma once

#include "Blueprint/UserWidget.h"
#include "LCOSaveSlotsWidget.generated.h"

class SButton;
class UFont;
class ULCOSaveManager;

UCLASS()
class LASTCHECKOUT_API ULCOSaveSlotsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(bool bForSaving, int32 ZOrder);
	void OpenForDeletion(int32 ZOrder);
	FSimpleDelegate OnClosed;
	TDelegate<bool(int32)> OnSlotChosen;
	TDelegate<bool()> CanWrite;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& DefaultReply) override;

private:
	struct FSlot
	{
		FText Heading;
		FText Details;
		bool bOccupied = false;
		bool bReadable = false;
	};

	ULCOSaveManager* GetSaveManager() const;
	void RefreshSlots();
	void FocusSlots();
	void ShowConfirmation();
	void FocusButton(const TSharedPtr<SButton>& Button) const;
	TSharedPtr<SButton> FindNavigationTarget(EUINavigation Direction, int32 UserIndex) const;
	void QueueFocusRefresh();
	void RequestBack();
	void Close();
	void FocusSafeChoice();
	FReply KeepChoosingSlot();
	FReply ConfirmModalAction();
	FText GetModalQuestion() const;
	FText GetModalActionLabel() const;
	FReply ChooseSlot(int32 SlotIndex);
	FReply WriteSlot(int32 SlotIndex);
	bool IsSlotEnabled(int32 SlotIndex) const;
	FText Text(FName Key, const FText& Fallback) const;
	UPROPERTY(Transient)
	TObjectPtr<UFont> SlotFont;
	TArray<FSlot> Slots;
	TArray<TSharedPtr<SButton>> Buttons;
	TSharedPtr<SButton> BackButton;
	TSharedPtr<SButton> KeepChoosingButton;
	TSharedPtr<SButton> ConfirmButton;
	int32 LastSelectedSlot = INDEX_NONE;
	FText Status;
	int32 PendingOverwrite = INDEX_NONE;
	bool bSaveMode = false;
	bool bShowingConfirmation = false;
	bool bDeleteMode = false;
	int32 DeleteSlot = INDEX_NONE;
	int32 DeleteConfirmationStep = 0;
	double DeleteConfirmAfter = 0.0;
};
