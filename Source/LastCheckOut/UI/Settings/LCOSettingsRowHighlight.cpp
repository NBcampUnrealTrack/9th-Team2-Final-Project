#include "UI/Settings/LCOSettingsRowHighlight.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/InputKeySelector.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/SpinBox.h"
#include "Components/TextBlock.h"
#include "Layout/WidgetPath.h"

namespace
{
	// #D8D4CC (sRGB)
	FLinearColor GetHighlightColor(float Alpha)
	{
		FLinearColor Color = FLinearColor(FColor(0xD8, 0xD4, 0xCC));
		Color.A = Alpha;
		return Color;
	}

	FSlateBrush MakeHighlightBrush()
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(GetHighlightColor(0.05f));
		Brush.OutlineSettings.Color = FSlateColor(GetHighlightColor(0.6f));
		Brush.OutlineSettings.Width = 1.f;
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(0.f, 0.f, 0.f, 0.f);
		return Brush;
	}

	bool IsShown(const UWidget* Widget)
	{
		const ESlateVisibility Visibility = Widget->GetVisibility();
		return Visibility != ESlateVisibility::Collapsed && Visibility != ESlateVisibility::Hidden;
	}

	bool IsRowBorder(const UWidget* Widget)
	{
		return Widget && Widget->IsA<UBorder>() && Widget->GetName().EndsWith(TEXT("Row"));
	}

	bool IsFocusableControl(const UWidget* Widget)
	{
		if (const UButton* Button = Cast<UButton>(Widget))
		{
			return Button->GetIsFocusable();
		}
		return Widget->IsA<USlider>() || Widget->IsA<UCheckBox>() || Widget->IsA<UComboBoxString>()
			|| Widget->IsA<UInputKeySelector>() || Widget->IsA<USpinBox>();
	}

	// 부모 (트리 맨 위면 그 트리를 가진 UserWidget)
	UWidget* GetParentAcrossUserWidgets(UWidget* Widget)
	{
		if (UWidget* Parent = Widget->GetParent())
		{
			return Parent;
		}
		UUserWidget* Owner = Widget->GetTypedOuter<UUserWidget>();
		return Owner != Widget ? Owner : nullptr;
	}
}

void LCOSettingsNav::CollectFocusableWidgets(UWidget* Root, TArray<UWidget*>& OutWidgets)
{
	if (!Root || !IsShown(Root) || !Root->GetIsEnabled())
	{
		return;
	}

	if (IsFocusableControl(Root))
	{
		OutWidgets.Add(Root);
		return;
	}

	if (const UUserWidget* UserWidget = Cast<UUserWidget>(Root))
	{
		if (UserWidget->WidgetTree)
		{
			CollectFocusableWidgets(UserWidget->WidgetTree->RootWidget, OutWidgets);
		}
		return;
	}

	if (const UPanelWidget* Panel = Cast<UPanelWidget>(Root))
	{
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			CollectFocusableWidgets(Panel->GetChildAt(i), OutWidgets);
		}
	}
}

void LCOSettingsNav::CollectRowBorders(UWidget* Root, bool bIntoUserWidgets, TArray<UBorder*>& OutRows)
{
	if (!Root || !IsShown(Root))
	{
		return;
	}

	if (IsRowBorder(Root))
	{
		OutRows.Add(Cast<UBorder>(Root));
	}

	if (const UUserWidget* UserWidget = Cast<UUserWidget>(Root))
	{
		if (bIntoUserWidgets && UserWidget->WidgetTree)
		{
			CollectRowBorders(UserWidget->WidgetTree->RootWidget, bIntoUserWidgets, OutRows);
		}
		return;
	}

	if (const UPanelWidget* Panel = Cast<UPanelWidget>(Root))
	{
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			CollectRowBorders(Panel->GetChildAt(i), bIntoUserWidgets, OutRows);
		}
	}
}

UBorder* LCOSettingsNav::FindRowBorder(UWidget* Widget)
{
	UWidget* Current = Widget;
	for (int32 Depth = 0; Current && Depth < 32; ++Depth)
	{
		if (IsRowBorder(Current))
		{
			return Cast<UBorder>(Current);
		}
		Current = GetParentAcrossUserWidgets(Current);
	}
	return nullptr;
}

