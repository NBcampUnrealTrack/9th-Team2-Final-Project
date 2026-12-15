#include "UI/LCOPhoneMenuWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOSaveSlotsWidget.h"
#include "UI/LCOPhoneOverlayWidget.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Interaction/LCOPhone.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "Save/LCOSaveManager.h"
#include "Story/LCOStoryIDs.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCODialogueSubsystem.h"

namespace
{
	void SetPhoneButtonText(UWidget* Widget, const FText& Text)
	{
		if (UTextBlock* TextBlock = Cast<UTextBlock>(Widget)) TextBlock->SetText(Text);
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				SetPhoneButtonText(Panel->GetChildAt(Index), Text);
			}
		}
	}
}

void ULCOPhoneMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);

	// The legacy save option has a fixed-height wrapper in the phone Blueprint.
	// Collapse the wrapper so the hang-up option takes its place.
	for (const FName RowName : { FName(TEXT("RowStack_Save")), FName(TEXT("Row_Save")) })
	{
		if (UWidget* Row = GetWidgetFromName(RowName)) Row->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (Btn_Call) Btn_Call->OnClicked.AddDynamic(this, &ThisClass::HandleCallClicked);
	if (Btn_Cancel) Btn_Cancel->OnClicked.AddDynamic(this, &ThisClass::HandleCancelClicked);
}

void ULCOPhoneMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 키보드 이동이 이 창 밖(뒤에 있는 다른 위젯·게임 화면)으로 나가지 않게 네 방향 모두 막음
	// (Stop 경계: 다음 포커스 후보를 이 위젯 안쪽으로만 찾음. 안쪽에 더 갈 곳이 없으면 제자리)
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	RefreshMenuTexts();
}

void ULCOPhoneMenuWidget::HandleLanguageChanged(FName Language)
{
	RefreshMenuTexts();
}

void ULCOPhoneMenuWidget::RefreshMenuTexts()
{
	LCOControlHints::RefreshMenuSelectKeycap(this);
	if (UTextBlock* BackKeycap = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_Keycap_Esc"))))
	{
		BackKeycap->SetText(LCOControlHints::UsesGamepad(this)
			? LCOControlHints::GetGamepadActionLabel(this, TEXT("PadBack"))
			: FText::AsCultureInvariant(TEXT("Esc")));
		ULCOGamepadGlyph::SyncTextBlock(BackKeycap);
	}
	if (Txt_MenuTitle)
	{
		Txt_MenuTitle->SetText(ResolveFeedbackText(TEXT("PHONE_TITLE"),
			NSLOCTEXT("LCOPhoneMenu", "Title", "전화기")));
	}
	SetPhoneButtonText(Btn_Call, ResolveFeedbackText(TEXT("PHONE_CALL_OFFICE"),
		NSLOCTEXT("LCOPhoneMenu", "CallOffice", "회사에 전화한다")));
	if (Btn_Save) Btn_Save->SetVisibility(ESlateVisibility::Collapsed);
	SetPhoneButtonText(Btn_Cancel, ResolveFeedbackText(TEXT("PHONE_HANG_UP"),
		NSLOCTEXT("LCOPhoneMenu", "HangUp", "수화기 내려놓기")));
	OriginalDescription = ResolveFeedbackText(TEXT("PHONE_DESCRIPTION"),
		NSLOCTEXT("LCOPhoneMenu", "Description", "평범한 전화기다."));
	// Keep report/save/rest text intact when the language changes during that sequence.
	if (Txt_Description && !IsSaveFeedbackActive() && !bWaitingForCall)
	{
		Txt_Description->SetText(OriginalDescription);
	}
}

bool ULCOPhoneMenuWidget::OpenPhoneMenu(ALCOPhone* InPhone)
{
	return OpenPhoneMenuInternal(InPhone, false);
}

bool ULCOPhoneMenuWidget::OpenPhoneMenuInternal(ALCOPhone* InPhone, bool bForReport)
{
	if (bMenuActive)
	{
		return Phone.Get() == InPhone;
	}

	APlayerController* PC = GetOwningPlayer();
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	if (!IsValid(InPhone) || (!bForReport && !InPhone->IsMenuOpen()) || !PC || !PC->IsLocalPlayerController()
		|| PC->bShowMouseCursor || (LCOPC && LCOPC->IsInUIMode()) || UGameplayStatics::IsGamePaused(this)
		|| !Btn_Call || !Btn_Cancel)
	{
		// 실패한 생성 요청의 전화기 잠금 해제는 BP 호출자가 담당한다.
		UE_LOG(LogTemp, Warning, TEXT("[LCOPhoneMenu] Cannot open: check phone, owning player, buttons and active UI"));
		return false;
	}

	Phone = InPhone;
	ResetSaveFeedback();
	RefreshMenuTexts();
	if (Txt_Description)
	{
		OriginalDescription = Txt_Description->GetText();
	}
	OriginalFeedbackVisibility.Reset();
	UWidget* FeedbackWidgets[] = { Border_Choices, Border_PhoneChoices, Border_Dialogue, Btn_Call, Btn_Save, Btn_Cancel, Txt_MenuTitle, Txt_Description };
	for (UWidget* Widget : FeedbackWidgets)
	{
		if (Widget) OriginalFeedbackVisibility.Emplace(Widget, Widget->GetVisibility());
	}
	bMenuActive = true;
	bPreviousShowMouseCursor = PC->bShowMouseCursor;
	if (!PC->IsMoveInputIgnored())
	{
		PC->SetIgnoreMoveInput(true);
		bMoveInputBlockedByThisWidget = true;
	}
	if (!PC->IsLookInputIgnored())
	{
		PC->SetIgnoreLookInput(true);
		bLookInputBlockedByThisWidget = true;
	}

	AddToViewport(ViewportZOrder);
	NotifyPromptVisibility(true);
	RefreshButtonStates();

	// Keep unhandled menu keys (O) available to the controller's existing options binding.
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetWidgetToFocus(TakeWidget());
	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(true);
	// 열자마자 방향키 / Enter로 고를 수 있도록 누를 수 있는 첫 버튼에 포커스 (Esc는 이 창의 PreviewKeyDown이 받음)
	// 위 SetInputMode의 루트 포커스가 이번 입력 처리 뒤에 적용되므로 다음 프레임에 한 번 더
	FocusFirstAvailableButton();
	FocusFirstAvailableButtonNextTick();
	return true;
}

void ULCOPhoneMenuWidget::FocusFirstAvailableButtonNextTick()
{
	ClearFocusTicker();

	TWeakObjectPtr<ULCOPhoneMenuWidget> WeakThis(this);
	FocusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (ULCOPhoneMenuWidget* Self = WeakThis.Get())
		{
			Self->FocusTickerHandle.Reset();
			// 그 사이 통화 / 보고로 넘어갔거나 닫혔으면 건드리지 않음
			if (Self->bMenuActive && Self->IsInViewport() && !Self->bWaitingForCall && !Self->IsSaveFeedbackActive())
			{
				Self->FocusFirstAvailableButton();
			}
		}
		return false;
	}));
}

void ULCOPhoneMenuWidget::ClearFocusTicker()
{
	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
		FocusTickerHandle.Reset();
	}
}

void ULCOPhoneMenuWidget::FocusFirstAvailableButton()
{
	UButton* Candidates[] = { Btn_Call, Btn_Cancel };
	for (UButton* Candidate : Candidates)
	{
		if (Candidate && Candidate->IsVisible() && Candidate->GetIsEnabled())
		{
			Candidate->SetKeyboardFocus();
			return;
		}
	}

	SetKeyboardFocus();
}

void ULCOPhoneMenuWidget::RefreshFocusFrames()
{
	auto ApplyFrame = [](UWidget* Frame, const UButton* Button)
	{
		if (!Frame)
		{
			return;
		}

		const bool bShow = Button && Button->IsVisible() && Button->HasKeyboardFocus() && !Button->IsHovered();
		const ESlateVisibility NewVisibility = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		if (Frame->GetVisibility() != NewVisibility)
		{
			Frame->SetVisibility(NewVisibility);
		}
	};

	ApplyFrame(Img_CallFocus, Btn_Call);
	ApplyFrame(Img_SaveFocus, Btn_Save);
	ApplyFrame(Img_CancelFocus, Btn_Cancel);
}

void ULCOPhoneMenuWidget::DismissPhoneMenu()
{
	// SaveAtPhone은 결과를 받기 전에 OnMenuClosed를 호출하므로 설명창을 유지한다.
	if (!bMenuActive || bWaitingForCall || IsSaveFeedbackActive())
	{
		return;
	}

	// RemoveFromParent의 NativeDestruct에서 전화기 CloseMenu를 호출하지 않도록 먼저 해제한다.
	bMenuActive = false;
	ClearFocusTicker();
	Phone.Reset();
	RestoreInput();
	NotifyPromptVisibility(false);
	if (IsInViewport()) RemoveFromParent();
}

void ULCOPhoneMenuWidget::ClosePhoneMenu()
{
	const bool bWasReporting = bWaitingForReport || (!bSaveBeforeFirstCall && IsSaveFeedbackActive());
	const TWeakObjectPtr<ULCODialogueSubsystem> WaitingDialogue(SaveSlotsWidget ? ReportDialogueSubsystem.Get() : nullptr);
	if (SaveSlotsWidget) SaveSlotsWidget->RemoveFromParent();
	SaveSlotsWidget = nullptr;
	TWeakObjectPtr<ALCOPhone> PhoneToClose = Phone;
	ClearCallTracking();
	ResetSaveFeedback();
	DismissPhoneMenu();
	if (ALCOPhone* PhoneActor = PhoneToClose.Get())
	{
		PhoneActor->CloseMenu();
	}
	if (ULCODialogueSubsystem* Dialogue = WaitingDialogue.Get()) Dialogue->ResumeExternalInput(this, true);
	if (bWasReporting)
	{
		if (ULCOPhotoQuestSubsystem* Photos = ULCOPhotoQuestSubsystem::Get(this)) Photos->SetReportRewardDeferred(false);
	}
}

void ULCOPhoneMenuWidget::NativeDestruct()
{
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	// BP가 직접 RemoveFromParent한 경우에도 전화기의 메뉴 상태를 해제한다.
	ClosePhoneMenu();
	ClearFocusTicker();
	Super::NativeDestruct();
}

void ULCOPhoneMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bMenuActive)
	{
		// 외부 종료의 즉시 알림이 없으므로 표시 중 Tick에서 보완한다.
		if (!Phone.IsValid())
		{
			ClosePhoneMenu();
			return;
		}
		if (!Phone->IsMenuOpen() && !bWaitingForCall && !SaveSlotsWidget && !IsSaveFeedbackActive())
		{
			DismissPhoneMenu();
			return;
		}
		RefreshButtonStates();
		RefreshFocusFrames();
	}
}

