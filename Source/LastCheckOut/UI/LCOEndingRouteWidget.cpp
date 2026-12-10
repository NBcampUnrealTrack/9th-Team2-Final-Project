#include "UI/LCOEndingRouteWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOObjectiveGuideSubsystem.h"

#include "Brushes/SlateNoResource.h"
#include "Containers/Ticker.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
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
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LCOEndingRoute"

namespace
{
	constexpr float NodeWidth = 224.f;
	constexpr float NodeHeight = 60.f;
	constexpr float ColumnPitch = 308.f;
	constexpr float IntroPitch = 254.f;
	constexpr int32 IntroLastColumn = 3;
	constexpr float BranchOffset = IntroLastColumn * IntroPitch - ColumnPitch;
	constexpr int32 InvestigationColumnOffset = 6;
	constexpr float InvestigationOffset = InvestigationColumnOffset * ColumnPitch;
	constexpr float RouteWidth = BranchOffset + InvestigationOffset + 9.f * ColumnPitch + NodeWidth + 40.f;
	constexpr float RouteHeight = 590.f;
	constexpr float RouteViewportWidth = 1540.f;
	constexpr float PanStep = ColumnPitch * 0.62f;
	const FLinearColor VisitedLine(0.44f, 0.66f, 0.82f);
	const FLinearColor UnvisitedLine(0.59f, 0.54f, 0.46f, 0.38f);
	const FLinearColor EndingAccent(0.82f, 0.69f, 0.48f);
	const FLinearColor RouteScrim(0.008f, 0.007f, 0.006f, 0.88f);

	struct FRouteNode
	{
		FVector2f Position;
		FText Label;
		bool bVisited = false;
		bool bOutcome = false;
		bool bCurrentEnding = false;

		bool bJunction = false;

		bool IsJunction() const { return bJunction; }

		float Width() const { return Label.IsEmpty() ? (bOutcome ? 38.f : 8.f) : NodeWidth; }
		float Height() const { return Label.IsEmpty() ? Width() : NodeHeight; }
		FVector2f Anchor(bool bOutgoing) const
		{
			return IsJunction() ? Position : Position + FVector2f(bOutgoing ? Width() : 0.f, NodeHeight * 0.5f);
		}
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
				const FVector2f Start = From.Anchor(true);
				const FVector2f End = To.Anchor(false);
				TArray<FVector2f> Points;
				if (FMath::IsNearlyEqual(Start.Y, End.Y))
				{
					Points = {Start, End};
				}
				else
				{
					constexpr int32 Segments = 24;
					// Start bends outside the source column even when the source is a hidden milestone.
					const FVector2f CurveStart = From.IsJunction() ? Start : From.Position + FVector2f(NodeWidth, NodeHeight * 0.5f);
					const float Reach = (End.X - CurveStart.X) * 0.43f;
					const FVector2f Tangent(3.f * Reach, 0.f);
					Points.Reserve(Segments + 2);
					if (CurveStart != Start)
					{
						Points.Add(Start);
					}
					for (int32 Step = 0; Step <= Segments; ++Step)
					{
						const float Alpha = static_cast<float>(Step) / Segments;
						Points.Add(FMath::CubicInterp(CurveStart, Tangent, End, Tangent, Alpha));
					}
				}
				const bool bVisited = From.bVisited && To.bVisited;
				FSlateDrawElement::MakeLines(Elements, Layer + (bVisited ? 1 : 0), Geometry.ToPaintGeometry(), MoveTemp(Points),
					ESlateDrawEffect::None, To.bCurrentEnding ? EndingAccent : bVisited ? VisitedLine : UnvisitedLine,
					true, bVisited ? 1.5f : 1.f);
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