UWidget* LCOSettingsNav::FindFocusedWidget(const TArray<UWidget*>& Candidates, const FWidgetPath& NewWidgetPath)
{
	for (UWidget* Candidate : Candidates)
	{
		const TSharedPtr<SWidget> SlateWidget = Candidate ? Candidate->GetCachedWidget() : nullptr;
		if (SlateWidget.IsValid() && NewWidgetPath.ContainsWidget(SlateWidget.Get()))
		{
			return Candidate;
		}
	}
	return nullptr;
}

UTextBlock* LCOSettingsNav::FindFirstTextBlock(UWidget* Root)
{
	if (!Root)
	{
		return nullptr;
	}
	if (UTextBlock* Text = Cast<UTextBlock>(Root))
	{
		return Text;
	}
	if (const UPanelWidget* Panel = Cast<UPanelWidget>(Root))
	{
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			if (UTextBlock* Found = FindFirstTextBlock(Panel->GetChildAt(i)))
			{
				return Found;
			}
		}
	}
	return nullptr;
}

UWidget* FLCOSettingsRowHighlight::ResolveTarget(UWidget* Widget, bool bAllowButtons)
{
	if (!Widget)
	{
		return nullptr;
	}
	if (UBorder* Row = LCOSettingsNav::FindRowBorder(Widget))
	{
		return Row;
	}
	return (bAllowButtons && Widget->IsA<UButton>()) ? Widget : nullptr;
}

void FLCOSettingsRowHighlight::SetFocused(UWidget* Target)
{
	UWidget* Old = FocusedTarget.Get();
	if (Old == Target)
	{
		return;
	}
	FocusedTarget = Target;
	Refresh(Old);
	Refresh(Target);
}

void FLCOSettingsRowHighlight::SetHovered(UWidget* Target)
{
	UWidget* Old = HoveredTarget.Get();
	if (Old == Target)
	{
		return;
	}
	HoveredTarget = Target;
	Refresh(Old);
	Refresh(Target);
}

void FLCOSettingsRowHighlight::ClearAll()
{
	FocusedTarget.Reset();
	HoveredTarget.Reset();

	TArray<TWeakObjectPtr<UWidget>> Keys;
	SavedLooks.GetKeys(Keys);
	for (const TWeakObjectPtr<UWidget>& Key : Keys)
	{
		Apply(Key.Get(), false);
	}
	SavedLooks.Reset();
}

void FLCOSettingsRowHighlight::Refresh(UWidget* Target)
{
	if (Target)
	{
		Apply(Target, Target == FocusedTarget.Get() || Target == HoveredTarget.Get());
	}
}

void FLCOSettingsRowHighlight::Apply(UWidget* Target, bool bHighlight)
{
	if (!Target)
	{
		return;
	}

	UBorder* Row = Cast<UBorder>(Target);
	const FSavedLook* Saved = SavedLooks.Find(Target);

	if (bHighlight)
	{
		if (Saved)
		{
			return;
		}

		// 원래 모양 기억
		FSavedLook Look;
		if (Row)
		{
			Look.Brush = Row->Background;
			Look.BrushColor = Row->GetBrushColor();
		}
		UTextBlock* Label = LCOSettingsNav::FindFirstTextBlock(Target);
		if (Label)
		{
			Look.Label = Label;
			Look.LabelColor = Label->GetColorAndOpacity();
		}
		SavedLooks.Add(Target, Look);

		if (Row)
		{
			Row->SetBrush(MakeHighlightBrush());
			Row->SetBrushColor(FLinearColor::White);
		}
		if (Label)
		{
			Label->SetColorAndOpacity(FSlateColor(GetHighlightColor(1.f)));
		}
		return;
	}

	if (!Saved)
	{
		return;
	}

	// 원래 모양으로
	if (Row)
	{
		Row->SetBrush(Saved->Brush);
		Row->SetBrushColor(Saved->BrushColor);
	}
	if (UTextBlock* Label = Saved->Label.Get())
	{
		Label->SetColorAndOpacity(Saved->LabelColor);
	}
	SavedLooks.Remove(Target);
}