FReply ULCOPhoneMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bMenuActive && IsSaveFeedbackActive())
	{
		if (ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InKeyEvent.GetKey()))
		{
			// 저장 중 입력과 길게 누른 키의 반복 입력은 결과 확인으로 사용하지 않는다.
			if (bShowingSaveResult && !InKeyEvent.IsRepeat()) FinishSaveFeedback();
			return FReply::Handled();
		}
		// 저장 결과는 F/클릭으로만 확인한다. 대기 중 Escape로 닫지 않는다.
		if (InKeyEvent.GetKey() == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey())) return FReply::Handled();
	}
	if (bMenuActive && (InKeyEvent.GetKey() == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey())))
	{
		if (!InKeyEvent.IsRepeat()) ClosePhoneMenu();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOPhoneMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bMenuActive && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		if (!IsSaveFeedbackActive()) ClosePhoneMenu();
		return FReply::Handled();
	}
	if (bMenuActive && IsSaveFeedbackActive() && ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		if (bShowingSaveResult) FinishSaveFeedback();
		// 저장 중에는 클릭을 소비한다. 저장 버튼을 선택한 MouseUp으로 결과를 닫지 않는다.
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void ULCOPhoneMenuWidget::RefreshButtonStates()
{
	const ALCOPhone* PhoneActor = Phone.Get();
	const bool bAvailable = bMenuActive && !bSaveBeforeFirstCall && !SaveSlotsWidget && !IsSaveFeedbackActive() && PhoneActor && PhoneActor->IsMenuOpen() && !PhoneActor->IsInCall();
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	const bool bFirstCall = Dialogue && !Dialogue->HasCompletedWorkSeniorCall();
	if (Btn_Call) Btn_Call->SetIsEnabled(bAvailable && Dialogue && PhoneActor->CanSave() && (!bFirstCall || PhoneActor->CanCall()));
	if (Btn_Cancel) Btn_Cancel->SetIsEnabled(bMenuActive && !IsSaveFeedbackActive());
}

void ULCOPhoneMenuWidget::HandleCallClicked()
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (Dialogue && Dialogue->HasCompletedWorkSeniorCall())
	{
		HandleReportClicked();
		return;
	}
	if (!Dialogue || !bMenuActive || bWaitingForCall || bSaveBeforeFirstCall || SaveSlotsWidget || IsSaveFeedbackActive()
		|| !Phone.IsValid() || !Phone->IsMenuOpen() || !Phone->CanCall() || !Phone->CanSave())
	{
		return;
	}
	bSaveBeforeFirstCall = true;
	SetVisibility(ESlateVisibility::Collapsed);
	constexpr float FirstCallFadeSeconds = 0.4f;
	OpenSavePresentation(FirstCallFadeSeconds);
	if (UWorld* World = GetWorld(); SavePresentationOverlay && World)
	{
		World->GetTimerManager().SetTimer(FirstCallFadeTimerHandle, this, &ThisClass::FinishFirstCallFade, FirstCallFadeSeconds, false);
	}
	else
	{
		FinishFirstCallFade();
	}
}

