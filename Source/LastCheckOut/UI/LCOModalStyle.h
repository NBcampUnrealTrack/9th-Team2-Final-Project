#pragma once

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"

namespace LCOModalStyle
{
	inline const FLinearColor Text(0.88f, 0.84f, 0.76f);
	inline const FLinearColor MutedText(0.64f, 0.60f, 0.53f);
	inline const FLinearColor Line(0.80f, 0.76f, 0.68f, 0.24f);
	inline const FLinearColor FocusLine(0.90f, 0.85f, 0.75f, 0.78f);
	inline const FLinearColor Scrim(0.f, 0.f, 0.f, 0.72f);

	inline const FSlateBrush* Solid()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	inline FSlateRoundedBoxBrush Outline(FLinearColor Fill, FLinearColor Stroke)
	{
		return FSlateRoundedBoxBrush(Fill, 1.f, Stroke, 1.f);
	}

	inline const FButtonStyle& ButtonStyle(bool bFocused)
	{
		static const FButtonStyle Flat = FButtonStyle()
			.SetNormal(Outline(FLinearColor::Transparent, Line))
			.SetHovered(Outline(FLinearColor(0.85f, 0.80f, 0.70f, 0.09f), FocusLine))
			.SetPressed(Outline(FLinearColor(0.85f, 0.80f, 0.70f, 0.14f), FocusLine))
			.SetDisabled(Outline(FLinearColor::Transparent, Line))
			.SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f))
			.SetNormalForeground(Text).SetHoveredForeground(Text).SetPressedForeground(Text);
		static const FButtonStyle Focused = FButtonStyle(Flat).SetNormal(Flat.Hovered);
		return bFocused ? Focused : Flat;
	}
}

class SLCOModalButton : public SButton
{
public:
	void Construct(const FArguments& InArgs)
	{
		FArguments Args(InArgs);
		Args.ButtonStyle(&LCOModalStyle::ButtonStyle(false));
		SButton::Construct(Args);
	}

	void UseUnboxedIdle()
	{
		static const FButtonStyle Unboxed = FButtonStyle(LCOModalStyle::ButtonStyle(false))
			.SetNormal(LCOModalStyle::Outline(FLinearColor::Transparent, FLinearColor::Transparent));
		IdleStyle = &Unboxed;
		if (!HasKeyboardFocus()) SetButtonStyle(IdleStyle);
	}

	virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override
	{
		SetButtonStyle(&LCOModalStyle::ButtonStyle(true));
		return SButton::OnFocusReceived(Geometry, Event);
	}

	virtual void OnFocusLost(const FFocusEvent& Event) override
	{
		SetButtonStyle(IdleStyle);
		SButton::OnFocusLost(Event);
	}

private:
	const FButtonStyle* IdleStyle = &LCOModalStyle::ButtonStyle(false);
};
