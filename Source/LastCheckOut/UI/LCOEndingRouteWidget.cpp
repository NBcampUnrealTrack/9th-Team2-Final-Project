#include "UI/LCOEndingRouteWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"
#include "UI/LCOLoadingSubsystem.h"

#include "Brushes/SlateNoResource.h"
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
#include "Story/LCOStoryIDs.h"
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
	constexpr float NodeWidth = 178.f;
	constexpr float NodeHeight = 64.f;
	constexpr float ColumnPitch = 225.f;
	constexpr float RouteWidth = 6.f * ColumnPitch + NodeWidth;
	constexpr float RouteHeight = 634.f;
	const FLinearColor VisitedLine(0.40f, 0.62f, 0.78f);
	const FLinearColor UnvisitedLine(0.46f, 0.43f, 0.39f, 0.48f);
	const FLinearColor RouteScrim(0.008f, 0.007f, 0.006f, 0.88f);

	struct FRouteNode
	{
		FVector2f Position;
		FText Label;
		bool bVisited = false;
		bool bOutcome = false;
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
		FVector2D ComputeDesiredSize(float) const override { return FVector2D(RouteWidth, RouteHeight); }

		int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
		{
			for (const FRouteEdge& Edge : Edges)
			{
				const FRouteNode& From = Nodes[Edge.From];
				const FRouteNode& To = Nodes[Edge.To];
				const FVector2f Start = From.Label.IsEmpty() ? From.Position : From.Position + FVector2f(NodeWidth, NodeHeight * 0.5f);
				const FVector2f End = To.Label.IsEmpty() ? To.Position : To.Position + FVector2f(0.f, NodeHeight * 0.5f);
				TArray<FVector2f> Points;
				if (FMath::IsNearlyEqual(Start.Y, End.Y))
				{
					Points = {Start, End};
				}
				else
				{
					constexpr int32 Segments = 24;
					const float Reach = FMath::Clamp((End.X - Start.X) * 0.4f, 0.f, 80.f);
					const FVector2f Tangent(3.f * Reach, 0.f);
					Points.Reserve(Segments + 1);
					for (int32 Step = 0; Step <= Segments; ++Step)
					{
						const float Alpha = static_cast<float>(Step) / Segments;
						Points.Add(FMath::CubicInterp(Start, Tangent, End, Tangent, Alpha));
					}
				}
				const bool bVisited = From.bVisited && To.bVisited;
				FSlateDrawElement::MakeLines(Elements, Layer + (bVisited ? 1 : 0), Geometry.ToPaintGeometry(), MoveTemp(Points),
					ESlateDrawEffect::None, bVisited ? VisitedLine : UnvisitedLine, true, bVisited ? 1.6f : 1.f);
			}
			return Layer + 1;
		}

		TArray<FRouteNode> Nodes;
		TArray<FRouteEdge> Edges;
	};
}

