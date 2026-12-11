#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "LCOPhoneMenuWidget.generated.h"

class ALCOPhone;
class UButton;
class UBorder;
class UTextBlock;
class ULCOSaveManager;
class ULCODialogueSubsystem;
class ULCOPhoneOverlayWidget;

// OnMenuRequestedDelegate의 Phone을 전달한다. 위젯 생성은 BP에서 담당한다.
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOPhoneMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 상호작용한 플레이어를 OwningPlayer로 지정한 뒤 호출한다. 초기화와 화면 표시를 함께 처리한다.
	// 다른 UI/대화 또는 일시정지 중에는 열지 않는다.
	UFUNCTION(BlueprintCallable, Category = "LCO|PhoneMenu")
	bool OpenPhoneMenu(ALCOPhone* InPhone);

	// 취소: UI 정리 후 전화기의 CloseMenu를 호출한다.
	UFUNCTION(BlueprintCallable, Category = "LCO|PhoneMenu")
	void ClosePhoneMenu();

	// UI만 정리한다. BP_TestPhone의 OnMenuClosed에서 호출할 수 있다.
	// StartCall/SaveAtPhone 전에 사용하며 전화기의 메뉴 사용자 정보는 소비하지 않는다.
	UFUNCTION(BlueprintCallable, Category = "LCO|PhoneMenu")
	void DismissPhoneMenu();

	UFUNCTION(BlueprintCallable, Category = "LCO|PhoneMenu")
	void RefreshButtonStates();

	// BP_TestPhone.OnGameSaved의 실제 결과만 전달한다. 저장 반환값으로 성공을 추정하지 않는다.
	UFUNCTION(BlueprintCallable, Category = "LCO|PhoneMenu")
	void ShowSaveResult(bool bSuccess);

	UFUNCTION(BlueprintPure, Category = "LCO|PhoneMenu")
	bool IsSaveFeedbackActive() const { return bWaitingForSaveResult || bShowingSaveResult; }

	UFUNCTION(BlueprintPure, Category = "LCO|PhoneMenu")
	bool IsMenuActive() const { return bMenuActive; }

	// Lock pause from the initial darkening through the final return to gameplay.
	bool IsPauseBlockedByReport() const { return bMenuActive && (bWaitingForReport || bSaveBeforeFirstCall || SaveSlotsWidget || IsSaveFeedbackActive()); }

	UFUNCTION(BlueprintPure, Category = "LCO|PhoneMenu")
	ALCOPhone* GetPhone() const { return Phone.Get(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Call;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_Save;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Cancel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_Description;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_Choices;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_PhoneChoices;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_ReportFade;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_Dialogue;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_MenuTitle;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|PhoneMenu")
	int32 ViewportZOrder = 19;

	// 키보드 포커스 테두리 (선택사항, 버튼마다 하나). 포커스 && 마우스 안 올림일 때만 보임
	// (프로젝트 RenderFocusRule = Never라 엔진 점선 테두리가 없어서, 방향키로 어디 있는지 보이게)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_CallFocus;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_SaveFocus;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_CancelFocus;

private:
	// 열 때 첫 포커스: 누를 수 있는 첫 버튼 (전화 → 내려놓기), 없으면 창 자체
	void FocusFirstAvailableButton();

	// 다음 프레임에 첫 버튼 포커스를 다시 줌
	// (SetInputMode의 "루트 위젯 포커스"가 입력 처리 뒤에 적용되면서 바로 준 버튼 포커스를 덮어쓰기 때문)
	void FocusFirstAvailableButtonNextTick();
	void ClearFocusTicker();
	FTSTicker::FDelegateHandle FocusTickerHandle;

	// Img_*Focus 표시 갱신 (Tick에서)
	void RefreshFocusFrames();

	UFUNCTION()
	void HandleCallClicked();

	void BeginFirstCall();
	void FinishFirstCallFade();
	bool OpenSaveSlots();
	bool SelectPhoneSaveSlot(int32 SlotIndex);
	void CancelPhoneSaveSelection();
	void OpenSavePresentation(float FadeInSeconds = 0.f);
	void CommitPhoneSave(int32 SlotIndex);
	void FinishSuccessfulSave();
	int32 ReportSaveSlot = INDEX_NONE;
	UFUNCTION()
	void HandleReportNodeConfirmed(FName DialogueID, FName NodeID);
	UPROPERTY(Transient)
	TObjectPtr<class ULCOSaveSlotsWidget> SaveSlotsWidget;
	void HandleReportClicked();
	UFUNCTION()
	void HandleReportFinished(FName DialogueID, bool bCompletedNormally);
	TWeakObjectPtr<ULCODialogueSubsystem> ReportDialogueSubsystem;
	bool bWaitingForReport = false;
	bool OpenPhoneMenuInternal(ALCOPhone* InPhone, bool bForReport);
	void ClearCallTracking();
	void HandleCompletedCall();
	void RefreshMenuTexts();
	UFUNCTION()
	void HandleLanguageChanged(FName Language);
	UFUNCTION()
	void HandleCallFinished(ALCOPhone* InPhone, AActor* Caller, bool bCompletedNormally);
	UFUNCTION()
	void HandleExistingSaveFinished(bool bSuccess);

	UFUNCTION()
	void HandleCancelClicked();

	void RestoreInput();
	void NotifyPromptVisibility(bool bVisible);
	void FinishSaveFeedback();
	void ResetSaveFeedback();
	void TryShowSaveResult();
	void AdvanceSavePendingAnimation();
	void RefreshSavePendingText();
	void ApplySaveFeedbackLayout();
	FText ResolveFeedbackText(FName Key, const FText& Fallback) const;

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCOPhone> Phone;
	TWeakObjectPtr<ULCOSaveManager> ObservedSaveManager;

	bool bMenuActive = false;
	bool bWaitingForCall = false;
	bool bReportQueued = false;
	FTimerHandle CompletedCallTimerHandle;
	bool bPreviousShowMouseCursor = false;
	bool bMoveInputBlockedByThisWidget = false;
	bool bLookInputBlockedByThisWidget = false;
	bool bSaveBeforeFirstCall = false;
	bool bWaitingForSaveResult = false;
	bool bShowingSaveResult = false;
	bool bHasReceivedSaveResult = false;
	bool bPendingSaveSuccess = false;
	FTimerHandle SavePendingAnimationTimerHandle;
	FTimerHandle SaveReturnTimerHandle;
	FTimerHandle FirstCallFadeTimerHandle;
	UPROPERTY(Transient)
	TObjectPtr<ULCOPhoneOverlayWidget> SavePresentationOverlay;
	int32 SavePendingAnimationIndex = 0;
	FText OriginalDescription;
	TArray<TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>> OriginalFeedbackVisibility;
};
