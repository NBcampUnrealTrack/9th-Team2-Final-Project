#include "UI/LCOEndingRouteWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"
#include "UI/LCOLoadingSubsystem.h"

#include "Containers/Ticker.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Rendering/DrawElements.h"
#include "Story/LCOStorySubsystem.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LCOEndingRoute"

namespace
{
	constexpr float NodeWidth = 166.f;
	constexpr float NodeHeight = 68.f;
	const FLinearColor VisitedLine(0.28f, 0.59f, 0.84f);
	const FLinearColor UnvisitedLine(0.30f, 0.32f, 0.34f);

	struct FRouteNode
	{
		FVector2f Position;
		FText Label;
		bool bVisited = false;
	};

	struct FRouteEdge
	{
		int32 From;
		int32 To;
	};

	class SEndingRouteLines final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SEndingRouteLines) {}
			SLATE_ARGUMENT(TArray<FRouteNode>, Nodes)
			SLATE_ARGUMENT(TArray<FRouteEdge>, Edges)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			Nodes = Args._Nodes;
			Edges = Args._Edges;
		}

	private:
		FVector2D ComputeDesiredSize(float) const override { return FVector2D(1218.f, 374.f); }

		int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
		{
			for (const FRouteEdge& Edge : Edges)
			{
				const FRouteNode& From = Nodes[Edge.From];
				const FRouteNode& To = Nodes[Edge.To];
				const FVector2f Start = From.Position + FVector2f(NodeWidth, NodeHeight * 0.5f);
				const FVector2f End = To.Position + FVector2f(0.f, NodeHeight * 0.5f);
				const float MidX = FMath::Lerp(Start.X, End.X, 0.5f);
				const bool bVisited = From.bVisited && To.bVisited;
				FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(),
					TArray<FVector2f>{ Start, { MidX, Start.Y }, { MidX, End.Y }, End },
					ESlateDrawEffect::None, bVisited ? VisitedLine : UnvisitedLine, true, bVisited ? 2.f : 1.f);
			}
			return Layer;
		}

		TArray<FRouteNode> Nodes;
		TArray<FRouteEdge> Edges;
	};
}

void ULCOEndingRouteWidget::Open()
{
	SetIsFocusable(true);
	AddToViewport(110);
	if (ULCOLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>())
	{
		Loading->OnLoadingFinished.AddUniqueDynamic(this, &ThisClass::HandleLoadingFinished);
	}
	FocusCurrentPage();
}

void ULCOEndingRouteWidget::FocusCurrentPage()
{
	const TSharedPtr<SButton> Target = bShowingOptions && !OptionButtons.IsEmpty() ? OptionButtons.Last() : BackButton;
	if (APlayerController* PC = GetOwningPlayer(); PC && Target)
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(Target);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
		PC->SetShowMouseCursor(true);
	}
}

TSharedRef<SWidget> ULCOEndingRouteWidget::RebuildWidget()
{
	MenuFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FSlateFontInfo Body = MenuFont ? FSlateFontInfo(MenuFont.Get(), 18) : FCoreStyle::GetDefaultFontStyle("Regular", 18);
	FSlateFontInfo Heading = Body;
	Heading.Size = 34;
	FSlateFontInfo Small = Body;
	Small.Size = 14;

	const FText BackLabel = Text(TEXT("KEYHINT_BACK"), LOCTEXT("Back", "Back"));
	const auto Keycap = [&Small](const FText& Label)
	{
		return SNew(SBorder).BorderImage(LCOModalStyle::Solid())
			.BorderBackgroundColor(FLinearColor(0.19f, 0.18f, 0.16f)).Padding(FMargin(5.f, 2.f))
			[SNew(STextBlock).Font(Small).ColorAndOpacity(LCOModalStyle::Text).Text(Label)];
	};
	TSharedRef<SHorizontalBox> Hint = SNew(SHorizontalBox);
	if (!LCOControlHints::UsesGamepad(this))
	{
		Hint->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[Keycap(FText::AsCultureInvariant(TEXT("Esc")))];
	}
	Hint->AddSlot().AutoWidth()[Keycap(LCOControlHints::GetBackKeyDisplayText(this))];
	Hint->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[SNew(STextBlock).Font(Small).ColorAndOpacity(LCOModalStyle::MutedText).Text(BackLabel)];

	TSharedRef<SVerticalBox> Options = SNew(SVerticalBox);
	Options->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 26.f)
		[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
			.Text(Text(TEXT("ENDING_OPTIONS_TITLE"), LOCTEXT("OptionsTitle", "After the ending")))];
	const FText Labels[] = {
		Text(TEXT("MENU_MAIN_MENU"), LOCTEXT("MainMenu", "Main menu")),
		Text(TEXT("ENDING_RETRY"), LOCTEXT("Retry", "Return to before the ending")),
		Text(TEXT("ENDING_VIEW_ROUTE"), LOCTEXT("ViewRoute", "View ending routes"))
	};
	OptionButtons.SetNum(UE_ARRAY_COUNT(Labels));
	for (int32 Index = 0; Index < OptionButtons.Num(); ++Index)
	{
		Options->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SAssignNew(OptionButtons[Index], SLCOModalButton)
			.HAlign(HAlign_Left).ContentPadding(FMargin(18.f, 10.f))
			.IsEnabled(Index != 1 || OnRetry.IsBound())
			.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::ChooseOption, Index))
			[SNew(STextBlock).Font(Body).Text(Labels[Index])]
		];
	}
	Options->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[SNew(STextBlock).Font(Small).ColorAndOpacity(LCOModalStyle::MutedText)
			.Text(Text(TEXT("ENDING_RETRY_FAILED"), LOCTEXT("RetryFailed", "Could not restore the point before the ending.")))
			.Visibility_Lambda([this] { return bRetryFailed ? EVisibility::Visible : EVisibility::Collapsed; })];

	return SNew(SBorder).BorderImage(LCOModalStyle::Solid())
		.BorderBackgroundColor(FLinearColor(0.025f, 0.026f, 0.029f)).Padding(FMargin(40.f, 28.f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 0.f, 0.f, 42.f)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				[
					SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return bShowingOptions ? 1 : 0; })
					+ SWidgetSwitcher::Slot()[BuildRoute(Body, Heading)]
					+ SWidgetSwitcher::Slot()[SNew(SBox).WidthOverride(430.f)[Options]]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
			[
				SAssignNew(BackButton, SButton)
				.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
				.ContentPadding(FMargin(4.f)).OnClicked(FOnClicked::CreateUObject(this, &ThisClass::TogglePage))
				[Hint]
			]
		];
}