void ULCOEndingRouteWidget::Open(FName InEndingID)
{
	EndingID = InEndingID;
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
	FSlateFontInfo OptionFont = Body;
	OptionFont.Size = 21;

	const FText BackLabel = Text(TEXT("KEYHINT_BACK"), LOCTEXT("Back", "Back"));
	const auto Keycap = [&Small](const FText& Label)
	{
		static const FSlateRoundedBoxBrush KeycapBrush = LCOModalStyle::Outline(FLinearColor::Transparent, LCOModalStyle::Line);
		return SNew(SBorder).BorderImage(&KeycapBrush).Padding(FMargin(5.f, 2.f))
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
	Options->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 22.f)
		[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
			.Text(Text(TEXT("ENDING_OPTIONS_TITLE"), LOCTEXT("OptionsTitle", "After the ending")))];
	static const FButtonStyle OptionStyle = FButtonStyle(LCOModalStyle::ButtonStyle(false))
		.SetNormal(FSlateNoResource()).SetDisabled(FSlateNoResource());
	const FText Labels[] = {
		Text(TEXT("MENU_MAIN_MENU"), LOCTEXT("MainMenu", "Main menu")),
		Text(TEXT("ENDING_RETRY"), LOCTEXT("Retry", "Return to before the ending")),
		Text(TEXT("ENDING_VIEW_ROUTE"), LOCTEXT("ViewRoute", "View ending routes"))
	};
	OptionButtons.SetNum(UE_ARRAY_COUNT(Labels));
	for (int32 Index = 0; Index < OptionButtons.Num(); ++Index)
	{
		Options->AddSlot().AutoHeight()
		[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]];
		Options->AddSlot().AutoHeight()
		[
			SAssignNew(OptionButtons[Index], SButton).ButtonStyle(&OptionStyle)
			.ContentPadding(FMargin(16.f, 13.f))
			.IsEnabled(Index != 1 || OnRetry.IsBound())
			.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::ChooseOption, Index))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(OptionFont).Text(Labels[Index]).AutoWrapText(true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(OptionFont).Text(FText::AsCultureInvariant(TEXT("›")))
					.ColorAndOpacity_Lambda([this, Index]() -> FSlateColor
					{
						const TSharedPtr<SButton>& Button = OptionButtons[Index];
						return Button && (Button->IsHovered() || Button->HasAnyUserFocus().IsSet())
							? LCOModalStyle::Text : FLinearColor::Transparent;
					})
				]
			]
		];
	}
	Options->AddSlot().AutoHeight()
	[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]];
	Options->AddSlot().AutoHeight().Padding(0.f, 9.f, 0.f, 0.f)
		[SNew(STextBlock).Font(Small).ColorAndOpacity(LCOModalStyle::MutedText)
			.Text(Text(TEXT("ENDING_RETRY_FAILED"), LOCTEXT("RetryFailed", "Could not restore the point before the ending.")))
			.Visibility_Lambda([this] { return bRetryFailed ? EVisibility::Visible : EVisibility::Collapsed; })];

	return SNew(SBorder).BorderImage(LCOModalStyle::Solid())
		.BorderBackgroundColor(RouteScrim).Padding(FMargin(48.f, 34.f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 0.f, 0.f, 42.f)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				[
					SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return bShowingOptions ? 1 : 0; })
					+ SWidgetSwitcher::Slot()[BuildRoute(Body, Heading)]
					+ SWidgetSwitcher::Slot()[SNew(SBox).WidthOverride(560.f)[Options]]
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
	const FText Unvisited = Text(TEXT("ENDING_UNVISITED"), LOCTEXT("Unvisited", "Unvisited branch"));
	const FText Report = Text(TEXT("ENDING_MANAGER_REPORT"), LOCTEXT("ManagerReport", "Report to the manager"));
	const FText HiddenStep = FText::AsCultureInvariant(TEXT("..."));
	const auto Place = [](int32 Column, float Y) { return FVector2f(Column * ColumnPitch, Y); };
	const auto Deduction = [this, &Flags, &Notes, &Place, &HiddenStep](FName Entry, int32 Column, float Y)
	{
		const bool bVisited = Flags.Contains(Entry) || (Notes && Notes->HasEntry(Entry));
		return FRouteNode{Place(Column, Y), bVisited ? EntryTitle(Entry) : HiddenStep, bVisited};
	};
	const bool bClosed = EndingID == LCOStoryIDs::End3;
	const bool bGasEnding = EndingID == LCOStoryIDs::BasementGas;
	const bool bGasStopped = Story && Story->HasStateFlag(LCOStoryIDs::BasementGasStopped);
	const bool bGasSeen = bGasEnding || bGasStopped || (Story && Story->HasStateFlag(LCOStoryIDs::BasementGasSeen));
	const bool bOutageSeen = bGasSeen || (Story && (Story->HasStateFlag(LCOStoryIDs::BasementOutageSeen)
		|| Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveActive)
		|| Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveDone)));
	const bool bOfficeEnding = EndingID == LCOStoryIDs::OfficeBellboy;
	const bool bOfficeSeen = bOfficeEnding || (Story && Story->HasStateFlag(LCOStoryIDs::OfficeBellboySeen));
	const FName Chapter = Story ? Story->GetCurrentChapterID() : NAME_None;
	const bool bRoomApproved = Chapter == LCOStoryIDs::Chapter2 || Chapter == LCOStoryIDs::Chapter3;
	const bool bRoomKnown = bRoomApproved || Flags.Contains(TEXT("K05")) || (Notes && Notes->HasEntry(TEXT("K05")));

	enum ERouteNodeIndex
	{
		InvestigationStart, InvestigationFork, EvidenceFork, BasementFork, GasOutcomeFork,
		AccidentReport, VictimTimeline, AccidentalFall, HotelResponse, AccidentLiability, HealthReport,
		CloseInvestigation, ClosureReport, ClosureEnding,
		BuildingHistory, OldTestimony, RoomTestimony, FireQuestions, ProfessorTestimony,
		RoomDeduction, RoomReport, RoomRequest,
		BasementOutage, GasLeak, GasStopped, GasEnding,
		OfficeBellboy, OfficeEnding
	};
	const TArray<FRouteNode> Nodes = {
		{Place(0, 192.f), Text(TEXT("ENDING_INVESTIGATION_START"), LOCTEXT("InvestigationStart", "Hotel investigation begins")), true},
		{FVector2f(202.f, 224.f), FText::GetEmpty(), true},
		{FVector2f(216.f, 224.f), FText::GetEmpty(), true},
		{FVector2f(643.f, 224.f), FText::GetEmpty(), bOutageSeen},
		{FVector2f(1200.f, 482.f), FText::GetEmpty(), bGasSeen},
		Deduction(TEXT("K08"), 1, 24.f),
		Deduction(TEXT("K14"), 1, 104.f),
		Deduction(TEXT("K04"), 2, 64.f),
		Deduction(TEXT("K06"), 2, 144.f),
		Deduction(TEXT("K15"), 3, 104.f),
		Deduction(TEXT("E10"), 3, 24.f),
		Deduction(TEXT("K07"), 4, 64.f),
		{Place(5, 64.f), Report, bClosed},
		{Place(6, 64.f), Text(TEXT("ENDING_END3_NODE"), LOCTEXT("End3", "Ending 3 · Investigation closed")), bClosed, true},
		Deduction(TEXT("K02"), 1, 254.f),
		Deduction(TEXT("T09"), 2, 254.f),
		Deduction(TEXT("T11"), 3, 254.f),
		Deduction(TEXT("K01"), 1, 334.f),
		Deduction(TEXT("T02"), 2, 334.f),
		Deduction(TEXT("K05"), 4, 294.f),
		{Place(5, 294.f), Report, bRoomApproved},
		{Place(6, 294.f), bRoomKnown
			? Text(TEXT("ENDING_ROOM405_REQUEST"), LOCTEXT("Room405", "Request to investigate Room 405"))
			: Unvisited, bRoomApproved, true},
		{Place(3, 450.f), bOutageSeen
			? Text(TEXT("ENDING_BASEMENT_OUTAGE"), LOCTEXT("BasementOutage", "Basement blackout"))
			: HiddenStep, bOutageSeen},
		{Place(4, 450.f), bGasSeen
			? Text(TEXT("ENDING_GAS_LEAK"), LOCTEXT("GasLeak", "Gas leak"))
			: HiddenStep, bGasSeen},
		{Place(6, 410.f), bGasStopped
			? Text(TEXT("ENDING_GAS_STOPPED"), LOCTEXT("GasStopped", "Gas leak stopped"))
			: HiddenStep, bGasStopped},
		{Place(6, 490.f), bGasEnding
			? Text(TEXT("ENDING_GAS_OUTCOME"), LOCTEXT("GasEnding", "Bad ending · Gas leak"))
			: HiddenStep, bGasEnding, true},
		{Place(3, 570.f), bOfficeSeen
			? Text(TEXT("ENDING_OFFICE_BELLBOY"), LOCTEXT("OfficeBellboy", "Bellboy outside the window"))
			: HiddenStep, bOfficeSeen},
		{Place(6, 570.f), bOfficeEnding
			? Text(TEXT("ENDING_OFFICE_OUTCOME"), LOCTEXT("OfficeEnding", "Bad ending · Office"))
			: HiddenStep, bOfficeEnding, true}
	};
	const TArray<FRouteEdge> Edges = {
		{InvestigationStart, InvestigationFork}, {InvestigationFork, AccidentReport}, {InvestigationFork, EvidenceFork},
		{EvidenceFork, BuildingHistory}, {EvidenceFork, FireQuestions}, {EvidenceFork, BasementFork},
		{AccidentReport, AccidentalFall}, {VictimTimeline, AccidentalFall},
		{AccidentalFall, AccidentLiability}, {HotelResponse, AccidentLiability},
		{AccidentLiability, CloseInvestigation}, {HealthReport, CloseInvestigation},
		{CloseInvestigation, ClosureReport}, {ClosureReport, ClosureEnding},
		{BuildingHistory, OldTestimony}, {OldTestimony, RoomTestimony}, {RoomTestimony, RoomDeduction},
		{FireQuestions, ProfessorTestimony}, {ProfessorTestimony, RoomDeduction}, {RoomDeduction, RoomReport}, {RoomReport, RoomRequest},
		{BasementFork, BasementOutage}, {BasementOutage, GasLeak}, {GasLeak, GasOutcomeFork},
		{GasOutcomeFork, GasStopped}, {GasOutcomeFork, GasEnding},
		{EvidenceFork, OfficeBellboy}, {OfficeBellboy, OfficeEnding}
	};

	static const FSlateRoundedBoxBrush NodeOutline = LCOModalStyle::Outline(FLinearColor(0.f, 0.f, 0.f, 0.32f), LCOModalStyle::Line);
	static const FSlateRoundedBoxBrush VisitedOutline = LCOModalStyle::Outline(FLinearColor(0.04f, 0.07f, 0.10f, 0.46f), VisitedLine.CopyWithNewOpacity(0.62f));
	static const FSlateRoundedBoxBrush VisitedOutcome = LCOModalStyle::Outline(FLinearColor(0.06f, 0.12f, 0.17f, 0.80f), VisitedLine);
	TSharedRef<SConstraintCanvas> Cards = SNew(SConstraintCanvas);
	for (const FRouteNode& Node : Nodes)
	{
		if (Node.Label.IsEmpty()) continue;
		const FSlateBrush* Brush = !Node.bVisited ? &NodeOutline : Node.bOutcome ? &VisitedOutcome : &VisitedOutline;
		Cards->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(Node.Position.X, Node.Position.Y, NodeWidth, NodeHeight))
		[
			SNew(SBorder).BorderImage(Brush).VAlign(VAlign_Center).Padding(FMargin(12.f, 4.f))
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				[
					SNew(STextBlock).Font(Body).Text(Node.Label).WrapTextAt(NodeWidth - 24.f)
					.ColorAndOpacity(Node.bVisited ? LCOModalStyle::Text : LCOModalStyle::MutedText)
				]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 17.f)
		[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
			.Text(Text(TEXT("ENDING_ROUTE_TITLE"), LOCTEXT("RouteTitle", "Ending routes")))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
		[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]]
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
	if (bSuccess && !bLeaving && IsInViewport())
	{
		FocusCurrentPage();
	}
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
