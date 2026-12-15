#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "UI/LCOGamepadGlyph.h"

// 화면 키캡(얇은 테두리 + 키 글자) 공통 규격: 한 글자 키(I, M, L)는 같은 크기 네모
namespace LCOKeycapStyle
{
	inline FLinearColor KeyColor() { return FLinearColor(0.686f, 0.658f, 0.604f, 1.f); }
	inline FMargin Padding() { return FMargin(6.f, 1.f, 6.f, 1.f); }
	constexpr float MinWidth = 24.f;
	constexpr float FontSize = 12.f;

	inline FSlateBrush MakeBrush(float OutlineAlpha = 0.6f)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(FLinearColor::Transparent);
		Brush.OutlineSettings.CornerRadii = FVector4(2.f, 2.f, 2.f, 2.f);
		Brush.OutlineSettings.Width = 1.f;
		const FLinearColor Key = KeyColor();
		Brush.OutlineSettings.Color = FSlateColor(FLinearColor(Key.R, Key.G, Key.B, OutlineAlpha));
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.bUseBrushTransparency = false;
		return Brush;
	}

	// 키캡 테두리를 최소 너비 상자로 감쌈 (글자는 가운데). 돌려준 상자를 부모에 붙일 것
	inline UWidget* Wrap(UWidgetTree* Tree, UBorder* Cap)
	{
		Cap->SetBrush(MakeBrush());
		Cap->SetPadding(Padding());
		Cap->SetHorizontalAlignment(HAlign_Center);
		Cap->SetVerticalAlignment(VAlign_Center);
		USizeBox* Box = Tree->ConstructWidget<USizeBox>();
		Box->SetMinDesiredWidth(MinWidth);
		Box->SetContent(Cap);
		return Box;
	}
}

namespace LCOControlHints
{
	inline bool UsesGamepad(const UObject* Context)
	{
		return ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(Context);
	}

	inline FText GetGamepadActionLabel(const UObject* Context, FName Action)
	{
		return ULCOGameSettingsSubsystem::GetGamepadButtonLabel(
			ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(Context, Action));
	}

	inline FText GetActionKeyDisplayText(const UObject* Context, FName Action, const FKey& KeyboardFallback)
	{
		if (UsesGamepad(Context)) return GetGamepadActionLabel(Context, Action);
		const FKey Key = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(Context, Action, KeyboardFallback);
		return ULCOGameSettingsSubsystem::GetKeyDisplayTextForWorld(Context, Key);
	}

	inline FText GetInteractHoldKeyDisplayText(const UObject* Context)
	{
		if (UsesGamepad(Context)) return GetGamepadActionLabel(Context, TEXT("Interact"));
		const FKey Key = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(Context, TEXT("Interact"), EKeys::F);
		return Key.IsMouseButton() ? FText::GetEmpty() : ULCOGameSettingsSubsystem::GetKeyDisplayTextForWorld(Context, Key);
	}

	inline FText GetBackKeyDisplayText(const UObject* Context)
	{
		return UsesGamepad(Context) ? GetGamepadActionLabel(Context, TEXT("PadBack"))
			: ULCOGameSettingsSubsystem::GetCancelKeyDisplayTextForWorld(Context);
	}

	inline void RefreshBackKeycaps(UUserWidget* Widget, UTextBlock* CancelKeycap)
	{
		if (CancelKeycap) CancelKeycap->SetText(GetBackKeyDisplayText(Widget));
		if (UWidget* EscapeKeycap = Widget->GetWidgetFromName(TEXT("Keycap_Esc")))
		{
			EscapeKeycap->SetVisibility(UsesGamepad(Widget) ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
		// 패드 모드면 키캡 글자(이름에 Keycap)를 버튼 그림으로
		ULCOGamepadGlyph::SyncTextBlock(CancelKeycap);
		ULCOGamepadGlyph::SyncTextBlocks(Widget);
	}

	inline void RefreshMenuSelectKeycap(UUserWidget* Widget)
	{
		if (UTextBlock* Keycap = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("Txt_Keycap_Enter"))))
		{
			Keycap->SetText(UsesGamepad(Widget) ? GetGamepadActionLabel(Widget, TEXT("PadConfirm"))
				: FText::AsCultureInvariant(TEXT("Enter")));
			ULCOGamepadGlyph::SyncTextBlock(Keycap);
		}
	}

	inline FText GetTabKeyDisplayText(const UObject* Context)
	{
		if (!UsesGamepad(Context)) return FText::AsCultureInvariant(TEXT("Tab"));
		return FText::Format(FText::AsCultureInvariant(TEXT("{0}/{1}")),
			ULCOGameSettingsSubsystem::GetGamepadButtonLabel(EKeys::Gamepad_LeftShoulder),
			ULCOGameSettingsSubsystem::GetGamepadButtonLabel(EKeys::Gamepad_RightShoulder));
	}

	inline FText GetConfirmKeyDisplayText(const UObject* Context)
	{
		const FText Separator = FText::AsCultureInvariant(TEXT(" · "));
		const FText ActionKeys = GetActionKeyDisplayText(Context, TEXT("Interact"), EKeys::F);
		if (UsesGamepad(Context))
		{
			const FKey PadConfirm = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(Context, TEXT("PadConfirm"));
			return PadConfirm == ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(Context, TEXT("Interact"))
				? ActionKeys : FText::Join(Separator, ActionKeys, ULCOGameSettingsSubsystem::GetGamepadButtonLabel(PadConfirm));
		}
		const FKey Interact = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(Context, TEXT("Interact"), EKeys::F);
		return Interact == EKeys::Enter ? ActionKeys
			: FText::Join(Separator, ActionKeys, FText::AsCultureInvariant(TEXT("Enter")));
	}

	inline FKey GetDialogueLogGamepadKey(const UObject* Context)
	{
		const FKey Interact = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(Context, TEXT("Interact"));
		const FKey Pause = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(Context, TEXT("PadPause"));
		for (const FKey& Key : { EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right })
		{
			if (Key != Interact && Key != Pause) return Key;
		}
		return EKeys::Gamepad_LeftThumbstick;
	}
}