void ULCOPhoneMenuWidget::FinishFirstCallFade()
{
	if (SavePresentationOverlay) SavePresentationOverlay->BeginFadeToBlack(0.f);
	if (!bMenuActive || !Phone.IsValid() || !Phone->IsMenuOpen() || !OpenSaveSlots()) ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::BeginFirstCall()
{
	TWeakObjectPtr<ALCOPhone> PhoneToCall = Phone;
	if (!bMenuActive || bWaitingForCall || !PhoneToCall.IsValid() || !PhoneToCall->IsMenuOpen())
	{
		ClosePhoneMenu();
		return;
	}
	// Keep this instance alive but invisible until its own call finishes.
	bWaitingForCall = true;
	bReportQueued = false;
	PhoneToCall->OnCallFinishedDelegate.AddUniqueDynamic(this, &ThisClass::HandleCallFinished);
	RestoreInput();
	NotifyPromptVisibility(false);
	SetVisibility(ESlateVisibility::Collapsed);
	if (!PhoneToCall->StartCall()) ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::HandleCallFinished(ALCOPhone* InPhone, AActor* Caller, bool bCompletedNormally)
{
	// The first call completes its story progression after the pre-call save.
	if (bWaitingForCall && !bWaitingForReport && Phone.Get() == InPhone) ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::HandleReportClicked()
{
	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (!bMenuActive || bWaitingForCall || IsSaveFeedbackActive() || !Phone.IsValid()
		|| !Phone->IsMenuOpen() || Phone->IsInCall() || !Phone->CanSave()
		|| !Dialogue || !Dialogue->HasCompletedWorkSeniorCall()) return;
	bWaitingForCall = true;
	bWaitingForReport = true;
	ReportDialogueSubsystem = Dialogue;
	if (ULCOPhotoQuestSubsystem* Photos = ULCOPhotoQuestSubsystem::Get(this)) Photos->SetReportRewardDeferred(true);
	ReportSaveSlot = INDEX_NONE;
	Dialogue->OnDialogueNodeConfirmed.AddUniqueDynamic(this, &ThisClass::HandleReportNodeConfirmed);
	Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleReportFinished);
	// Keep the menu instance alive through the report and the subsequent save result.
	RestoreInput();
	NotifyPromptVisibility(false);
	SetVisibility(ESlateVisibility::Collapsed);
	if (!Dialogue->StartDialogue(TEXT("WorkSenior"), TEXT("REPORT_001"), GetOwningPlayerPawn())) ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::HandleReportFinished(FName DialogueID, bool bCompletedNormally)
{
	if (!bWaitingForReport || bReportQueued || DialogueID != FName(TEXT("WorkSenior"))) return;
	if (!bCompletedNormally || ReportSaveSlot == INDEX_NONE || !GetWorld() || UGameplayStatics::IsGamePaused(this))
	{
		ClosePhoneMenu();
		return;
	}
	OpenSavePresentation();
	bReportQueued = true;
	CompletedCallTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::HandleCompletedCall);
}

void ULCOPhoneMenuWidget::OpenSavePresentation(float FadeInSeconds)
{
	APlayerController* PC = GetOwningPlayer();
	if (PC) PC->SetShowMouseCursor(false);
	if (SavePresentationOverlay) return;
	SavePresentationOverlay = CreateWidget<ULCOPhoneOverlayWidget>(PC);
	if (SavePresentationOverlay)
	{
		SavePresentationOverlay->ConfigureFade();
		SavePresentationOverlay->BeginFadeToBlack(FadeInSeconds);
		SavePresentationOverlay->AddToViewport(80);
	}
}

void ULCOPhoneMenuWidget::ClearCallTracking()
{
	if (ULCODialogueSubsystem* Dialogue = ReportDialogueSubsystem.Get())
	{
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleReportFinished);
		Dialogue->OnDialogueNodeConfirmed.RemoveDynamic(this, &ThisClass::HandleReportNodeConfirmed);
	}
	ReportDialogueSubsystem.Reset();
	ReportSaveSlot = INDEX_NONE;
	bWaitingForReport = false;
	if (ALCOPhone* PhoneActor = Phone.Get())
	{
		PhoneActor->OnCallFinishedDelegate.RemoveDynamic(this, &ThisClass::HandleCallFinished);
	}
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(CompletedCallTimerHandle);
	bWaitingForCall = false;
	bReportQueued = false;
}

void ULCOPhoneMenuWidget::HandleCompletedCall()
{
	if (!bWaitingForCall || !bReportQueued) return;
	if (!Phone.IsValid() || Phone->IsInCall() || UGameplayStatics::IsGamePaused(this))
	{
		ClosePhoneMenu();
		return;
	}
	const int32 SelectedSlot = ReportSaveSlot;
	ClearCallTracking();
	if (SelectedSlot == INDEX_NONE)
	{
		ClosePhoneMenu();
		return;
	}
	CommitPhoneSave(SelectedSlot);
}

void ULCOPhoneMenuWidget::CommitPhoneSave(int32 SlotIndex)
{
	bWaitingForSaveResult = true;
	bHasReceivedSaveResult = false;
	bPendingSaveSuccess = false;
	// The dialogue has released its locks. Hold gameplay input until the picker or save result closes.
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (!PC->IsMoveInputIgnored())
		{
			PC->SetIgnoreMoveInput(true);
			bMoveInputBlockedByThisWidget = true;
		}
		if (!PC->IsLookInputIgnored())
		{
			PC->SetIgnoreLookInput(true);
			bLookInputBlockedByThisWidget = true;
		}
	}
	ULCOSaveManager* SaveManager = GetGameInstance()->GetSubsystem<ULCOSaveManager>();
	if (!SaveManager || !Phone->CanSave())
	{
		ShowSaveResult(false);
		return;
	}
	ObservedSaveManager = SaveManager;
	SaveManager->OnSaveFinished.AddUniqueDynamic(this, &ThisClass::HandleExistingSaveFinished);
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCOObjectiveGuideSubsystem* Guide = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	const bool bCompletingTrailReport = !bSaveBeforeFirstCall && Guide
		&& Guide->GetCurrentObjectiveKeys().FindRef(ELCOObjectiveTrack::Main) == LCOStoryIDs::ReportAfterTrailObjective;
	const FName SavedFlag = bCompletingTrailReport ? LCOStoryIDs::ReportedAfterTrailFlag : NAME_None;
	const bool bRequested = bSaveBeforeFirstCall ? Phone->SaveBeforeCallInSlot(SlotIndex) : Phone->SaveAtPhoneInSlot(SlotIndex, SavedFlag);
	if (!bRequested && !bHasReceivedSaveResult) HandleExistingSaveFinished(false);
}