	const FText Outcome = EndingTitle(EndingID);
	TSharedRef<SVerticalBox> Options = SNew(SVerticalBox);
	Options->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 22.f)
		[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
			.Text(Outcome.IsEmpty() ? Text(TEXT("ENDING_OPTIONS_TITLE"), LOCTEXT("OptionsTitle", "After the ending")) : Outcome)];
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
	const auto Place = [](int32 Column, float Y) { return FVector2f(BranchOffset + 20.f + Column * ColumnPitch, Y); };
	const auto InvestigationPlace = [&Place](int32 Column, float Y) { return Place(Column + InvestigationColumnOffset, Y); };
	const auto IntroPlace = [](int32 Column, float Y) { return FVector2f(20.f + Column * IntroPitch, Y); };
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCOObjectiveGuideSubsystem* Guide = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	const auto IsObjectiveComplete = [Guide, Story](FName Key)
	{
		return (Guide && Guide->IsGuideObjectiveCompleted(Key)) || (Story && Story->IsObjectiveCompleted(Key));
	};
	const auto HasEntry = [&Flags, Notes](FName Entry)
	{
		return Flags.Contains(Entry) || (Notes && Notes->HasEntry(Entry));
	};
	const auto Deduction = [this, &HasEntry, &InvestigationPlace](FName Entry, int32 Column, float Y)
	{
		const bool bVisited = HasEntry(Entry);
		return FRouteNode{InvestigationPlace(Column, Y), bVisited ? EntryTitle(Entry) : FText::GetEmpty(), bVisited};
	};
	const auto Junction = [](float X, float Y, bool bVisited)
	{
		return FRouteNode{FVector2f(X, Y), FText::GetEmpty(), bVisited, false, false, true};
	};

