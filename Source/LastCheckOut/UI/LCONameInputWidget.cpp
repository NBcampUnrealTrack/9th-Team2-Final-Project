#include "UI/LCONameInputWidget.h"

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

protected:
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override
	{
		SEditableText::Tick(Geometry, CurrentTime, DeltaTime);
		if (IsComposing()) return;
		const FString Current = GetCurrentText().ToString();
		const FString Clean = ULCOPlayerNameSubsystem::SanitizeName(Current, false);
		if (Current != Clean) SetText(FText::FromString(Clean));
	}
};

TSharedRef<SWidget> ULCONameInputWidget::RebuildWidget()
{
	NameFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FSlateFontInfo BodyFont = NameFont ? FSlateFontInfo(NameFont.Get(), 20) : FCoreStyle::GetDefaultFontStyle("Regular", 20);
	FSlateFontInfo TitleFont = BodyFont;
	TitleFont.Size = 26;
	FSlateFontInfo CapFont = BodyFont;
	CapFont.Size = 13;
	const FLinearColor Paper(0.91f, 0.88f, 0.81f, 1.f);

	PanelBrush = *FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	PanelBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	PanelBrush.TintColor = FLinearColor(0.035f, 0.028f, 0.023f, 0.96f);
	PanelBrush.OutlineSettings.CornerRadii = FVector4(6.f, 6.f, 6.f, 6.f);
	PanelBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	KeycapBrush = PanelBrush;
	KeycapBrush.TintColor = FLinearColor(0.09f, 0.075f, 0.06f, 1.f);
	KeycapBrush.OutlineSettings.Width = 1.f;
	KeycapBrush.OutlineSettings.Color = FLinearColor(0.65f, 0.60f, 0.50f, 0.7f);
	NameEditorStyle = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>(TEXT("NormalEditableText"));
	NameEditorStyle.SetFont(BodyFont).SetColorAndOpacity(Paper);

	auto Keycap = [&](const FText& Text) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(&KeycapBrush).Padding(FMargin(7.f, 3.f))
			[ SNew(STextBlock).Text(Text).Font(CapFont).ColorAndOpacity(Paper) ];
	};

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(660.f)
			[
				SNew(SBorder).BorderImage(&PanelBrush).Padding(32.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 22.f)
					[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_TITLE"))).Font(TitleFont).ColorAndOpacity(Paper) ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SVerticalBox).Visibility_UObject(this, &ThisClass::GetInputVisibility)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
						[
							SNew(SBorder).BorderImage(&KeycapBrush).Padding(14.f)
							[
								SAssignNew(NameEditor, SLCONameEditableText).Style(&NameEditorStyle)
								.HintText_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_HINT")))
								.ClearKeyboardFocusOnCommit(false).SelectAllTextWhenFocused(true)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
						[
							SNew(SButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::ConfirmName)
							[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_CONFIRM"))).Font(BodyFont) ]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SVerticalBox).Visibility_UObject(this, &ThisClass::GetDefaultVisibility)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f)
						[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetDefaultQuestion).Font(BodyFont).ColorAndOpacity(Paper).AutoWrapText(true) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
							[
								SAssignNew(DefaultYesButton, SButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::UseDefaultName)
								[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_DEFAULT_YES"))).Font(BodyFont) ]
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SAssignNew(DefaultNoButton, SButton).ContentPadding(FMargin(18.f, 8.f)).OnClicked_UObject(this, &ThisClass::ReturnToInput)
								[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_DEFAULT_NO"))).Font(BodyFont) ]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f) [ Keycap(FText::FromString(TEXT("Enter"))) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 20.f, 0.f)
						[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("NAME_INPUT_CONFIRM"))).Font(CapFont).ColorAndOpacity(Paper) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f)
						[ Keycap(FText::FromString(TEXT("Esc"))) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 7.f, 0.f)
						[ SNew(SBorder).BorderImage(&KeycapBrush).Padding(FMargin(7.f, 3.f)) [ SNew(STextBlock).Text_UObject(this, &ThisClass::GetCancelKeycap).Font(CapFont).ColorAndOpacity(Paper) ] ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetUIText, FName(TEXT("KEYHINT_CLOSE"))).Font(CapFont).ColorAndOpacity(Paper) ]
					]
				]
			]
		];
}

void ULCONameInputWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	NameEditor.Reset();
	DefaultYesButton.Reset();
	DefaultNoButton.Reset();
}

void ULCONameInputWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	bCompleted = false;
	InputAcceptTime = FPlatformTime::Seconds() + 0.25;
	bInitialFocusPending = true;
	bAskingDefault = false;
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
	if (bAskingDefault) FocusDefaultChoice();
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

FText ULCONameInputWidget::GetDefaultQuestion() const
{
	return FText::Format(GetUIText(TEXT("NAME_DEFAULT_CONFIRM")), GetUIText(TEXT("PLAYER_DEFAULT_NAME")));
}

FText ULCONameInputWidget::GetCancelKeycap() const
{
	return ULCOGameSettingsSubsystem::GetCancelKeyDisplayTextForWorld(this);
}

EVisibility ULCONameInputWidget::GetInputVisibility() const { return bAskingDefault ? EVisibility::Collapsed : EVisibility::Visible; }
EVisibility ULCONameInputWidget::GetDefaultVisibility() const { return bAskingDefault ? EVisibility::Visible : EVisibility::Collapsed; }

FReply ULCONameInputWidget::ConfirmName()
{
	if (IsOpeningInputBlocked() || bCompleted || !NameEditor) return FReply::Handled();
	if (NameEditor->IsComposing()) return FReply::Handled();
	const FString Clean = ULCOPlayerNameSubsystem::SanitizeName(NameEditor->GetCurrentText().ToString());
	if (Clean.IsEmpty()) ShowDefaultConfirmation();
	else FinishName(Clean);
	return FReply::Handled();
}

FReply ULCONameInputWidget::UseDefaultName()
{
	if (IsOpeningInputBlocked()) return FReply::Handled();
	FinishName(FString());
	return FReply::Handled();
}

FReply ULCONameInputWidget::ReturnToInput()
{
	if (IsOpeningInputBlocked()) return FReply::Handled();
	bAskingDefault = false;
	FocusNameInput();
	return FReply::Handled();
}

void ULCONameInputWidget::ShowDefaultConfirmation()
{
	if (IsOpeningInputBlocked()) return;
	bAskingDefault = true;
	bDefaultYesSelected = true;
	FocusDefaultChoice();
}

void ULCONameInputWidget::FocusDefaultChoice()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(bDefaultYesSelected ? DefaultYesButton : DefaultNoButton);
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
		|| (bMappedCancel && (bAskingDefault || Key.IsMouseButton())))
	{
		if (!Event.IsRepeat())
		{
			if (bAskingDefault) ReturnToInput();
			else ShowDefaultConfirmation();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (!bAskingDefault && NameEditor && NameEditor->IsComposing()) return FReply::Unhandled();
		if (!Event.IsRepeat())
		{
			if (bAskingDefault)
			{
				if (DefaultNoButton && DefaultNoButton->HasKeyboardFocus()) ReturnToInput();
				else if (DefaultYesButton && DefaultYesButton->HasKeyboardFocus()) UseDefaultName();
				else if (bDefaultYesSelected) UseDefaultName();
				else ReturnToInput();
			}
			else ConfirmName();
		}
		return FReply::Handled();
	}
	if (bAskingDefault && (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down
		|| Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right))
	{
		if (!Event.IsRepeat()) { bDefaultYesSelected = !bDefaultYesSelected; FocusDefaultChoice(); }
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
		if (bAskingDefault) ReturnToInput();
		else ShowDefaultConfirmation();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FReply ULCONameInputWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bAskingDefault) FocusDefaultChoice();
	else FocusNameInput();
	return FReply::Handled();
}