void ULCOPhoneMenuWidget::HandleReportNodeConfirmed(FName DialogueID, FName NodeID)
{
	if (!bWaitingForReport || SaveSlotsWidget || DialogueID != FName(TEXT("WorkSenior"))
		|| (NodeID != FName(TEXT("REPORT_002")) && NodeID != FName(TEXT("REPORT_002_PHOTOS"))) || !Phone.IsValid()) return;
	ULCODialogueSubsystem* Dialogue = ReportDialogueSubsystem.Get();
	if (Dialogue && Dialogue->WaitForExternalInput(this, DialogueID, NodeID) && !OpenSaveSlots())
	{
		Dialogue->ResumeExternalInput(this, true);
	}
}

bool ULCOPhoneMenuWidget::OpenSaveSlots()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC) return false;
	SaveSlotsWidget = CreateWidget<ULCOSaveSlotsWidget>(PC, ULCOSaveSlotsWidget::StaticClass());
	if (!SaveSlotsWidget) return false;
	SaveSlotsWidget->OnClosed.BindUObject(this, &ThisClass::CancelPhoneSaveSelection);
	SaveSlotsWidget->OnSlotChosen.BindUObject(this, &ThisClass::SelectPhoneSaveSlot);
	SaveSlotsWidget->CanWrite.BindWeakLambda(this, [this]() { return Phone.IsValid() && Phone->CanSave(); });
	NotifyPromptVisibility(true);
	SaveSlotsWidget->Open(true, 90);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(SaveSlotsWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(true);
	return true;
}

bool ULCOPhoneMenuWidget::SelectPhoneSaveSlot(int32 SlotIndex)
{
	if (!SaveSlotsWidget || !Phone.IsValid() || !Phone->CanSave()) return false;
	SaveSlotsWidget->RemoveFromParent();
	SaveSlotsWidget = nullptr;
	NotifyPromptVisibility(false);
	if (bSaveBeforeFirstCall)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		OpenSavePresentation();
		CommitPhoneSave(SlotIndex);
	}
	else
	{
		ReportSaveSlot = SlotIndex;
		if (ULCODialogueSubsystem* Dialogue = ReportDialogueSubsystem.Get()) Dialogue->ResumeExternalInput(this);
	}
	return true;
}

void ULCOPhoneMenuWidget::CancelPhoneSaveSelection()
{
	ReportSaveSlot = INDEX_NONE;
	SaveSlotsWidget = nullptr;
	NotifyPromptVisibility(false);
	if (bSaveBeforeFirstCall) ClosePhoneMenu();
	else if (ULCODialogueSubsystem* Dialogue = ReportDialogueSubsystem.Get()) Dialogue->ResumeExternalInput(this, true);
}

void ULCOPhoneMenuWidget::HandleExistingSaveFinished(bool bSuccess)
{
	if (ULCOSaveManager* SaveManager = ObservedSaveManager.Get())
	{
		SaveManager->OnSaveFinished.RemoveDynamic(this, &ThisClass::HandleExistingSaveFinished);
	}
	ObservedSaveManager.Reset();
	ShowSaveResult(bSuccess);
}