	const bool bClosed = EndingID == LCOStoryIDs::End3;
	const bool bGasEnding = EndingID == LCOStoryIDs::BasementGas;
	const bool bGasStopped = !bGasEnding && Story && Story->HasStateFlag(LCOStoryIDs::BasementGasStopped);
	const bool bGasDeathSeen = bGasEnding || (Story && Story->HasStateFlag(LCOStoryIDs::BasementGasDeathSeen));
	const bool bGasSeen = bGasDeathSeen || bGasStopped || (Story && Story->HasStateFlag(LCOStoryIDs::BasementGasSeen));
	const bool bOutageSeen = bGasSeen || (Story && (Story->HasStateFlag(LCOStoryIDs::BasementOutageSeen)
		|| Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveActive)
		|| Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveDone)));
	const bool bChandelierEnding = EndingID == LCOStoryIDs::Chandelier;
	const bool bChandelierReached = bChandelierEnding || (Story && Story->HasStateFlag(LCOStoryIDs::ChandelierDeathDone));
	const bool bOfficeEnding = EndingID == LCOStoryIDs::OfficeBellboy;
	const bool bOfficeEscaped = !bOfficeEnding && Story && Story->HasStateFlag(LCOStoryIDs::OfficeBellboyEscaped);
	const bool bOfficeDeathSeen = bOfficeEnding || (Story && Story->HasStateFlag(LCOStoryIDs::OfficeBellboyDeathSeen));
	const bool bOfficeSeen = bOfficeDeathSeen || bOfficeEscaped || (Story && Story->HasStateFlag(LCOStoryIDs::OfficeBellboySeen));
	const FName Chapter = Story ? Story->GetCurrentChapterID() : NAME_None;
	const bool bRoomApproved = Chapter == LCOStoryIDs::Chapter2 || Chapter == LCOStoryIDs::Chapter3;
	const bool bRoomKnown = bRoomApproved || HasEntry(TEXT("K05"));
	const FName InvestigateTrailKey(TEXT("OBJECTIVE_C1_INVESTIGATE_TRAIL"));
	const FName FindTrailSpotKey(TEXT("OBJECTIVE_C1_FIND_TRAIL_SPOT"));
	const FName ReturnToHotelKey(TEXT("OBJECTIVE_C1_ESCAPE_TO_HOTEL"));
	const bool bReturnedToHotel = IsObjectiveComplete(ReturnToHotelKey)
		|| IsObjectiveComplete(TEXT("OBJECTIVE_C1_ASK_WITNESSES")) || bClosed || bRoomApproved;
	const bool bFoundTrailSpot = bReturnedToHotel || IsObjectiveComplete(FindTrailSpotKey);
	const bool bInvestigatedTrail = bFoundTrailSpot || IsObjectiveComplete(InvestigateTrailKey);
	const bool bBriefed = bInvestigatedTrail || IsObjectiveComplete(TEXT("OBJECTIVE_C1_REPORT_COMPANY"))
		|| IsObjectiveComplete(TEXT("OBJECTIVE_C1_MEET_MANAGER")) || HasEntry(TEXT("E01"));
	const bool bResearchSeen = bRoomKnown || HasEntry(TEXT("K02")) || HasEntry(TEXT("K01"));
	const bool bAccidentSeen = bClosed || HasEntry(TEXT("K08")) || HasEntry(TEXT("K14"));

	const FText CurrentEndingTitle = EndingTitle(EndingID);

	constexpr float MainY = 104.f;
	constexpr float ResearchY = 258.f;
	constexpr float ClosureLinkY = 206.f;
	constexpr float ResearchSupportY = 334.f;
	constexpr float BasementY = 324.f;
	constexpr float GasStoppedY = 284.f;
	constexpr float OfficeEscapeY = 460.f;
	constexpr float OfficeY = 520.f;
	constexpr float ChandelierY = 22.f;
	constexpr float MainCenter = MainY + NodeHeight * 0.5f;

	enum ERouteNodeIndex
	{
		InvestigationStart, Briefing, InvestigateTrail, FindTrailSpot,
		OfficeFork, BasementFork, ResumeInvestigation, ResearchFork,
		AccidentReport, VictimTimeline, AccidentalFall, HotelResponse, AccidentLiability, HealthReport,
		CloseInvestigation, ClosureFork, ClosureReport, ClosureEnding, ClosureLinkStart, ClosureLinkEnd,
		BuildingHistory, OldTestimony, RoomTestimony, FireQuestions, ProfessorTestimony, ResearchMerge,
		RoomDeduction, RoomReport, RoomRequest,
		BasementOutage, GasLeak, GasFork, GasStopped, GasEnding,
		OfficeBellboy, OfficeOutcomeFork, OfficeEscape, OfficeEnding,
		ChandelierHall, ChandelierEnding
	};
	const TArray<FRouteNode> Nodes = {
		{IntroPlace(0, MainY), Text(TEXT("ENDING_INVESTIGATION_START"), LOCTEXT("InvestigationStart", "Hotel investigation begins")), true},
		{IntroPlace(1, MainY), Text(TEXT("OBJECTIVE_C1_MEET_MANAGER"), LOCTEXT("MeetManager", "Meet the manager")), bBriefed},
		{IntroPlace(2, MainY), Text(InvestigateTrailKey, LOCTEXT("InvestigateTrail", "Investigate the trail")), bInvestigatedTrail},
		{IntroPlace(IntroLastColumn, MainY), Text(FindTrailSpotKey, LOCTEXT("FindTrailSpot", "Find the accident site")), bFoundTrailSpot},
		Junction(BranchOffset + 602.f, MainCenter, bReturnedToHotel || bOfficeSeen || bChandelierReached),
		Junction(BranchOffset + 717.f, MainCenter, bReturnedToHotel || bOutageSeen),
		{Place(7, MainY), Text(TEXT("ENDING_RESUME_INVESTIGATION"), LOCTEXT("ResumeInvestigation", "Continue the investigation")),
			bReturnedToHotel || bGasStopped || bOfficeEscaped || bResearchSeen || bAccidentSeen},
		Junction(BranchOffset + InvestigationOffset + 793.f, MainCenter, bResearchSeen || bAccidentSeen),
		Deduction(TEXT("K08"), 3, MainY),
		Deduction(TEXT("K14"), 3, 22.f),
		Deduction(TEXT("K04"), 4, MainY),
		Deduction(TEXT("K06"), 4, 22.f),
		Deduction(TEXT("K15"), 5, MainY),
		Deduction(TEXT("E10"), 5, 22.f),
		Deduction(TEXT("K07"), 6, MainY),
		Junction(InvestigationPlace(6, MainY).X + NodeWidth + 8.f, MainCenter, bClosed || HasEntry(TEXT("K07"))),
		{InvestigationPlace(7, MainY), bClosed ? Report : FText::GetEmpty(), bClosed},
		{InvestigationPlace(8, MainY), bClosed ? CurrentEndingTitle : FText::GetEmpty(), bClosed, true, bClosed},
		Junction(InvestigationPlace(7, ClosureLinkY).X, ClosureLinkY, false),
		Junction(InvestigationPlace(8, ClosureLinkY).X + NodeWidth + 2.f, ClosureLinkY, false),
		Deduction(TEXT("K02"), 4, ResearchY),
		Deduction(TEXT("T09"), 5, ResearchY),
		Deduction(TEXT("T11"), 6, ResearchY),
		Deduction(TEXT("K01"), 4, ResearchSupportY),
		Deduction(TEXT("T02"), 5, ResearchSupportY),
		Junction(InvestigationPlace(6, ResearchSupportY).X + NodeWidth, ResearchSupportY + NodeHeight * 0.5f, HasEntry(TEXT("T02"))),
		Deduction(TEXT("K05"), 7, ResearchY),
		{InvestigationPlace(8, ResearchY), bRoomApproved ? Report : FText::GetEmpty(), bRoomApproved},
		{InvestigationPlace(9, ResearchY), bRoomKnown
			? Text(TEXT("ENDING_ROOM405_REQUEST"), LOCTEXT("Room405", "Request to investigate Room 405"))
			: FText::GetEmpty(), bRoomApproved, true},
		{Place(3, BasementY), bOutageSeen
			? Text(TEXT("ENDING_BASEMENT_OUTAGE"), LOCTEXT("BasementOutage", "Basement blackout"))
			: FText::GetEmpty(), bOutageSeen},
		{Place(4, BasementY), bGasSeen
			? Text(TEXT("ENDING_GAS_LEAK"), LOCTEXT("GasLeak", "Gas leak"))
			: FText::GetEmpty(), bGasSeen},
		Junction(Place(4, BasementY).X + NodeWidth + 28.f, BasementY + NodeHeight * 0.5f, bGasSeen),
		{Place(5, GasStoppedY), bGasStopped
			? Text(TEXT("ENDING_GAS_STOPPED"), LOCTEXT("GasStopped", "Gas leak stopped"))
			: FText::GetEmpty(), bGasStopped},
		{Place(5, 364.f), bGasDeathSeen ? EndingTitle(LCOStoryIDs::BasementGas) : FText::GetEmpty(),
			bGasDeathSeen, true, bGasEnding},
		{Place(3, OfficeY), bOfficeSeen
			? Text(TEXT("ENDING_OFFICE_BELLBOY"), LOCTEXT("OfficeBellboy", "Bellboy outside the window"))
			: FText::GetEmpty(), bOfficeSeen},
		Junction(Place(4, OfficeY).X + NodeWidth + 28.f, OfficeY + NodeHeight * 0.5f, bOfficeSeen),
		{Place(5, OfficeEscapeY), bOfficeEscaped
			? Text(TEXT("ENDING_OFFICE_ESCAPE"), LOCTEXT("OfficeEscape", "Escape the office"))
			: FText::GetEmpty(), bOfficeEscaped},
		{Place(5, OfficeY), bOfficeDeathSeen ? EndingTitle(LCOStoryIDs::OfficeBellboy) : FText::GetEmpty(),
			bOfficeDeathSeen, true, bOfficeEnding},
		{Place(3, ChandelierY), bChandelierReached
			? Text(TEXT("ENDING_CHANDELIER_HALL"), LOCTEXT("ChandelierHall", "Main building side hall"))
			: FText::GetEmpty(), bChandelierReached},
		{Place(5, ChandelierY), bChandelierReached ? EndingTitle(LCOStoryIDs::Chandelier) : FText::GetEmpty(),
			bChandelierReached, true, bChandelierEnding}
	};
	const TArray<FRouteEdge> Edges = {
		{InvestigationStart, Briefing}, {Briefing, InvestigateTrail}, {InvestigateTrail, FindTrailSpot},
		{FindTrailSpot, OfficeFork}, {OfficeFork, BasementFork}, {BasementFork, ResumeInvestigation},
		{ResumeInvestigation, ResearchFork},
		{ResearchFork, AccidentReport}, {AccidentReport, AccidentalFall}, {VictimTimeline, AccidentalFall},
		{AccidentalFall, AccidentLiability}, {HotelResponse, AccidentLiability},
		{AccidentLiability, CloseInvestigation}, {HealthReport, CloseInvestigation},
		{CloseInvestigation, ClosureFork}, {ClosureFork, ClosureReport}, {ClosureReport, ClosureEnding},
		{ClosureFork, ClosureLinkStart}, {ClosureLinkStart, ClosureLinkEnd}, {ClosureLinkEnd, RoomRequest},
		{ResearchFork, BuildingHistory}, {BuildingHistory, OldTestimony}, {OldTestimony, RoomTestimony}, {RoomTestimony, RoomDeduction},
		{ResearchFork, FireQuestions}, {FireQuestions, ProfessorTestimony}, {ProfessorTestimony, ResearchMerge}, {ResearchMerge, RoomDeduction},
		{RoomDeduction, RoomReport}, {RoomReport, RoomRequest},
		{BasementFork, BasementOutage}, {BasementOutage, GasLeak}, {GasLeak, GasFork},
		{GasFork, GasEnding}, {GasFork, GasStopped}, {GasStopped, ResumeInvestigation},
		{OfficeFork, OfficeBellboy}, {OfficeBellboy, OfficeOutcomeFork}, {OfficeOutcomeFork, OfficeEnding},
		{OfficeOutcomeFork, OfficeEscape}, {OfficeEscape, ResumeInvestigation},
		{OfficeFork, ChandelierHall}, {ChandelierHall, ChandelierEnding}
	};

	static const FSlateRoundedBoxBrush NodeBrush = LCOModalStyle::Outline(FLinearColor(0.045f, 0.060f, 0.075f, 0.94f), VisitedLine.CopyWithNewOpacity(0.42f));
	static const FSlateRoundedBoxBrush OutcomeBrush = LCOModalStyle::Outline(FLinearColor(0.050f, 0.085f, 0.11f, 0.96f), VisitedLine);
	static const FSlateRoundedBoxBrush CurrentEndingBrush = LCOModalStyle::Outline(FLinearColor(0.12f, 0.088f, 0.048f, 0.97f), EndingAccent);
	static const FSlateRoundedBoxBrush UnknownBrush = LCOModalStyle::Outline(FLinearColor(0.024f, 0.023f, 0.021f, 0.96f), UnvisitedLine);
	TSharedRef<SConstraintCanvas> Cards = SNew(SConstraintCanvas);
	for (const FRouteNode& Node : Nodes)
	{
		if (Node.IsJunction())
		{
			continue;
		}

		const FSlateBrush* Brush = Node.bCurrentEnding ? &CurrentEndingBrush
			: Node.bVisited ? (Node.bOutcome ? &OutcomeBrush : &NodeBrush) : &UnknownBrush;
		const float Width = Node.Width();
		const float Height = Node.Height();
		const FText Label = Node.Label.IsEmpty() && Node.bOutcome ? FText::AsCultureInvariant(TEXT("?")) : Node.Label;
		Cards->AddSlot().Alignment(FVector2D::ZeroVector)
			.Offset(FMargin(Node.Position.X, Node.Position.Y + (NodeHeight - Height) * 0.5f, Width, Height))
		[
			SNew(SBorder).BorderImage(Brush).VAlign(VAlign_Center)
			.HAlign(Node.Label.IsEmpty() ? HAlign_Center : HAlign_Fill)
			.Padding(Node.Label.IsEmpty() ? FMargin(0.f) : FMargin(14.f, 5.f))
			.ToolTipText(Node.bOutcome && Node.Label.IsEmpty() ? Unvisited : FText::GetEmpty())
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				.HAlign(Node.Label.IsEmpty() ? HAlign_Center : HAlign_Left)
				[
					SNew(STextBlock).Font(Body).Text(Label).WrapTextAt(Node.Label.IsEmpty() ? 0.f : NodeWidth - 28.f)
					.ColorAndOpacity(Node.bCurrentEnding ? EndingAccent : Node.bVisited ? LCOModalStyle::Text : LCOModalStyle::MutedText)
				]
			]
		];
	}

	return SNew(SBox).WidthOverride(RouteViewportWidth)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 15.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[SNew(STextBlock).Font(Heading).ColorAndOpacity(LCOModalStyle::Text)
				.Text(Text(TEXT("ENDING_ROUTE_TITLE"), LOCTEXT("RouteTitle", "Ending routes")))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)
			[SNew(STextBlock).Font(Body).ColorAndOpacity(EndingAccent).Text(CurrentEndingTitle)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(RouteScrollBox, SScrollBox)
			.Orientation(Orient_Horizontal)
			.AllowOverscroll(EAllowOverscroll::No)
			.AnimateWheelScrolling(true)
			.WheelScrollMultiplier(4.f)
			.ScrollBarAlwaysVisible(true)
			.ScrollBarThickness(FVector2D(5.f, 5.f))
			.ScrollBarPadding(FMargin(0.f, 10.f, 0.f, 0.f))
			+ SScrollBox::Slot()
			[
				SNew(SBox).WidthOverride(RouteWidth).HeightOverride(RouteHeight)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SEndingRouteLines).Nodes(Nodes).Edges(Edges)]
					+ SOverlay::Slot()[Cards]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
		[SNew(STextBlock).Font(Body).Text(FText::AsCultureInvariant(TEXT("←   →"))).ColorAndOpacity(LCOModalStyle::MutedText)]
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

