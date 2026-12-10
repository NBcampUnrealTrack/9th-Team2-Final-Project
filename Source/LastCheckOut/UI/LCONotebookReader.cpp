#include "UI/LCONotebookWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "UI/LCONotebookListItemWidget.h"

namespace
{
	constexpr float LeftPageTextInset = 28.f;
}

bool ULCONotebookWidget::UsesEntryReader() const
{
	return EntryReader && (CurrentTab == ELCONotebookTab::Clue || CurrentTab == ELCONotebookTab::Testimony
		|| CurrentTab == ELCONotebookTab::Photo || CurrentTab == ELCONotebookTab::Deduction);
}

void ULCONotebookWidget::BuildEntryReader()
{
	// Keep the original page widths and inset only the contents of the left-hand columns.
	for (UPanelWidget* List : { Panel_EntryList.Get(), Panel_DeductionCandidates.Get() })
	{
		const UVerticalBox* Column = List ? Cast<UVerticalBox>(List->GetParent()) : nullptr;
		if (!Column) continue;
		for (UWidget* Child : Column->GetAllChildren())
		{
			UVerticalBoxSlot* PageSlot = CastChecked<UVerticalBoxSlot>(Child->Slot);
			FMargin ChildPadding = PageSlot->GetPadding();
			ChildPadding.Left += LeftPageTextInset;
			PageSlot->SetPadding(ChildPadding);
		}
	}

	if (!WidgetTree || !Switcher_Pages || !Txt_DetailDescription)
	{
		return;
	}
	UHorizontalBox* EntryPage = Cast<UHorizontalBox>(Switcher_Pages->GetChildAt(0));
	if (!EntryPage) return;

	UWidget* DetailColumn = Txt_DetailDescription;
	while (DetailColumn && DetailColumn->GetParent() != EntryPage)
	{
		DetailColumn = DetailColumn->GetParent();
	}
	if (!DetailColumn) return;

	OriginalEntryDetail = DetailColumn;
	RightEntryList = WidgetTree->ConstructWidget<UScrollBox>();
	if (const UScrollBox* ExistingList = Cast<UScrollBox>(Panel_EntryList))
	{
		RightEntryList->SetWidgetStyle(ExistingList->GetWidgetStyle());
	}
	RightEntryList->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	RightEntryList->SetVisibility(ESlateVisibility::Collapsed);
	EntryPage->InsertChildAt(EntryPage->GetChildIndex(DetailColumn), RightEntryList, DetailColumn->Slot);

	EntryReader = WidgetTree->ConstructWidget<UHorizontalBox>();
	Switcher_Pages->AddChild(EntryReader);

	auto MakeText = [this](const UTextBlock* Template)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		if (Template)
		{
			Text->SetFont(Template->GetFont());
			Text->SetColorAndOpacity(Template->GetColorAndOpacity());
		}
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Text;
	};
	auto MakeColumn = [this](const FMargin& ColumnPadding)
	{
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
		UHorizontalBoxSlot* Slot = EntryReader->AddChildToHorizontalBox(Column);
		Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Slot->SetPadding(ColumnPadding);
		return Column;
	};
	UVerticalBox* Left = MakeColumn(FMargin(0.f, 0.f, 30.f, 0.f));
	UVerticalBox* Right = MakeColumn(FMargin(30.f, 0.f, 28.f, 0.f));

	auto AddFixed = [this](UVerticalBox* Column, UWidget* Child, float Height)
	{
		USizeBox* Space = WidgetTree->ConstructWidget<USizeBox>();
		Space->SetHeightOverride(Height * DetailLineHeight);
		if (Child) Space->AddChild(Child);
		Column->AddChildToVerticalBox(Space);
		return Space;
	};
	auto AddBody = [this](UVerticalBox* Column, float LeftInset)
	{
		UBorder* Area = WidgetTree->ConstructWidget<UBorder>();
		Area->SetBrushColor(FLinearColor::Transparent);
		Area->SetPadding(FMargin(LeftInset, 0.f, 0.f, 0.f));
		Area->SetVerticalAlignment(VAlign_Fill);
		Area->SetClipping(EWidgetClipping::ClipToBounds);
		UVerticalBox* Body = WidgetTree->ConstructWidget<UVerticalBox>();
		Area->AddChild(Body);
		Column->AddChildToVerticalBox(Area)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		return Body;
	};
	UOverlay* Heading = WidgetTree->ConstructWidget<UOverlay>();
	if (const UImage* OriginalStroke = Cast<UImage>(GetWidgetFromName(TEXT("Img_Ov_PageTitleStroke"))))
	{
		UImage* Stroke = WidgetTree->ConstructWidget<UImage>();
		Stroke->SetBrush(OriginalStroke->GetBrush());
		Stroke->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* StrokeSlot = Heading->AddChildToOverlay(Stroke);
		StrokeSlot->SetHorizontalAlignment(HAlign_Fill);
		StrokeSlot->SetVerticalAlignment(VAlign_Bottom);
		StrokeSlot->SetPadding(FMargin(-6.f, 0.f, 6.f, 8.f));
	}
	ReaderTitle = MakeText(Txt_PageTitle ? Txt_PageTitle.Get() : Txt_DetailTitle.Get());
	ReaderTitle->SetFontSize(ReaderTitle->GetFont().Size * 0.86f);
	ReaderTitle->SetAutoWrapText(false);
	Heading->AddChildToOverlay(ReaderTitle)->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));

	UScaleBox* HeadingFit = WidgetTree->ConstructWidget<UScaleBox>();
	HeadingFit->SetStretch(EStretch::ScaleToFitX);
	HeadingFit->SetStretchDirection(EStretchDirection::DownOnly);
	UScaleBoxSlot* HeadingSlot = CastChecked<UScaleBoxSlot>(HeadingFit->AddChild(Heading));
	HeadingSlot->SetHorizontalAlignment(HAlign_Left);
	HeadingSlot->SetVerticalAlignment(VAlign_Top);
	USizeBox* HeadingSpace = AddFixed(Left, HeadingFit, 2.f);
	USizeBoxSlot* HeadingFitSlot = CastChecked<USizeBoxSlot>(HeadingFit->Slot);
	HeadingFitSlot->SetHorizontalAlignment(HAlign_Fill);
	HeadingFitSlot->SetVerticalAlignment(VAlign_Top);
	CastChecked<UVerticalBoxSlot>(HeadingSpace->Slot)->SetPadding(FMargin(LeftPageTextInset, 0.f, 12.f, 0.f));
	// Begin body text on the second ruled line of the right-hand page.
	AddFixed(Right, nullptr, 1.f);
	UOverlay* Photo = WidgetTree->ConstructWidget<UOverlay>();
	const auto CopyPhotoBrush = [this, Photo](FName Name, const FMargin& Insets)
	{
		if (const UImage* Original = Cast<UImage>(GetWidgetFromName(Name)))
		{
			UImage* Decoration = WidgetTree->ConstructWidget<UImage>();
			Decoration->SetBrush(Original->GetBrush());
			Decoration->SetVisibility(ESlateVisibility::HitTestInvisible);
			UOverlaySlot* Slot = Photo->AddChildToOverlay(Decoration);
			Slot->SetHorizontalAlignment(HAlign_Fill);
			Slot->SetVerticalAlignment(VAlign_Fill);
			Slot->SetPadding(Insets);
		}
	};
	const FMargin PhotoInsets(19.f, 33.f, 20.f, 42.f);
	CopyPhotoBrush(TEXT("Img_DetailBG"), PhotoInsets);
	UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	UOverlaySlot* ImageSlot = Photo->AddChildToOverlay(Scale);
	ImageSlot->SetHorizontalAlignment(HAlign_Fill);
	ImageSlot->SetVerticalAlignment(VAlign_Fill);
	ImageSlot->SetPadding(PhotoInsets);
	ReaderPhoto = WidgetTree->ConstructWidget<UImage>();
	Scale->SetContent(ReaderPhoto);
	CopyPhotoBrush(TEXT("Img_DetailFrame"), FMargin(0.f));
	ReaderPhotoFrame = AddFixed(Left, Photo, 8.f);
	ReaderPhotoFrame->SetWidthOverride(400.f);
	CastChecked<UVerticalBoxSlot>(ReaderPhotoFrame->Slot)->SetHorizontalAlignment(HAlign_Center);
	ReaderPhotoFrame->SetVisibility(ESlateVisibility::Collapsed);
	ReaderMeta = MakeText(Txt_DetailMeta);
	ReaderMeta->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	USizeBox* MetaSpace = AddFixed(Left, ReaderMeta, 1.f);
	CastChecked<UVerticalBoxSlot>(MetaSpace->Slot)->SetPadding(FMargin(LeftPageTextInset, 0.f, 0.f, 0.f));
	ReaderLeftBody = AddBody(Left, LeftPageTextInset);
	ReaderRightBody = AddBody(Right, 0.f);

	auto AddButton = [this, &MakeText](UHorizontalBox* Footer, const UButton* Template, FName TextKey, TObjectPtr<UImage>& Focus)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>();
		if (Template) Button->SetStyle(Template->GetStyle());
		UTextBlock* Text = MakeText(Txt_DetailDescription);
		Text->SetText(GetUIText(TextKey));
		UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>();
		Content->AddChildToOverlay(Text);
		Focus = WidgetTree->ConstructWidget<UImage>();
		if (Img_Focus_DetailPrev) Focus->SetBrush(Img_Focus_DetailPrev->GetBrush());
		Focus->SetVisibility(ESlateVisibility::Hidden);
		UOverlaySlot* FocusSlot = Content->AddChildToOverlay(Focus);
		FocusSlot->SetPadding(FMargin(-8.f, -3.f));
		FocusSlot->SetHorizontalAlignment(HAlign_Fill);
		FocusSlot->SetVerticalAlignment(VAlign_Fill);
		Button->AddChild(Content);
		Button->OnHovered.AddDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);
		Button->OnUnhovered.AddDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);
		Footer->AddChildToHorizontalBox(Button);
		return Button;
	};
	UHorizontalBox* LeftFooter = WidgetTree->ConstructWidget<UHorizontalBox>();
	CastChecked<UVerticalBoxSlot>(AddFixed(Left, LeftFooter, 1.f)->Slot)->SetHorizontalAlignment(HAlign_Center);
	ReaderBack = AddButton(LeftFooter, Btn_DetailPrev, TEXT("NOTEBOOK_READER_LIST"), ReaderBackFocus);
	ReaderBack->OnClicked.AddDynamic(this, &ThisClass::ReturnToEntryList);

	UHorizontalBox* RightFooter = WidgetTree->ConstructWidget<UHorizontalBox>();
	CastChecked<UVerticalBoxSlot>(AddFixed(Right, RightFooter, 1.f)->Slot)->SetHorizontalAlignment(HAlign_Center);
	ReaderPrev = AddButton(RightFooter, Btn_DetailPrev, TEXT("NOTEBOOK_PAGE_PREV"), ReaderPrevFocus);
	ReaderPrev->OnClicked.AddDynamic(this, &ThisClass::ShowPreviousReaderPage);
	ReaderPageNumber = MakeText(Txt_DetailPage);
	RightFooter->AddChildToHorizontalBox(ReaderPageNumber)->SetPadding(FMargin(14.f, 0.f));
	ReaderNext = AddButton(RightFooter, Btn_DetailNext, TEXT("NOTEBOOK_PAGE_NEXT"), ReaderNextFocus);
	ReaderNext->OnClicked.AddDynamic(this, &ThisClass::ShowNextReaderPage);
}