void ULCOPhoneMenuWidget::ShowSaveResult(bool bSuccess)
{
	if (bMenuActive && bWaitingForSaveResult && !Phone.IsValid())
	{
		ClosePhoneMenu();
		return;
	}
	// 중복 결과와 취소/파괴 이후 도착한 결과는 무시한다.
	if (!bMenuActive || !bWaitingForSaveResult || bHasReceivedSaveResult || !Phone.IsValid() || !IsInViewport())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPhoneMenu] Ignored save result: Widget=%s Active=%d Waiting=%d. Forward OnGameSaved to the instance that requested this save"),
			*GetPathName(), bMenuActive, bWaitingForSaveResult);
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("[LCOPhoneMenu] Save result: Widget=%s Phone=%s Success=%d"), *GetPathName(), *GetNameSafe(Phone.Get()), bSuccess);
	bHasReceivedSaveResult = true;
	bPendingSaveSuccess = bSuccess;
	TryShowSaveResult();
}

void ULCOPhoneMenuWidget::TryShowSaveResult()
{
	if (!bMenuActive || !bWaitingForSaveResult || !bHasReceivedSaveResult
		|| !Phone.IsValid() || !IsInViewport()) return;
	if (bPendingSaveSuccess)
	{
		if (UWorld* World = GetWorld(); SavePresentationOverlay && World)
		{
			SavePresentationOverlay->ShowSaveSuccess(bSaveBeforeFirstCall);
			World->GetTimerManager().SetTimer(SaveReturnTimerHandle, this, &ThisClass::FinishSuccessfulSave,
				ULCOPhoneOverlayWidget::SaveSuccessDuration, false);
		}
		else FinishSuccessfulSave();
		return;
	}
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SavePendingAnimationTimerHandle);
	bWaitingForSaveResult = false;
	bShowingSaveResult = true;
	if (SavePresentationOverlay) SavePresentationOverlay->RemoveFromParent();
	SavePresentationOverlay = nullptr;
	if (Txt_Description)
	{
		Txt_Description->SetVisibility(ESlateVisibility::Visible);
		Txt_Description->SetText(bSaveBeforeFirstCall
			? ResolveFeedbackText(TEXT("PHONE_SAVE_BEFORE_CALL_FAILED"), NSLOCTEXT("LCOPhoneMenu", "SaveBeforeCallFailed", "저장하지 못했다. 다시 시도해야겠다."))
			: ResolveFeedbackText(TEXT("PHONE_SAVE_FAILED"), NSLOCTEXT("LCOPhoneMenu", "SaveFailed", "회사에 보고하지 못했다. 다시 시도해야겠다.")));
	}
	// Only failure is allowed to reveal the phone UI and acquire UI focus again.
	ApplySaveFeedbackLayout();
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(InputMode);
		PC->SetShowMouseCursor(true);
	}
	NotifyPromptVisibility(true);
	RefreshButtonStates();
}

void ULCOPhoneMenuWidget::FinishSaveFeedback()
{
	if (bMenuActive && bShowingSaveResult) ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::FinishSuccessfulSave()
{
	if (!bSaveBeforeFirstCall)
	{
		ClosePhoneMenu();
		return;
	}
	ResetSaveFeedback();
	BeginFirstCall();
}

void ULCOPhoneMenuWidget::ResetSaveFeedback()
{
	if (ULCOSaveManager* SaveManager = ObservedSaveManager.Get())
	{
		SaveManager->OnSaveFinished.RemoveDynamic(this, &ThisClass::HandleExistingSaveFinished);
	}
	ObservedSaveManager.Reset();
	if (SavePresentationOverlay) SavePresentationOverlay->RemoveFromParent();
	SavePresentationOverlay = nullptr;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SavePendingAnimationTimerHandle);
		World->GetTimerManager().ClearTimer(SaveReturnTimerHandle);
		World->GetTimerManager().ClearTimer(FirstCallFadeTimerHandle);
	}
	if (Border_ReportFade)
	{
		Border_ReportFade->SetRenderOpacity(0.f);
		Border_ReportFade->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (IsSaveFeedbackActive())
	{
		if (Txt_Description) Txt_Description->SetText(OriginalDescription);
		for (const auto& Entry : OriginalFeedbackVisibility)
		{
			if (UWidget* Widget = Entry.Key.Get()) Widget->SetVisibility(Entry.Value);
		}
	}
	bSaveBeforeFirstCall = false;
	bWaitingForSaveResult = false;
	bShowingSaveResult = false;
	bHasReceivedSaveResult = false;
	bPendingSaveSuccess = false;
	SavePendingAnimationIndex = 0;
}

void ULCOPhoneMenuWidget::AdvanceSavePendingAnimation()
{
	if (!bMenuActive || !bWaitingForSaveResult || !Phone.IsValid() || !IsInViewport()) return;
	SavePendingAnimationIndex = (SavePendingAnimationIndex + 1) % 3;
	RefreshSavePendingText();
}

void ULCOPhoneMenuWidget::RefreshSavePendingText()
{
	if (!Txt_Description || !bWaitingForSaveResult) return;
	switch (SavePendingAnimationIndex)
	{
	case 1:
		Txt_Description->SetText(ResolveFeedbackText(TEXT("PHONE_SAVE_PENDING_TWO_DOTS"),
			NSLOCTEXT("LCOPhoneMenu", "SavePendingTwoDots", "보고 중..")));
		break;
	case 2:
		Txt_Description->SetText(ResolveFeedbackText(TEXT("PHONE_SAVE_PENDING"),
			NSLOCTEXT("LCOPhoneMenu", "SavePending", "보고 중...")));
		break;
	default:
		Txt_Description->SetText(ResolveFeedbackText(TEXT("PHONE_SAVE_PENDING_ONE_DOT"),
			NSLOCTEXT("LCOPhoneMenu", "SavePendingOneDot", "보고 중.")));
		break;
	}
}

void ULCOPhoneMenuWidget::ApplySaveFeedbackLayout()
{
	if (Border_Choices) Border_Choices->SetVisibility(ESlateVisibility::Collapsed);
	if (Border_PhoneChoices) Border_PhoneChoices->SetVisibility(ESlateVisibility::Collapsed);
	// Border가 아직 이름으로 바인딩되지 않은 WBP에서도 선택 버튼은 숨긴다.
	if (Btn_Call) Btn_Call->SetVisibility(ESlateVisibility::Collapsed);
	if (Btn_Save) Btn_Save->SetVisibility(ESlateVisibility::Collapsed);
	if (Btn_Cancel) Btn_Cancel->SetVisibility(ESlateVisibility::Collapsed);
	if (Border_Dialogue) Border_Dialogue->SetVisibility(ESlateVisibility::Visible);
	if (Txt_MenuTitle) Txt_MenuTitle->SetVisibility(ESlateVisibility::Visible);
	if (Txt_Description) Txt_Description->SetVisibility(ESlateVisibility::Visible);
	SetVisibility(ESlateVisibility::Visible);
	// 선택 버튼이 숨겨지면서 포커스를 잃어도 F/클릭을 이 위젯에서 받는다.
	SetKeyboardFocus();
}

FText ULCOPhoneMenuWidget::ResolveFeedbackText(FName Key, const FText& Fallback) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Localization)
	{
		const FText Text = Localization->GetUIText(Key);
		if (!Text.IsEmpty() && Text.ToString() != Key.ToString()) return Text;
	}
	return Fallback;
}

void ULCOPhoneMenuWidget::HandleCancelClicked()
{
	ClosePhoneMenu();
}

void ULCOPhoneMenuWidget::RestoreInput()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	if (bMoveInputBlockedByThisWidget)
	{
		PC->SetIgnoreMoveInput(false);
		bMoveInputBlockedByThisWidget = false;
	}
	if (bLookInputBlockedByThisWidget)
	{
		PC->SetIgnoreLookInput(false);
		bLookInputBlockedByThisWidget = false;
	}

	// 다른 UI가 입력을 가져갔다면 해당 입력 모드를 덮어쓰지 않는다.
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	if (!(LCOPC && (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsDialogueLogOpen()))
		&& !UGameplayStatics::IsGamePaused(this))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		ULCODialogueSubsystem::ReapplyActiveDialogueInput(PC);
	}
}

void ULCOPhoneMenuWidget::NotifyPromptVisibility(bool bVisible)
{
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* Prompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			Prompt->NotifyBlockingWidgetVisibilityChanged(this, bVisible);
		}
	}
}
