#include "UI/LCONotebookListItemWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"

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

	// SetTags를 부르기 전(지도 버튼 등)에는 태그 줄을 접어 둠
	if (Panel_Tags)
	{
		Panel_Tags->ClearChildren();
		Panel_Tags->SetVisibility(ESlateVisibility::Collapsed);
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
	OnDoneChanged(bIsDone);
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

	Txt_Title->SetText(Suffix.IsEmpty()
		? BaseTitle
		: FText::Format(FText::FromString(TEXT("{0} {1}")), BaseTitle, Suffix));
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

		UButton* TagButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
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
