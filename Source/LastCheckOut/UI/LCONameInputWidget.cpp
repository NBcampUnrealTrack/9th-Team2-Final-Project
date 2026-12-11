#include "UI/LCONameInputWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"

#include "Core/LCOGameSettingsSubsystem.h"
#include "Core/LCOPlayerNameSubsystem.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/LCODialogueSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// Use Slate's own IME context: never rewrite a partially composed Korean syllable.
class SLCONameEditableText final : public SEditableText
{
public:
	double InputAcceptTime = 0.0;

	FText GetCurrentText() const { return SlateEditableTextLayout.GetEditableText(); }

	bool IsComposing() const
	{
		return SlateEditableTextLayout.GetTextInputMethodContext()->IsComposing();
	}

	virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override
	{
		if (FPlatformTime::Seconds() < InputAcceptTime) return FReply::Handled();
		const TCHAR Ch = Event.GetCharacter();
		if (Ch == TEXT('{') || Ch == TEXT('}') || Ch == TEXT('|') || Ch == TEXT('<') || Ch == TEXT('>'))
		{
			return FReply::Handled();
		}
		return SEditableText::OnKeyChar(Geometry, Event);
	}

	bool CanConfirmFromKeyboard() const
	{
		const FString Current = GetCurrentText().ToString();
		return !IsComposing() && FPlatformTime::Seconds() >= ConfirmAfterEditTime
			&& Current == ULCOPlayerNameSubsystem::SanitizeName(Current, false);
	}

protected:
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override
	{
		SEditableText::Tick(Geometry, CurrentTime, DeltaTime);
		if (IsComposing())
		{
			DelayKeyboardConfirmation();
			return;
		}
		const FString Current = GetCurrentText().ToString();
		const FString Clean = ULCOPlayerNameSubsystem::SanitizeName(Current, false);
		if (Current != Clean)
		{
			DelayKeyboardConfirmation();
			SetText(FText::FromString(Clean));
		}
	}

private:
	void DelayKeyboardConfirmation()
	{
		// An Enter delivered while the IME finalizes or trims the field belongs to editing.
		ConfirmAfterEditTime = FPlatformTime::Seconds() + 0.15;
	}

	double ConfirmAfterEditTime = 0.0;
};

TSharedRef<SWidget> ULCONameInputWidget::RebuildWidget()
{
	NameFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FSlateFontInfo BodyFont = NameFont ? FSlateFontInfo(NameFont.Get(), 20) : FCoreStyle::GetDefaultFontStyle("Regular", 20);
	FSlateFontInfo TitleFont = BodyFont;
	TitleFont.Size = 31;
	FSlateFontInfo CapFont = BodyFont;
	CapFont.Size = 13;
	const FLinearColor Paper = LCOModalStyle::Text;

	InputBrush = LCOModalStyle::Outline(FLinearColor(0.f, 0.f, 0.f, 0.18f), LCOModalStyle::Line);
	KeycapBrush = LCOModalStyle::Outline(FLinearColor::Transparent, LCOModalStyle::Line);
	NameEditorStyle = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>(TEXT("NormalEditableText"));
	NameEditorStyle.SetFont(BodyFont).SetColorAndOpacity(Paper);

	const bool bGamepadHints = LCOControlHints::UsesGamepad(this);
	const FText ConfirmKey = bGamepadHints ? LCOControlHints::GetGamepadActionLabel(this, TEXT("PadConfirm"))
		: FText::AsCultureInvariant(TEXT("Enter"));
	auto Keycap = [&](const FText& Text, EVisibility KeycapVisibility = EVisibility::Visible) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(&KeycapBrush).Padding(FMargin(7.f, 3.f)).Visibility(KeycapVisibility)
			[ SNew(STextBlock).Text(Text).Font(CapFont).ColorAndOpacity(LCOModalStyle::MutedText) ];
	};

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[ SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Scrim) ]
		+ SOverlay::Slot().Padding(24.f)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(620.f)
				[
					SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.13f)).Padding(26.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 22.f)
						[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_TITLE"))).Font(TitleFont).ColorAndOpacity(Paper) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f)
						[
							SNew(SBox).HeightOverride(1.f)
							[SNew(SBorder).Padding(0.f).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SVerticalBox).Visibility_UObject(this, &ThisClass::GetInputVisibility)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
							[
								SNew(SBorder).BorderImage(&InputBrush).Padding(FMargin(14.f, 12.f))
								[
									SAssignNew(NameEditor, SLCONameEditableText).Style(&NameEditorStyle)
									.HintText_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_HINT")))
									.ClearKeyboardFocusOnCommit(false).SelectAllTextWhenFocused(true)
								]
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
							[
								SNew(SLCOModalButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::ConfirmName)
								[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_CONFIRM"))).Font(BodyFont).ColorAndOpacity(Paper) ]
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SVerticalBox).Visibility_UObject(this, &ThisClass::GetConfirmationVisibility)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f)
							[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetConfirmationQuestion).Font(BodyFont).ColorAndOpacity(Paper).AutoWrapText(true) ]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
								[
									SAssignNew(ConfirmYesButton, SLCOModalButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::AcceptName)
									[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_DEFAULT_YES"))).Font(BodyFont).ColorAndOpacity(Paper) ]
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SAssignNew(ConfirmNoButton, SLCOModalButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::ReturnToInput)
									[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_DEFAULT_NO"))).Font(BodyFont).ColorAndOpacity(Paper) ]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f) [ Keycap(ConfirmKey) ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 20.f, 0.f)
							[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_CONFIRM"))).Font(CapFont).ColorAndOpacity(LCOModalStyle::MutedText) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f)
							[ Keycap(FText::AsCultureInvariant(TEXT("Esc")), bGamepadHints ? EVisibility::Collapsed : EVisibility::Visible) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f)
							[ SNew(SBorder).BorderImage(&KeycapBrush).Padding(FMargin(7.f, 3.f)) [ SNew(STextBlock).Text_UObject(this, &ThisClass::GetCancelKeycap).Font(CapFont).ColorAndOpacity(LCOModalStyle::MutedText) ] ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("KEYHINT_CLOSE"))).Font(CapFont).ColorAndOpacity(LCOModalStyle::MutedText) ]
						]
					]
				]
			]
		];
}

void ULCONameInputWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	NameEditor.Reset();
	ConfirmYesButton.Reset();
	ConfirmNoButton.Reset();
}

void ULCONameInputWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	bCompleted = false;
	InputAcceptTime = FPlatformTime::Seconds() + 0.25;
	bInitialFocusPending = true;
	bAskingConfirmation = false;
	PendingName.Reset();
	if (ULCOPlayerNameSubsystem* Names = GetGameInstance()->GetSubsystem<ULCOPlayerNameSubsystem>(); Names && NameEditor)
	{
		NameEditor->InputAcceptTime = InputAcceptTime;
		NameEditor->SetText(FText::FromString(Names->IsNameDecided() ? Names->GetCustomName() : FString()));
	}
	if (APlayerController* PC = GetOwningPlayer())
	{
		bPreviousCursor = PC->bShowMouseCursor;
		if (FSlateApplication::IsInitialized()) PreviousFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
		if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
		{
			LCOPC->SetActionRestricted(true, this);
			LCOPC->SetDialogueLogBlocked(true, this);
		}
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(NameEditor);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->FlushPressedKeys();
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		bModalInputApplied = true;
	}
}

bool ULCONameInputWidget::IsOpeningInputBlocked() const
{
	return FPlatformTime::Seconds() < InputAcceptTime;
}

void ULCONameInputWidget::RestoreModalFocus()
{
	if (bCompleted) return;
	const TSharedPtr<SWidget> Root = GetCachedWidget();
	if (Root && Root->HasFocusedDescendants()) return;
	if (bAskingConfirmation) FocusConfirmationChoice();
	else FocusNameInput();
}

void ULCONameInputWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (bInitialFocusPending)
	{
		bInitialFocusPending = false;
		FocusNameInput();
	}
	else RestoreModalFocus();
}

void ULCONameInputWidget::FocusNameInput()
{
	if (APlayerController* PC = GetOwningPlayer(); PC && NameEditor)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(NameEditor);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
}

void ULCONameInputWidget::NativeDestruct()
{
	if (APlayerController* PC = GetOwningPlayer(); PC && bModalInputApplied)
	{
		bModalInputApplied = false;
		PC->FlushPressedKeys();
		ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
		if (LCOPC)
		{
			LCOPC->SetActionRestricted(false, this);
			LCOPC->SetDialogueLogBlocked(false, this);
		}
		const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
		const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		const bool bDialogueActive = Dialogue && Dialogue->IsDialogueActive();
		if (bDialogueActive || (LCOPC && LCOPC->IsInUIMode())) PC->SetInputMode(FInputModeGameAndUI());
		else PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(bPreviousCursor);
		if (FSlateApplication::IsInitialized() && PreviousFocus.IsValid())
		{
			FSlateApplication::Get().SetKeyboardFocus(PreviousFocus.Pin(), EFocusCause::SetDirectly);
		}
	}
	PreviousFocus.Reset();
	Super::NativeDestruct();
}

FText ULCONameInputWidget::GetUIText(FName Key) const
{
	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	return Localization ? Localization->GetUIText(Key) : FText::FromName(Key);
}