void ULCONotebookWidget::OpenEntryReader(int32 ItemIndex)
{
	if (!CurrentEntries.IsValidIndex(ItemIndex) || !UsesEntryReader()) return;
	SetEditingSearch(nullptr);
	CancelReadDwell();
	SelectedEntryIndex = ItemIndex;
	const FLCONotebookEntry& Entry = CurrentEntries[ItemIndex];
	ReaderTitle->SetText(GetEntryTitle(Entry));
	ReaderMeta->SetText(BuildDetailMetaText(Entry));
	ReaderDescription = GetEntryDescription(Entry).ToString();

	UTexture2D* Texture = ULCOPhotoSubsystem::ResolveEntryImage(this, Entry);
	ReaderPhotoFrame->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (Texture)
	{
		ULCONotebookListItemWidget::SetFittedTexture(ReaderPhoto, Texture, 0.95f);
	}
	MarkEntryReadAt(ItemIndex);
	bEntryReaderOpen = true;
	ReaderPage = 0;
	ReaderLeftSize = ReaderRightSize = FVector2D::ZeroVector;
	Switcher_Pages->SetActiveWidget(EntryReader);
	UpdateReaderPages(true);
	FocusInitialNextTick();
}

void ULCONotebookWidget::ReturnToEntryList()
{
	if (!bEntryReaderOpen) return;
	bEntryReaderOpen = false;
	Switcher_Pages->SetActiveWidgetIndex(0);
	FocusInitialNextTick();
}

