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

void ULCONotebookListItemWidget::SetSelected(bool bInSelected)
{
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
