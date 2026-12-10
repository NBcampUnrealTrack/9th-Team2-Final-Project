#include "UI/LCODeathScreenWidget.h"

#include "Brushes/SlateNoResource.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LCODeathScreen"

void ULCODeathScreenWidget::Open(float MinimumDisplaySeconds)
{
	ShownAt = FPlatformTime::Seconds();
	ContinueAt = ShownAt + FMath::Max(0.f, MinimumDisplaySeconds);
	SetIsFocusable(true);
	AddToViewport(105);
	FocusScreen();
}

void ULCODeathScreenWidget::FocusScreen()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
		PC->SetShowMouseCursor(true);
	}
}

TSharedRef<SWidget> ULCODeathScreenWidget::RebuildWidget()
{
	MenuFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const auto Font = [this](int32 Size)
	{
		return MenuFont ? FSlateFontInfo(MenuFont.Get(), Size) : FCoreStyle::GetDefaultFontStyle("Regular", Size);
	};
	const UGameInstance* Instance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = Instance ? Instance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	const auto Text = [Localization](FName Key, const FText& Fallback)
	{
		const FText Localized = Localization ? Localization->GetUIText(Key) : FText::GetEmpty();
		return Localized.IsEmpty() || Localized.ToString() == Key.ToString() ? Fallback : Localized;
	};
	const FText Title = Text(TEXT("DEATH_SCREEN_TITLE"), LOCTEXT("Title", "You died"));
	const FText Next = Text(TEXT("DIALOGUE_HINT_NEXT"), LOCTEXT("Next", "Next"));
	static const FSlateRoundedBoxBrush Keycap = LCOModalStyle::Outline(FLinearColor::Transparent, LCOModalStyle::Line);
	static const FButtonStyle ButtonStyle = FButtonStyle(LCOModalStyle::ButtonStyle(false))
		.SetNormal(FSlateNoResource());

	return SNew(SBorder)
		.BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(FLinearColor(0.009f, 0.006f, 0.006f, 1.f))
		.Padding(FMargin(42.f, 28.f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Center)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				[
					SNew(STextBlock).Font(Font(72)).Text(Title)
					.ColorAndOpacity_Lambda([this]() -> FSlateColor
					{
						const float Opacity = FMath::Clamp(static_cast<float>((FPlatformTime::Seconds() - ShownAt) / 0.35), 0.f, 1.f);
						return FLinearColor(0.60f, 0.30f, 0.27f, Opacity);
					})
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
			[
				SNew(SButton).ButtonStyle(&ButtonStyle).IsFocusable(false)
				.Visibility_Lambda([this] { return CanContinue() ? EVisibility::Visible : EVisibility::Hidden; })
				.ContentPadding(FMargin(6.f, 4.f))
				.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::Continue))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBorder).BorderImage(&Keycap).Padding(FMargin(5.f, 2.f))
						[
							SNew(STextBlock).Font(Font(14)).ColorAndOpacity(LCOModalStyle::Text)
							.Text_Lambda([this] { return LCOControlHints::GetConfirmKeyDisplayText(this); })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[SNew(STextBlock).Font(Font(14)).Text(Next).ColorAndOpacity(LCOModalStyle::Text)]
				]
			]
		];
}

bool ULCODeathScreenWidget::CanContinue() const
{
	return !bContinuing && FPlatformTime::Seconds() >= ContinueAt;
}

FReply ULCODeathScreenWidget::Continue()
{
	if (CanContinue() && OnContinue.IsBound())
	{
		bContinuing = true;
		OnContinue.Execute();
	}
	return FReply::Handled();
}

void ULCODeathScreenWidget::AllowContinue()
{
	bContinuing = false;
	FocusScreen();
}

FReply ULCODeathScreenWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Enter || ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, Key))
	{
		return Event.IsRepeat() ? FReply::Handled() : Continue();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE

