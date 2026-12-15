#include "UI/LCONotebookListItemWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/SizeBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/ScaleBox.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/BorderSlot.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "UObject/Package.h"

void ULCONotebookTagClickProxy::HandleClicked()
{
	if (ULCONotebookListItemWidget* OwnerWidget = Owner.Get())
	{
		OwnerWidget->NotifyTagClicked(TagKey);
	}
}

ULCONotebookListItemWidget::ULCONotebookListItemWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 태그 버튼 기본 모양: 배경 없음 (Btn_Item과 같은 방식으로 색만 바뀜)
	TagButtonStyle.Normal.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
	TagButtonStyle.Hovered.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.08f));
	TagButtonStyle.Pressed.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.15f));
	TagButtonStyle.NormalPadding = FMargin(2.f, 0.f);
	TagButtonStyle.PressedPadding = FMargin(2.f, 0.f);
}

void ULCONotebookListItemWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Btn_Item)
	{
		Btn_Item->OnClicked.RemoveDynamic(this, &ThisClass::HandleItemClicked);
		Btn_Item->OnClicked.AddDynamic(this, &ThisClass::HandleItemClicked);
	}

	// 회색 해제 시 돌아갈 원래 색
	NormalColorAndOpacity = GetColorAndOpacity();

	// 체크박스는 목표 탭에서만 (기본 숨김)
	UpdateCheckbox();

	// SetTags를 부르기 전(지도 버튼 등)에는 태그 줄을 접어 둠
	if (Panel_Tags)
	{
		Panel_Tags->ClearChildren();
		Panel_Tags->SetVisibility(ESlateVisibility::Collapsed);
	}

	ApplyFocusVisual();
}

void ULCONotebookListItemWidget::FocusItem()
{
	if (Btn_Item)
	{
		Btn_Item->SetKeyboardFocus();
	}
	else
	{
		SetKeyboardFocus();
	}
}

void ULCONotebookListItemWidget::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnAddedToFocusPath(InFocusEvent);
	bFocused = true;
	ApplyFocusVisual();

	// 방향키로 옮겨 왔을 때만 알림 (수첩이 상세를 따라 바꿈)
	if (InFocusEvent.GetCause() == EFocusCause::Navigation)
	{
		OnItemFocused.Broadcast(ItemIndex);
	}
}

void ULCONotebookListItemWidget::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnRemovedFromFocusPath(InFocusEvent);
	bFocused = false;
	ApplyFocusVisual();
	OnItemUnfocused.Broadcast(ItemIndex);
}

void ULCONotebookListItemWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bHovered = true;
	ApplyFocusVisual();
}

void ULCONotebookListItemWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bHovered = false;
	ApplyFocusVisual();
}