TSharedRef<SWidget> ULCOEndingRouteWidget::BuildRoute(const FSlateFontInfo& Body, const FSlateFontInfo& Heading)
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOStorySubsystem* Story = Instance ? Instance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	const ULCONotebookSubsystem* Notes = Instance ? Instance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	const TArray<FName> Flags = Story ? Story->GetStoryFlagNames() : TArray<FName>();
	const auto Deduction = [this, &Flags](FName Entry, float X, float Y)
	{
		const bool bVisited = Flags.Contains(Entry);
		return FRouteNode{ { X, Y }, bVisited ? EntryTitle(Entry)
			: Text(TEXT("ENDING_UNVISITED"), LOCTEXT("Unvisited", "Unvisited branch")), bVisited };
	};
	const TArray<FRouteNode> Nodes = {
		Deduction(TEXT("K08"), 5.f, 38.f),
		Deduction(TEXT("K14"), 5.f, 140.f),
		Deduction(TEXT("K04"), 213.f, 89.f),
		Deduction(TEXT("K06"), 213.f, 205.f),
		Deduction(TEXT("K15"), 421.f, 141.f),
		{ { 421.f, 255.f }, EntryTitle(TEXT("E10")), Notes && Notes->HasEntry(TEXT("E10")) },
		Deduction(TEXT("K07"), 629.f, 173.f),
		{ { 837.f, 173.f }, Text(TEXT("ENDING_MANAGER_REPORT"), LOCTEXT("ManagerReport", "Report to the manager")), true },
		{ { 1045.f, 107.f }, Text(TEXT("ENDING_END3_NODE"), LOCTEXT("End3", "Ending 3 · Investigation closed")), true },
		{ { 1045.f, 238.f }, Text(TEXT("ENDING_UNVISITED"), LOCTEXT("Unvisited", "Unvisited branch")), false }
	};
	const TArray<FRouteEdge> Edges = { { 0, 2 }, { 1, 2 }, { 2, 4 }, { 3, 4 }, { 4, 6 }, { 5, 6 },
		{ 6, 7 }, { 7, 8 }, { 7, 9 } };
	TSharedRef<SConstraintCanvas> Cards = SNew(SConstraintCanvas);
	for (const FRouteNode& Node : Nodes)
	{
		const FLinearColor Fill = Node.bVisited ? FLinearColor(0.07f, 0.18f, 0.28f) : FLinearColor(0.075f, 0.08f, 0.085f);
		Cards->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(Node.Position.X, Node.Position.Y, NodeWidth, NodeHeight))
		[
			SNew(SBorder).BorderImage(LCOModalStyle::Solid())
			.BorderBackgroundColor(Node.bVisited ? VisitedLine : UnvisitedLine).Padding(1.f)
			[
				SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(Fill)
				.HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(8.f, 3.f))
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
					[
						SNew(STextBlock).Font(Body).Text(Node.Label).WrapTextAt(NodeWidth - 18.f)
						.Justification(ETextJustify::Center).ColorAndOpacity(Node.bVisited
							? FLinearColor(0.77f, 0.88f, 0.97f) : LCOModalStyle::MutedText)
					]
				]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(5.f, 0.f, 0.f, 10.f)
		[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
			.Text(Text(TEXT("ENDING_ROUTE_TITLE"), LOCTEXT("RouteTitle", "Ending routes")))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SEndingRouteLines).Nodes(Nodes).Edges(Edges)]
			+ SOverlay::Slot()[Cards]
		];
}

FText ULCOEndingRouteWidget::Text(FName Key, const FText& Fallback) const
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = Instance ? Instance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	const FText Localized = Localization ? Localization->GetUIText(Key) : FText::GetEmpty();
	return Localized.IsEmpty() || Localized.ToString() == Key.ToString() ? Fallback : Localized;
}

FText ULCOEndingRouteWidget::EntryTitle(FName Entry) const
{
	const UGameInstance* Instance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = Instance ? Instance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	const FText Fallback = FText::AsCultureInvariant(Entry.ToString());
	return Localization ? Localization->GetNotebookEntryTitle(Entry, Fallback) : Fallback;
}

void ULCOEndingRouteWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	BackButton.Reset();
	OptionButtons.Reset();
}

void ULCOEndingRouteWidget::NativeDestruct()
{
	if (const UGameInstance* Instance = GetGameInstance())
	{
		if (ULCOLoadingSubsystem* Loading = Instance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			Loading->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
		}
	}
	Super::NativeDestruct();
}

void ULCOEndingRouteWidget::HandleLoadingFinished(bool bSuccess)
{
	if (bLeaving && !bSuccess && IsInViewport())
	{
		bLeaving = false;
		bRetryFailed = bRetryRequested;
		FocusCurrentPage();
	}
}

FReply ULCOEndingRouteWidget::TogglePage()
{
	if (bLeaving || !BackButton || OptionButtons.IsEmpty()) return FReply::Handled();
	bShowingOptions = !bShowingOptions;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		if (IsInViewport() && !bLeaving) FocusCurrentPage();
		return false;
	}));
	return FReply::Handled().SetUserFocus(bShowingOptions ? OptionButtons.Last().ToSharedRef() : BackButton.ToSharedRef());
}

FReply ULCOEndingRouteWidget::ChooseOption(int32 Index)
{
	if (bLeaving || !bShowingOptions) return FReply::Handled();
	switch (Index)
	{
	case 0:
		bRetryRequested = false;
		bLeaving = true;
		OnMainMenu.ExecuteIfBound();
		break;
	case 1:
		if (OnRetry.IsBound())
		{
			bRetryRequested = true;
			bRetryFailed = false;
			bLeaving = true;
			if (!OnRetry.Execute())
			{
				bLeaving = false;
				bRetryFailed = true;
			}
		}
		break;
	case 2:
		return TogglePage();
	}
	return FReply::Handled();
}

TSharedPtr<SButton> ULCOEndingRouteWidget::NavigationTarget(int32 Step, int32 UserIndex) const
{
	if (!bShowingOptions || OptionButtons.IsEmpty()) return BackButton;
	const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetUserFocusedWidget(UserIndex);
	const int32 Count = OptionButtons.Num();
	int32 Index = OptionButtons.IndexOfByPredicate([&Focus](const TSharedPtr<SButton>& Button) { return Focus == Button; });
	if (Index == INDEX_NONE && Step < 0) Index = 0;
	for (int32 Attempts = 0; Attempts < Count; ++Attempts)
	{
		Index = (Index + Step + Count) % Count;
		if (OptionButtons[Index] && OptionButtons[Index]->IsEnabled()) return OptionButtons[Index];
	}
	return OptionButtons.Last();
}

FReply ULCOEndingRouteWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
		return Event.IsRepeat() ? FReply::Handled() : TogglePage();

	const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up;
	const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down;
	if (bUp || bDown)
	{
		if (const TSharedPtr<SButton> Target = NavigationTarget(bUp ? -1 : 1, Event.GetUserIndex()))
			return FReply::Handled().SetUserFocus(Target.ToSharedRef(), EFocusCause::Navigation);
	}
	if (Key == EKeys::Enter || ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, Key))
	{
		if (Event.IsRepeat()) return FReply::Handled();
		if (!bShowingOptions) return TogglePage();
		const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetUserFocusedWidget(Event.GetUserIndex());
		const int32 Index = OptionButtons.IndexOfByPredicate([&Focus](const TSharedPtr<SButton>& Button) { return Focus == Button; });
		return ChooseOption(Index == INDEX_NONE ? 2 : Index);
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply ULCOEndingRouteWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FKey Key = Event.GetEffectingButton();
	if (Key == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key)) return TogglePage();
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FNavigationReply ULCOEndingRouteWidget::NativeOnNavigation(const FGeometry&, const FNavigationEvent& Event, const FNavigationReply&)
{
	const EUINavigation Direction = Event.GetNavigationType();
	if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
	{
		if (const TSharedPtr<SButton> Target = NavigationTarget(Direction == EUINavigation::Up ? -1 : 1, Event.GetUserIndex()))
			return FNavigationReply::Explicit(Target);
	}
	return FNavigationReply::Stop();
}

#undef LOCTEXT_NAMESPACE