FText ULCONameInputWidget::GetConfirmationQuestion() const
{
	if (PendingName.IsEmpty())
	{
		return FText::Format(GetUIText(TEXT("NAME_DEFAULT_CONFIRM")), GetUIText(TEXT("PLAYER_DEFAULT_NAME")));
	}
	return FText::Format(GetUIText(TEXT("NAME_CUSTOM_CONFIRM")), FText::AsCultureInvariant(PendingName));
}

FText ULCONameInputWidget::GetCancelKeycap() const
{
	return LCOControlHints::GetBackKeyDisplayText(this);
}

EVisibility ULCONameInputWidget::GetInputVisibility() const { return bAskingConfirmation ? EVisibility::Collapsed : EVisibility::Visible; }
EVisibility ULCONameInputWidget::GetConfirmationVisibility() const { return bAskingConfirmation ? EVisibility::Visible : EVisibility::Collapsed; }

FReply ULCONameInputWidget::ConfirmName()
{
	if (IsOpeningInputBlocked() || bCompleted || bAskingConfirmation || !NameEditor) return FReply::Handled();
	if (NameEditor->IsComposing()) return FReply::Handled();
	const FString Clean = ULCOPlayerNameSubsystem::SanitizeName(NameEditor->GetCurrentText().ToString());
	ShowNameConfirmation(Clean);
	return FReply::Handled();
}

FReply ULCONameInputWidget::AcceptName()
{
	if (IsOpeningInputBlocked() || !bAskingConfirmation) return FReply::Handled();
	FinishName(PendingName);
	return FReply::Handled();
}

FReply ULCONameInputWidget::ReturnToInput()
{
	if (IsOpeningInputBlocked()) return FReply::Handled();
	bAskingConfirmation = false;
	PendingName.Reset();
	FocusNameInput();
	return FReply::Handled();
}

void ULCONameInputWidget::ShowNameConfirmation(const FString& Name)
{
	if (IsOpeningInputBlocked() || bCompleted) return;
	PendingName = Name;
	bAskingConfirmation = true;
	bConfirmYesSelected = true;
	FocusConfirmationChoice();
}

void ULCONameInputWidget::FocusConfirmationChoice()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(bConfirmYesSelected ? ConfirmYesButton : ConfirmNoButton);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
}

void ULCONameInputWidget::FinishName(const FString& Name)
{
	if (IsOpeningInputBlocked() || bCompleted) return;
	bCompleted = true;
	if (ULCOPlayerNameSubsystem* Names = GetGameInstance()->GetSubsystem<ULCOPlayerNameSubsystem>())
	{
		Names->SetCustomName(Name);
		Names->SetNameDecided(true);
	}
	RemoveFromParent();
	OnNameConfirmed.Broadcast();
}

FReply ULCONameInputWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (IsOpeningInputBlocked()) return FReply::Handled();
	RestoreModalFocus();
	const FKey Key = Event.GetKey();
	const bool bMappedCancel = ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key);
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right
		|| (bMappedCancel && (bAskingConfirmation || Key.IsMouseButton())))
	{
		if (!Event.IsRepeat())
		{
			if (bAskingConfirmation) ReturnToInput();
			else ShowNameConfirmation();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (!bAskingConfirmation && NameEditor)
		{
			if (NameEditor->IsComposing()) return FReply::Unhandled();
			if (Key == EKeys::Enter && !NameEditor->CanConfirmFromKeyboard()) return FReply::Handled();
		}
		if (!Event.IsRepeat())
		{
			if (bAskingConfirmation)
			{
				if (ConfirmNoButton && ConfirmNoButton->HasKeyboardFocus()) ReturnToInput();
				else if (ConfirmYesButton && ConfirmYesButton->HasKeyboardFocus()) AcceptName();
				else if (bConfirmYesSelected) AcceptName();
				else ReturnToInput();
			}
			else ConfirmName();
		}
		return FReply::Handled();
	}
	if (bAskingConfirmation && (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down
		|| Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right))
	{
		if (!Event.IsRepeat()) { bConfirmYesSelected = !bConfirmYesSelected; FocusConfirmationChoice(); }
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply ULCONameInputWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	return FReply::Handled();
}

FReply ULCONameInputWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (IsOpeningInputBlocked()) return FReply::Handled();
	RestoreModalFocus();
	if (Event.GetEffectingButton() == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Event.GetEffectingButton()))
	{
		if (bAskingConfirmation) ReturnToInput();
		else ShowNameConfirmation();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FReply ULCONameInputWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bAskingConfirmation) FocusConfirmationChoice();
	else FocusNameInput();
	return FReply::Handled();
}