void ULCONotebookListItemWidget::ApplyFocusVisual()
{
	if (bObjectiveCardStyle)
	{
		if (Img_Focus) Img_Focus->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (bArrowUnderlineStyle)
	{
		if (Img_Focus) Img_Focus->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (Img_Focus)
	{
		Img_Focus->SetVisibility((bFocused && !bHovered) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void ULCONotebookListItemWidget::SetItemData(int32 InItemIndex, const FText& InTitle, bool bInIsNew)
{
	ItemIndex = InItemIndex;

	BaseTitle = InTitle;
	ApplyTitleText();

	SetIsNew(bInIsNew);
	SetSelected(false);
}

void ULCONotebookListItemWidget::AddCombinePracticePin(const FSlateBrush& PinBrush)
{
	if (!WidgetTree || !WidgetTree->RootWidget) return;

	UWidget* ItemContent = WidgetTree->RootWidget;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UImage* Pin = WidgetTree->ConstructWidget<UImage>();
	FSlateBrush Brush = PinBrush;
	Brush.SetImageSize(FVector2D(14.f, 14.f));
	Pin->SetBrush(Brush);
	Pin->SetVisibility(ESlateVisibility::HitTestInvisible);

	UHorizontalBoxSlot* PinSlot = Row->AddChildToHorizontalBox(Pin);
	PinSlot->SetPadding(FMargin(0.f, 0.f, 7.f, 0.f));
	PinSlot->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(ItemContent)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	WidgetTree->RootWidget = Row;
}

void ULCONotebookListItemWidget::SetSelected(bool bInSelected)
{
	if (bObjectiveCardStyle)
	{
		ApplyObjectiveCardSelected(bInSelected);
		OnSelectedChanged(bInSelected);
		return;
	}
	if (bArrowUnderlineStyle)
	{
		if (Img_Selected) Img_Selected->SetVisibility(ESlateVisibility::Collapsed);
		if (Txt_Arrow) Txt_Arrow->SetVisibility(bInSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (Img_Underline) Img_Underline->SetVisibility(bInSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		// 선택 안 된 항목은 흐린 잉크
		if (Txt_Title)
		{
			const FLinearColor Ink = ArrowStyleInkColor.GetSpecifiedColor();
			Txt_Title->SetColorAndOpacity(bInSelected ? ArrowStyleInkColor : FSlateColor(FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * 0.5f)));
		}
		OnSelectedChanged(bInSelected);
		return;
	}
	if (Img_Selected)
	{
		Img_Selected->SetVisibility(bInSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	OnSelectedChanged(bInSelected);
}

void ULCONotebookListItemWidget::SetIsNew(bool bInIsNew)
{
	if (Img_NewMark)
	{
		Img_NewMark->SetVisibility(bInIsNew ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void ULCONotebookListItemWidget::SetDone(bool bInDone)
{
	if (bIsDone == bInDone)
	{
		return;
	}

	bIsDone = bInDone;
	SetColorAndOpacity(bIsDone ? NormalColorAndOpacity * DoneTint : NormalColorAndOpacity);
	ApplyTitleText();
	UpdateCheckbox();
	OnDoneChanged(bIsDone);
}

void ULCONotebookListItemWidget::SetThumbnail(UTexture2D* InTexture)
{
	bHasThumbnail = (InTexture != nullptr);
	if (!Img_Thumb)
	{
		return;
	}

	if (InTexture)
	{
		SetFittedTexture(Img_Thumb, InTexture, 0.94f);
		Img_Thumb->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Img_Thumb->SetVisibility(ESlateVisibility::Hidden);
	}
}

void ULCONotebookListItemWidget::SetFittedTexture(UImage* Image, UTexture2D* Texture, float IconScale)
{
	if (!Image || !Texture)
	{
		return;
	}

	// WBP에서 Image를 ScaleBox로 감싸 두었다 (SB_Thumb / SB_DetailImage / SB_DeductionSlot1·2)
	UScaleBox* Box = Cast<UScaleBox>(Image->GetParent());

	Image->SetBrushFromTexture(Texture, /*bMatchSize=*/true);

	// 사진 / 아이콘 판단: 정사각 여부가 아니라 "카메라로 찍은 사진인지"로 판단
	// (예전에는 정사각이 아니면 사진으로 보고 꽉 채워서, 거의 정사각인 증거 아이콘의 위아래가 잘렸음)
	// 촬영 사진은 ULCOPhotoSubsystem이 런타임에 만든 임시 텍스처 → 서브시스템 목록 또는 임시 패키지로 확인
	bool bCapturedPhoto = Texture->GetOutermost() == GetTransientPackage();
	if (!bCapturedPhoto)
	{
		if (const ULCOPhotoSubsystem* PhotoSubsystem = ULCOPhotoSubsystem::Get(Image))
		{
			bCapturedPhoto = PhotoSubsystem->IsCapturedPhoto(Texture);
		}
	}

	if (Box)
	{
		Box->SetStretch(bCapturedPhoto ? EStretch::ScaleToFill : EStretch::ScaleToFit);
	}
	Image->SetRenderScale(FVector2D(bCapturedPhoto ? 1.f : IconScale));
}

void ULCONotebookListItemWidget::SetPlaceholderIcon(UTexture2D* InIcon)
{
	if (!Img_ThumbIcon)
	{
		return;
	}

	const bool bShow = InIcon && !bHasThumbnail;
	if (bShow)
	{
		Img_ThumbIcon->SetBrushFromTexture(InIcon);
	}
	Img_ThumbIcon->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void ULCONotebookListItemWidget::SetSubtitle(const FText& InSubtitle)
{
	if (!Txt_Sub)
	{
		return;
	}

	Txt_Sub->SetText(InSubtitle);
	Txt_Sub->SetVisibility(InSubtitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void ULCONotebookListItemWidget::ConfigureObjectiveLine(float Pitch, const FSlateFontInfo& Font, const FSlateColor& Color)
{
	if (!WidgetTree || !Btn_Item || !Txt_Title) return;
	// Reuse the template's selection/focus brushes and button events, removing its variable padding.
	USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>();
	Bounds->SetHeightOverride(Pitch);
	Bounds->SetClipping(EWidgetClipping::ClipToBounds);
	UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>();
	Bounds->SetContent(Layers);
	WidgetTree->RootWidget = Bounds;
	for (UImage* Image : {Img_Selected.Get(), Img_Focus.Get()})
	{
		if (!Image) continue;
		Image->RemoveFromParent();
		UOverlaySlot* Layer = Layers->AddChildToOverlay(Image);
		Layer->SetHorizontalAlignment(HAlign_Fill);
		Layer->SetVerticalAlignment(VAlign_Fill);
	}
	Btn_Item->RemoveFromParent();
	FButtonStyle Style = Btn_Item->GetStyle();
	Style.NormalPadding = Style.PressedPadding = FMargin(0.f);
	Btn_Item->SetStyle(Style);
	UOverlaySlot* ButtonSlot = Layers->AddChildToOverlay(Btn_Item);
	ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
	ButtonSlot->SetVerticalAlignment(VAlign_Fill);
	UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
	Btn_Item->SetContent(Content);
	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Content->Slot))
	{
		ContentSlot->SetPadding(FMargin(0.f));
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Top);
	}
	if (bShowCheckbox)
	{
		USizeBox* CheckBounds = WidgetTree->ConstructWidget<USizeBox>();
		CheckBounds->SetWidthOverride(Pitch * 0.65f);
		CheckBounds->SetHeightOverride(Pitch);
		UOverlay* Check = WidgetTree->ConstructWidget<UOverlay>();
		CheckBounds->SetContent(Check);
		for (UImage* Image : {Img_CheckBox.Get(), Img_CheckMark.Get()})
		{
			if (!Image) continue;
			Image->RemoveFromParent();
			UOverlaySlot* CheckImageSlot = Check->AddChildToOverlay(Image);
			CheckImageSlot->SetHorizontalAlignment(HAlign_Center);
			CheckImageSlot->SetVerticalAlignment(VAlign_Center);
		}
		Content->AddChild(CheckBounds);
	}
	Txt_Title->RemoveFromParent();
	Txt_Title->SetFont(Font);
	Txt_Title->SetColorAndOpacity(Color);
	Txt_Title->SetMargin(FMargin(0.f));
	Txt_Title->SetAutoWrapText(false);
	Txt_Title->SetWrapTextAt(0.f);
	Txt_Title->SetLineHeightPercentage(1.f);
	Txt_Title->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* TitleSlot = Content->AddChildToHorizontalBox(Txt_Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Top);
	// 체크박스와 글자 사이 간격
	if (bShowCheckbox) TitleSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
}

void ULCONotebookListItemWidget::ConfigureArrowUnderlineStyle(const FLinearColor& AccentColor, const FSlateBrush* StrokeBrush, const FLinearColor& StrokeColor)
{
	if (bArrowUnderlineStyle || !WidgetTree || !Btn_Item || !Txt_Title) return;
	UHorizontalBox* Content = Cast<UHorizontalBox>(Btn_Item->GetContent());
	if (!Content) return;
	bArrowUnderlineStyle = true;
	if (Img_Selected) Img_Selected->SetVisibility(ESlateVisibility::Collapsed);
	if (Img_Focus) Img_Focus->SetVisibility(ESlateVisibility::Collapsed);

	// 왼쪽 정렬
	Txt_Title->SetJustification(ETextJustify::Left);
	ArrowStyleInkColor = Txt_Title->GetColorAndOpacity();

	// ▶ (선택 안 됐을 때도 자리는 차지 → 글자 위치가 흔들리지 않음)
	Txt_Arrow = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo ArrowFont = Txt_Title->GetFont();
	ArrowFont.Size = FMath::Max(8, FMath::RoundToInt(ArrowFont.Size * 0.6f));
	Txt_Arrow->SetFont(ArrowFont);
	Txt_Arrow->SetColorAndOpacity(FSlateColor(AccentColor));
	Txt_Arrow->SetText(FText::FromString(TEXT("\u25B6")));
	Content->InsertChildAt(0, Txt_Arrow);
	if (UHorizontalBoxSlot* ArrowSlot = Cast<UHorizontalBoxSlot>(Txt_Arrow->Slot))
	{
		ArrowSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		ArrowSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 제목 + 밑줄 (밑줄 길이 = 글자 길이)
	UHorizontalBoxSlot* OldTitleSlot = Cast<UHorizontalBoxSlot>(Txt_Title->Slot);
	const int32 TitleIndex = Content->GetChildIndex(Txt_Title);
	Txt_Title->RemoveFromParent();
	UOverlay* TitleStack = WidgetTree->ConstructWidget<UOverlay>();
	Img_Underline = WidgetTree->ConstructWidget<UImage>();
	if (StrokeBrush)
	{
		// 붓선: 글자 아래쪽 절반에 깔아 형광펜으로 그은 느낌 (글자보다 뒤)
		FSlateBrush Stroke = *StrokeBrush;
		Img_Underline->SetBrush(Stroke);
		Img_Underline->SetColorAndOpacity(StrokeColor);
		UOverlaySlot* StrokeSlot = TitleStack->AddChildToOverlay(Img_Underline);
		StrokeSlot->SetHorizontalAlignment(HAlign_Fill);
		StrokeSlot->SetVerticalAlignment(VAlign_Fill);
		StrokeSlot->SetPadding(FMargin(-6.f, 14.f, -10.f, 0.f));
	}
	else
	{
		FSlateBrush LineBrush;
		LineBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		LineBrush.TintColor = FSlateColor(FLinearColor::White);
		LineBrush.OutlineSettings.CornerRadii = FVector4(1.5f, 1.5f, 1.5f, 1.5f);
		LineBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		LineBrush.ImageSize = FVector2D(1.f, 3.f);
		Img_Underline->SetBrush(LineBrush);
		Img_Underline->SetColorAndOpacity(FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, AccentColor.A * 0.85f));
		UOverlaySlot* LineSlot = TitleStack->AddChildToOverlay(Img_Underline);
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetVerticalAlignment(VAlign_Bottom);
		LineSlot->SetPadding(FMargin(-2.f, 0.f, -4.f, 2.f));
	}
	UOverlaySlot* TextSlot = TitleStack->AddChildToOverlay(Txt_Title);
	TextSlot->SetHorizontalAlignment(HAlign_Left);
	TextSlot->SetVerticalAlignment(VAlign_Center);
	Content->InsertChildAt(FMath::Max(0, TitleIndex), TitleStack);
	if (UHorizontalBoxSlot* StackSlot = Cast<UHorizontalBoxSlot>(TitleStack->Slot))
	{
		StackSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		StackSlot->SetHorizontalAlignment(HAlign_Left);
		StackSlot->SetVerticalAlignment(VAlign_Center);
	}
	(void)OldTitleSlot;
	SetSelected(false);
}

void ULCONotebookListItemWidget::SetStamp(const FText& StampText, const FLinearColor& StampColor)
{
	if (!WidgetTree || !Btn_Item || !Txt_Title) return;
	UHorizontalBox* Content = Cast<UHorizontalBox>(Btn_Item->GetContent());
	if (!Content) return;
	if (!StampWidget)
	{
		UBorder* Stamp = WidgetTree->ConstructWidget<UBorder>();
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(FLinearColor::Transparent);
		Brush.OutlineSettings.CornerRadii = FVector4(3.f, 3.f, 3.f, 3.f);
		Brush.OutlineSettings.Width = 2.f;
		Brush.OutlineSettings.Color = FSlateColor(StampColor);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.bUseBrushTransparency = false;
		Stamp->SetBrush(Brush);
		Stamp->SetPadding(FMargin(8.f, 0.f, 8.f, 0.f));
		Stamp->SetHorizontalAlignment(HAlign_Center);
		Stamp->SetVerticalAlignment(VAlign_Center);
		Txt_Stamp = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo StampFont = Txt_Title->GetFont();
		StampFont.Size = FMath::Max(8, FMath::RoundToInt(StampFont.Size * 0.8f));
		Txt_Stamp->SetFont(StampFont);
		Txt_Stamp->SetColorAndOpacity(FSlateColor(StampColor));
		Stamp->SetContent(Txt_Stamp);
		// 손으로 찍은 도장처럼 살짝 기울임
		Stamp->SetRenderTransformAngle(-6.f);
		Content->AddChild(Stamp);
		if (UHorizontalBoxSlot* StampSlot = Cast<UHorizontalBoxSlot>(Stamp->Slot))
		{
			StampSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
			StampSlot->SetVerticalAlignment(VAlign_Center);
		}
		StampWidget = Stamp;
	}
	Txt_Stamp->SetText(StampText);
	StampWidget->SetVisibility(StampText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void ULCONotebookListItemWidget::ConfigureObjectiveCard(const FText& Subtitle, const FSlateFontInfo& TitleFont, const FSlateFontInfo& SubFont, const FSlateColor& Ink)
{
	if (!WidgetTree || !Btn_Item || !Txt_Title) return;
	CardInk = Ink.GetSpecifiedColor();

	auto Solid = [](const FLinearColor& Color, float Radius)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
	};

	if (!bObjectiveCardStyle)
	{
		bObjectiveCardStyle = true;
		for (UImage* Image : {Img_Selected.Get(), Img_Focus.Get(), Img_NewMark.Get(), Img_CheckBox.Get(), Img_CheckMark.Get()})
		{
			if (Image) Image->SetVisibility(ESlateVisibility::Collapsed);
		}

		// 루트 = 카드(뒤) + 투명 버튼(앞, 클릭 / 포커스)
		UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>();
		WidgetTree->RootWidget = Layers;
		CardRoot = Layers;

		CardBorder = WidgetTree->ConstructWidget<UBorder>();
		CardBorder->SetPadding(FMargin(0.f));
		UOverlaySlot* CardSlot = Layers->AddChildToOverlay(CardBorder);
		CardSlot->SetHorizontalAlignment(HAlign_Fill);
		CardSlot->SetVerticalAlignment(VAlign_Fill);

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		CardBorder->SetContent(Row);

		// 왼쪽 붉은 띠 (선택일 때만)
		USizeBox* AccentBox = WidgetTree->ConstructWidget<USizeBox>();
		AccentBox->SetWidthOverride(5.f);
		UBorder* Accent = WidgetTree->ConstructWidget<UBorder>();
		Accent->SetBrush(Solid(FLinearColor(0.62f, 0.13f, 0.11f, 0.95f), 1.f));
		AccentBox->SetContent(Accent);
		if (UHorizontalBoxSlot* AccentSlot = Row->AddChildToHorizontalBox(AccentBox))
		{
			AccentSlot->SetVerticalAlignment(VAlign_Fill);
		}
		CardAccent = AccentBox;

		UVerticalBox* Texts = WidgetTree->ConstructWidget<UVerticalBox>();
		if (UHorizontalBoxSlot* TextsSlot = Row->AddChildToHorizontalBox(Texts))
		{
			TextsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TextsSlot->SetPadding(FMargin(16.f, 10.f, 14.f, 12.f));
		}
		Txt_Title->RemoveFromParent();
		Txt_Title->SetMargin(FMargin(0.f));
		Txt_Title->SetJustification(ETextJustify::Left);
		Txt_Title->SetAutoWrapText(true);
		Txt_Title->SetWrapTextAt(0.f);
		Txt_Title->SetLineHeightPercentage(1.f);
		Txt_Title->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
		Texts->AddChildToVerticalBox(Txt_Title);
		Txt_CardSub = WidgetTree->ConstructWidget<UTextBlock>();
		Txt_CardSub->SetAutoWrapText(true);
		if (UVerticalBoxSlot* SubSlot = Texts->AddChildToVerticalBox(Txt_CardSub))
		{
			SubSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
		}

		// 버튼은 투명하게 맨 앞 (클릭 / 패드 포커스는 그대로)
		Btn_Item->RemoveFromParent();
		FButtonStyle Style = Btn_Item->GetStyle();
		FSlateBrush None;
		None.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormal(None);
		Style.SetHovered(None);
		Style.SetPressed(None);
		Style.SetDisabled(None);
		Style.NormalPadding = Style.PressedPadding = FMargin(0.f);
		Btn_Item->SetStyle(Style);
		UOverlaySlot* ButtonSlot = Layers->AddChildToOverlay(Btn_Item);
		ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
		ButtonSlot->SetVerticalAlignment(VAlign_Fill);
	}

	Txt_Title->SetFont(TitleFont);
	Txt_CardSub->SetFont(SubFont);
	Txt_CardSub->SetText(Subtitle);
	Txt_CardSub->SetVisibility(Subtitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	ApplyObjectiveCardSelected(false);
}

void ULCONotebookListItemWidget::ApplyObjectiveCardSelected(bool bSelected)
{
	if (!bObjectiveCardStyle || !CardBorder) return;
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(2.f, 2.f, 2.f, 2.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	if (bSelected)
	{
		// 밝은 메모 카드 + 은은한 테두리 (오른쪽 페이지 카드와 같은 종이색)
		Brush.TintColor = FSlateColor(FLinearColor(0.985f, 0.962f, 0.902f, 1.f));
		Brush.OutlineSettings.Width = 1.f;
		Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.12f));
	}
	else
	{
		// 흐린 카드 + 연한 테두리
		Brush.TintColor = FSlateColor(FLinearColor(0.93f, 0.89f, 0.80f, 0.55f));
		Brush.OutlineSettings.Width = 1.f;
		Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.55f, 0.48f, 0.38f, 0.35f));
	}
	Brush.OutlineSettings.bUseBrushTransparency = false;
	CardBorder->SetBrush(Brush);
	if (CardAccent) CardAccent->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (CardRoot)
	{
		CardRoot->SetRenderTransformAngle(bSelected ? -1.f : 0.f);
		CardRoot->SetRenderTranslation(FVector2D(bSelected ? 10.f : 0.f, 0.f));
	}
	const FLinearColor Ink = CardInk;
	if (Txt_Title) Txt_Title->SetColorAndOpacity(FSlateColor(bSelected ? Ink : FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * 0.55f)));
	if (Txt_CardSub) Txt_CardSub->SetColorAndOpacity(FSlateColor(FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * (bSelected ? 0.75f : 0.45f))));
}

void ULCONotebookListItemWidget::SetCheckboxVisible(bool bInVisible)
{
	bShowCheckbox = bInVisible;
	UpdateCheckbox();
}

void ULCONotebookListItemWidget::UpdateCheckbox()
{
	if (Img_CheckBox)
	{
		Img_CheckBox->SetVisibility(bShowCheckbox ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (Img_CheckMark)
	{
		Img_CheckMark->SetVisibility(!bShowCheckbox ? ESlateVisibility::Collapsed : (bIsDone ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden));
	}
}

void ULCONotebookListItemWidget::ApplyTitleText()
{
	if (!Txt_Title)
	{
		return;
	}

	FText Suffix;
	if (bIsDone && !DoneSuffixTextKey.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
		{
			Suffix = Localization->GetUIText(DoneSuffixTextKey);
			// UI.csv에 키가 없으면 키 이름이 그대로 오므로 붙이지 않음
			if (Suffix.ToString() == DoneSuffixTextKey.ToString())
			{
				Suffix = FText::GetEmpty();
			}
		}
	}

	FText Title = BaseTitle;
	const UGameInstance* GI = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Loc = GI ? GI->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		if (bObjectiveSubquest) Title = FText::Format(FText::FromString(TEXT("{0} {1}")), Loc->GetUIText(TEXT("NOTEBOOK_OBJECTIVE_SUBQUEST_TAG")), Title);
		if (bObjectiveTracking && !bIsDone) Title = FText::Format(FText::FromString(TEXT("{0} ({1})")), Title, Loc->GetUIText(TEXT("NOTEBOOK_OBJECTIVE_TRACKING")));
	}
	Txt_Title->SetText(Suffix.IsEmpty() ? Title : FText::Format(FText::FromString(TEXT("{0} {1}")), Title, Suffix));

	UpdateStrikeLine();
}

void ULCONotebookListItemWidget::SetStrikethrough(bool bInStrikethrough)
{
	bStrikethrough = bInStrikethrough;

	// 끄는 경우엔 감싸기를 새로 만들 필요 없음 (한 번도 켠 적 없는 항목은 구조 그대로)
	if (bStrikethrough)
	{
		EnsureStrikeLine();
	}
	UpdateStrikeLine();
}

bool ULCONotebookListItemWidget::EnsureStrikeLine()
{
	if (TitleStrikeLine)
	{
		return true;
	}
	if (!Txt_Title || !WidgetTree)
	{
		return false;
	}

	UPanelWidget* Parent = Txt_Title->GetParent();
	const int32 ChildIndex = Parent ? Parent->GetChildIndex(Txt_Title) : INDEX_NONE;
	if (ChildIndex == INDEX_NONE)
	{
		return false;
	}

	// Txt_Title 자리(슬롯 설정 유지)에 겹침 패널을 넣고, 그 안에 [제목 글자 + 취소선]
	UOverlay* TitleOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	Parent->RemoveChildAt(ChildIndex);
	Parent->InsertChildAt(ChildIndex, TitleOverlay);
	Txt_Title->Slot = nullptr;

	if (UOverlaySlot* TextSlot = TitleOverlay->AddChildToOverlay(Txt_Title))
	{
		TextSlot->SetHorizontalAlignment(HAlign_Fill);
		TextSlot->SetVerticalAlignment(VAlign_Fill);
	}

	TitleStrikeLine = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	TitleStrikeLine->SetColorAndOpacity(StrikeColor);
	TitleStrikeLine->SetVisibility(ESlateVisibility::Collapsed);
	if (UOverlaySlot* StrikeSlot = TitleOverlay->AddChildToOverlay(TitleStrikeLine))
	{
		// 목록 제목은 왼쪽 정렬 → 선도 왼쪽부터 제목 폭만큼
		StrikeSlot->SetHorizontalAlignment(HAlign_Left);
		StrikeSlot->SetVerticalAlignment(VAlign_Center);
	}
	return true;
}

void ULCONotebookListItemWidget::UpdateStrikeLine()
{
	if (!TitleStrikeLine || !Txt_Title)
	{
		return;
	}

	if (!bStrikethrough || BaseTitle.IsEmpty())
	{
		TitleStrikeLine->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// "(완료)" 앞의 제목 부분 길이만큼만 선을 그음
	float TitleWidth = 0.f;
	if (FSlateApplication::IsInitialized())
	{
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		FString StrikeTitle = BaseTitle.ToString();
		const UGameInstance* GI = GetGameInstance();
		const ULCOLocalizationSubsystem* Loc = GI ? GI->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		if (bObjectiveSubquest && Loc)
		{
			StrikeTitle = Loc->GetUIText(TEXT("NOTEBOOK_OBJECTIVE_SUBQUEST_TAG")).ToString() + TEXT(" ") + StrikeTitle;
		}
		TitleWidth = FontMeasure->Measure(StrikeTitle, Txt_Title->GetFont()).X;
	}

	FSlateBrush StrikeBrush;
	StrikeBrush.DrawAs = ESlateBrushDrawType::Image;
	StrikeBrush.ImageSize = FVector2D(FMath::Max(TitleWidth, 1.f), StrikeThickness);
	TitleStrikeLine->SetBrush(StrikeBrush);
	TitleStrikeLine->SetColorAndOpacity(StrikeColor);
	TitleStrikeLine->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCONotebookListItemWidget::SetTags(const TArray<FName>& TagKeys, const TArray<FText>& TagNames)
{
	TagClickProxies.Reset();

	if (!Panel_Tags)
	{
		return;
	}

	Panel_Tags->ClearChildren();

	const int32 Count = FMath::Min(TagKeys.Num(), TagNames.Num());
	for (int32 i = 0; i < Count; ++i)
	{
		if (TagKeys[i].IsNone() || TagNames[i].IsEmpty() || !WidgetTree)
		{
			continue;
		}

		// 태그 버튼은 포커스를 받지 않음 (방향키 이동이 태그에 걸리지 않게)
		UButton* TagButton = WidgetTree->ConstructWidget<ULCONotebookTagButton>(ULCONotebookTagButton::StaticClass());
		UTextBlock* TagText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (!TagButton || !TagText)
		{
			continue;
		}

		TagText->SetText(FText::FromString(TagPrefix + TagNames[i].ToString()));
		TagText->SetColorAndOpacity(TagColor);
		if (TagFont.HasValidFont())
		{
			TagText->SetFont(TagFont);
		}
		else
		{
			// 기본 TextBlock 글꼴(24)은 제목보다 커서, 제목 글꼴을 작은 크기로 사용
			FSlateFontInfo DefaultTagFont = Txt_Title ? Txt_Title->GetFont() : TagText->GetFont();
			DefaultTagFont.Size = TagFontSize;
			TagText->SetFont(DefaultTagFont);
		}

		TagButton->SetStyle(TagButtonStyle);
		TagButton->AddChild(TagText);

		ULCONotebookTagClickProxy* Proxy = NewObject<ULCONotebookTagClickProxy>(this);
		Proxy->Owner = this;
		Proxy->TagKey = TagKeys[i];
		TagButton->OnClicked.AddDynamic(Proxy, &ULCONotebookTagClickProxy::HandleClicked);
		TagClickProxies.Add(Proxy);

		UPanelSlot* TagSlot = Panel_Tags->AddChild(TagButton);
		if (UWrapBoxSlot* WrapSlot = Cast<UWrapBoxSlot>(TagSlot))
		{
			WrapSlot->SetPadding(TagPadding);
		}
		else if (UHorizontalBoxSlot* HorizontalSlot = Cast<UHorizontalBoxSlot>(TagSlot))
		{
			HorizontalSlot->SetPadding(TagPadding);
		}
	}

	Panel_Tags->SetVisibility(Panel_Tags->GetChildrenCount() > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void ULCONotebookListItemWidget::NotifyTagClicked(FName TagKey)
{
	OnTagClicked.Broadcast(TagKey);
}

void ULCONotebookListItemWidget::HandleItemClicked()
{
	OnItemClicked.Broadcast(ItemIndex);
}

void ULCONotebookListItemWidget::SetObjectiveStatus(bool bSubquest, bool bTracking)
{
	bObjectiveSubquest = bSubquest;
	bObjectiveTracking = bTracking;
	ApplyTitleText();
}