void ULCONotebookWidget::ShowPreviousReaderPage()
{
	if (ReaderPage == 0) return;
	--ReaderPage;
	UpdateReaderPages(true);
}

void ULCONotebookWidget::ShowNextReaderPage()
{
	++ReaderPage;
	UpdateReaderPages(true);
}

void ULCONotebookWidget::UpdateReaderPages(bool bForce)
{
	const FVector2D Left = ReaderLeftBody->GetCachedGeometry().GetLocalSize();
	const FVector2D Right = ReaderRightBody->GetCachedGeometry().GetLocalSize();
	if (!bForce && Left.Equals(ReaderLeftSize, 1.0) && Right.Equals(ReaderRightSize, 1.0)) return;
	ReaderLeftSize = Left;
	ReaderRightSize = Right;

	const float Spacing = FMath::Max(1.f, DetailLineHeight);
	const float Width = Left.X > 10.f && Right.X > 10.f ? FMath::Min(Left.X, Right.X) : DetailTextWidthFallback;
	const bool bHasMeasuredLayout = Right.Y > Spacing;
	const int32 LeftCount = bHasMeasuredLayout ? FMath::FloorToInt(Left.Y / Spacing) : 6;
	const int32 RightCount = bHasMeasuredLayout ? FMath::FloorToInt(Right.Y / Spacing) : 15;
	const int32 SpreadLines = LeftCount + RightCount;
	const TArray<FString> Lines = WrapTextLines(ReaderDescription, Width * 0.97f, Txt_DetailDescription->GetFont());
	const int32 PageCount = FMath::Max(1, FMath::DivideAndRoundUp(Lines.Num(), SpreadLines));
	const ESlateVisibility PagerVisibility = PageCount > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	ReaderPrev->SetVisibility(PagerVisibility);
	ReaderPageNumber->SetVisibility(PagerVisibility);
	ReaderNext->SetVisibility(PagerVisibility);
	ReaderPage = FMath::Clamp(ReaderPage, 0, PageCount - 1);

	auto FillPage = [this, &Lines, Spacing](UVerticalBox* Body, int32 Start, int32 Count)
	{
		Body->ClearChildren();
		const int32 End = FMath::Min(Start + Count, Lines.Num());
		for (int32 Index = Start; Index < End; ++Index)
		{
			UTextBlock* Line = WidgetTree->ConstructWidget<UTextBlock>();
			Line->SetFont(Txt_DetailDescription->GetFont());
			Line->SetColorAndOpacity(Txt_DetailDescription->GetColorAndOpacity());
			Line->SetText(FText::FromString(Lines[Index]));
			USizeBox* Ruler = WidgetTree->ConstructWidget<USizeBox>();
			Ruler->SetHeightOverride(Spacing);
			Ruler->SetContent(Line);
			Body->AddChildToVerticalBox(Ruler);
		}
	};
	const int32 FirstLine = ReaderPage * SpreadLines;
	FillPage(ReaderLeftBody, FirstLine, LeftCount);
	FillPage(ReaderRightBody, FirstLine + LeftCount, RightCount);
	ReaderPageNumber->SetText(FText::Format(NSLOCTEXT("Notebook", "ReaderPageNumber", "{0} / {1}"),
		FText::AsNumber(ReaderPage + 1), FText::AsNumber(PageCount)));
	const bool bHadPreviousFocus = ReaderPrev->HasUserFocus(GetOwningPlayer());
	const bool bHadNextFocus = ReaderNext->HasUserFocus(GetOwningPlayer());
	ReaderPrev->SetIsEnabled(ReaderPage > 0);
	ReaderNext->SetIsEnabled(ReaderPage + 1 < PageCount);
	if ((bHadPreviousFocus && !ReaderPrev->GetIsEnabled()) || (bHadNextFocus && !ReaderNext->GetIsEnabled()))
	{
		UButton* NewFocus = ReaderPrev->GetIsEnabled() ? ReaderPrev.Get()
			: (ReaderNext->GetIsEnabled() ? ReaderNext.Get() : ReaderBack.Get());
		NewFocus->SetUserFocus(GetOwningPlayer());
	}
}