FText ULCOEndingRouteWidget::EndingTitle(FName ID) const
{
	if (ID == LCOStoryIDs::End3)
	{
		return Text(TEXT("ENDING_END3_NODE"), LOCTEXT("End3", "Ending 3 · Investigation closed"));
	}
	if (ID == LCOStoryIDs::BasementGas)
	{
		return Text(TEXT("ENDING_GAS_OUTCOME"), LOCTEXT("GasEnding", "Bad ending · Gas leak"));
	}
	if (ID == LCOStoryIDs::OfficeBellboy)
	{
		return Text(TEXT("ENDING_OFFICE_OUTCOME"), LOCTEXT("OfficeEnding", "Bad ending · Office"));
	}
	if (ID == LCOStoryIDs::Chandelier)
	{
		return Text(TEXT("ENDING_CHANDELIER_OUTCOME"), LOCTEXT("ChandelierEnding", "Bad ending · Chandelier fall"));
	}
	return FText::GetEmpty();
}


void ULCOEndingRouteWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	RouteScrollBox.Reset();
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

void ULCOEndingRouteWidget::PanRoute(float Delta)
{
	if (!bShowingOptions && !bLeaving && RouteScrollBox)
	{
		const float Offset = RouteScrollBox->GetScrollOffset() + Delta;
		RouteScrollBox->SetScrollOffset(FMath::Clamp(Offset, 0.f, RouteScrollBox->GetScrollOffsetOfEnd()));
	}
}

FReply ULCOEndingRouteWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
		return Event.IsRepeat() ? FReply::Handled() : TogglePage();

	const bool bLeft = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
	const bool bRight = Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
	if (!bShowingOptions && (bLeft || bRight))
	{
		PanRoute(bLeft ? -PanStep : PanStep);
		return FReply::Handled();
	}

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
	if (!bShowingOptions && (Direction == EUINavigation::Left || Direction == EUINavigation::Right))
	{
		PanRoute(Direction == EUINavigation::Left ? -PanStep : PanStep);
		return FNavigationReply::Stop();
	}
	if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
	{
		if (const TSharedPtr<SButton> Target = NavigationTarget(Direction == EUINavigation::Up ? -1 : 1, Event.GetUserIndex()))
			return FNavigationReply::Explicit(Target);
	}
	return FNavigationReply::Stop();
}

#undef LOCTEXT_NAMESPACE
