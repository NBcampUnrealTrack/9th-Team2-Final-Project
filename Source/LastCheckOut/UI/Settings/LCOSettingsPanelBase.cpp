#include "UI/Settings/LCOSettingsPanelBase.h"

#include "Components/TextBlock.h"
#include "Components/ScrollBox.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"

TSharedRef<SWidget> ULCOSettingsPanelBase::RebuildWidget()
{
	if (WidgetTree)
	{
		WidgetTree->ForEachWidget([](UWidget* Widget)
		{
			UImage* Divider = Cast<UImage>(Widget);
			if (!Divider || !Divider->GetName().StartsWith(TEXT("Img_Div_"))) return;
			FSlateBrush Brush = Divider->GetBrush();
			if (Brush.GetImageSize().Y >= 2.f) return;
			Brush.SetImageSize(FVector2D(Brush.GetImageSize().X, 2.f));
			Divider->SetBrush(Brush);
		});
	}
	return Super::RebuildWidget();
}

void ULCOSettingsPanelBase::NativeConstruct()
{
	Super::NativeConstruct();

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOSettingsPanelBase::NativeDestruct()
{
	// 강조를 원래 모양으로 되돌려 둠 (다시 열 때 강조가 남지 않게)
	RowHighlight.ClearAll();

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}

	Super::NativeDestruct();
}

ULCOLocalizationSubsystem* ULCOSettingsPanelBase::GetLocalizationSubsystem() const
{
	UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
}

ULCOGameSettingsSubsystem* ULCOSettingsPanelBase::GetGameSettingsSubsystem() const
{
	UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr;
}

FText ULCOSettingsPanelBase::GetUIText(FName Key) const
{
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem();
	return LocalizationSubsystem ? LocalizationSubsystem->GetUIText(Key) : FText::FromName(Key);
}

void ULCOSettingsPanelBase::SetUIText(UTextBlock* TextBlock, FName Key) const
{
	if (TextBlock)
	{
		TextBlock->SetText(GetUIText(Key));
	}
}

void ULCOSettingsPanelBase::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);

	if (!WidgetTree)
	{
		return;
	}

	WidgetTree->ForEachWidget([this](UWidget* Widget)
	{
		UScrollBox* ScrollBox = Cast<UScrollBox>(Widget);
		if (!ScrollBox)
		{
			return;
		}

		const EScrollWhenFocusChanges* Saved = OriginalScrollModes.Find(ScrollBox);
		const EScrollWhenFocusChanges Original = Saved ? *Saved : OriginalScrollModes.Add(ScrollBox, ScrollBox->GetScrollWhenFocusChanges());
		if (Original == EScrollWhenFocusChanges::NoScroll)
		{
			return;
		}

		// 스크롤할 거리가 없으면(내용이 다 보이면) 스크롤 안 함
		const bool bOverflowing = ScrollBox->GetScrollOffsetOfEnd() > 1.f;
		ScrollBox->SetScrollWhenFocusChanges(bOverflowing ? Original : EScrollWhenFocusChanges::NoScroll);
	});

	// 포커스가 들어 있는 줄 강조 (줄 밖 버튼은 버튼 이름 색만). 포커스가 패널 밖으로 나가면 해제
	TArray<UWidget*> Focusables;
	LCOSettingsNav::CollectFocusableWidgets(WidgetTree->RootWidget, Focusables);
	RowHighlight.SetFocused(FLCOSettingsRowHighlight::ResolveTarget(LCOSettingsNav::FindFocusedWidget(Focusables, NewWidgetPath), /*bAllowButtons=*/true));
}

FReply ULCOSettingsPanelBase::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	UWidget* HoveredTarget = nullptr;
	if (WidgetTree)
	{
		const FVector2D MousePosition = InMouseEvent.GetScreenSpacePosition();

		// 마우스 아래 줄
		TArray<UBorder*> Rows;
		LCOSettingsNav::CollectRowBorders(WidgetTree->RootWidget, /*bIntoUserWidgets=*/true, Rows);
		for (UBorder* Row : Rows)
		{
			if (Row->GetCachedGeometry().IsUnderLocation(MousePosition))
			{
				HoveredTarget = Row;
				break;
			}
		}

		// 줄 밖 버튼 (하단 버튼)
		if (!HoveredTarget)
		{
			TArray<UWidget*> Focusables;
			LCOSettingsNav::CollectFocusableWidgets(WidgetTree->RootWidget, Focusables);
			for (UWidget* Widget : Focusables)
			{
				if (Widget->IsA<UButton>() && !LCOSettingsNav::FindRowBorder(Widget) && Widget->GetCachedGeometry().IsUnderLocation(MousePosition))
				{
					HoveredTarget = Widget;
					break;
				}
			}
		}
	}
	RowHighlight.SetHovered(HoveredTarget);

	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void ULCOSettingsPanelBase::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	RowHighlight.SetHovered(nullptr);
}

void ULCOSettingsPanelBase::HandleLanguageChanged(FName NewLanguage)
{
	RefreshLocalizedTexts();
}
