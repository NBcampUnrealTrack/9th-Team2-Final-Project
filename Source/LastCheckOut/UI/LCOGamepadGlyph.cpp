#include "UI/LCOGamepadGlyph.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ContentWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/Spacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "UObject/UnrealType.h"

namespace LCOGamepadGlyphPrivate
{
	ETextJustify::Type GetTextJustification(const UTextBlock* Text)
	{
		// UTextLayoutWidget exposes no getter for its protected Justification property.
		if (Text)
		{
			if (const FByteProperty* Property = FindFProperty<FByteProperty>(Text->GetClass(), TEXT("Justification")))
			{
				return static_cast<ETextJustify::Type>(Property->GetPropertyValue_InContainer(Text));
			}
		}
		return ETextJustify::Left;
	}

	// 그림이 있는 버튼 (FindKeyForLabel 검사 순서: 스틱 누르기 → 숄더 → 스틱 이동 순으로 겹치는 글자 해결)
	const TArray<FKey>& GlyphKeys()
	{
		static const TArray<FKey> Keys = {
			EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
			EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
			EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_LeftTrigger, EKeys::Gamepad_RightTrigger,
			EKeys::Gamepad_Left2D, EKeys::Gamepad_Right2D,
			EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right,
			EKeys::Gamepad_Special_Left, EKeys::Gamepad_Special_Right
		};
		return Keys;
	}

	// 48 단위 좌표 → 위젯 좌표로 그리는 펜
	struct FGlyphPen
	{
		FSlateWindowElementList& Out;
		const FGeometry& Geo;
		int32 Layer;
		FVector2D Origin;
		float Unit;
		FLinearColor Color;

		FVector2D P(double X, double Y) const { return Origin + FVector2D(X, Y) * Unit; }

		void Lines(const TArray<FVector2D>& Units, float Thick, float Alpha = 1.f) const
		{
			if (Units.Num() < 2) return;
			TArray<FVector2f> Pts;
			Pts.Reserve(Units.Num());
			for (const FVector2D& U : Units) Pts.Add(FVector2f(P(U.X, U.Y)));
			FLinearColor C = Color;
			C.A *= Alpha;
			const float ThickPx = FMath::Max(1.f, Thick * Unit);
			// 이어 그린 굵은 선은 꺾이는 곳마다 틈이 생김 → 마디마다 따로, 양 끝을 굵기 절반만큼 늘려 겹치게 그림
			const float Extend = ThickPx * 0.5f;
			for (int32 i = 0; i + 1 < Pts.Num(); ++i)
			{
				const FVector2f A = Pts[i];
				const FVector2f B = Pts[i + 1];
				const FVector2f Dir = (B - A).GetSafeNormal();
				if (Dir.IsNearlyZero()) continue;
				TArray<FVector2f> Segment = { A - Dir * Extend, B + Dir * Extend };
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), MoveTemp(Segment), ESlateDrawEffect::None, C, true, ThickPx);
			}
		}
		void Line(double X1, double Y1, double X2, double Y2, float Thick, float Alpha = 1.f) const
		{
			Lines({ FVector2D(X1, Y1), FVector2D(X2, Y2) }, Thick, Alpha);
		}
		static TArray<FVector2D> Arc(double CX, double CY, double R, double StartDeg, double SweepDeg, int32 Segs = 40)
		{
			TArray<FVector2D> Pts;
			for (int32 i = 0; i <= Segs; ++i)
			{
				const double A = FMath::DegreesToRadians(StartDeg + SweepDeg * i / Segs);
				Pts.Add(FVector2D(CX + FMath::Cos(A) * R, CY + FMath::Sin(A) * R));
			}
			return Pts;
		}
		void Circle(double CX, double CY, double R, float Thick, float Alpha = 1.f) const { Lines(Arc(CX, CY, R, 0.0, 360.0), Thick, Alpha); }
		static TArray<FVector2D> RoundRect(double X, double Y, double W, double H, double R)
		{
			R = FMath::Min(R, FMath::Min(W, H) * 0.5);
			TArray<FVector2D> Pts = Arc(X + W - R, Y + R, R, -90.0, 90.0, 8);
			Pts.Append(Arc(X + W - R, Y + H - R, R, 0.0, 90.0, 8));
			Pts.Append(Arc(X + R, Y + H - R, R, 90.0, 90.0, 8));
			Pts.Append(Arc(X + R, Y + R, R, 180.0, 90.0, 8));
			// Pts[0]을 바로 Add하면 재할당 중 자기 원소 참조로 checkf 크래시 → 복사 후 추가
			const FVector2D First = Pts[0];
			Pts.Add(First);
			return Pts;
		}
		static void Cubic(TArray<FVector2D>& Pts, const FVector2D& B, const FVector2D& C, const FVector2D& D, int32 N = 12)
		{
			const FVector2D A = Pts.Last();
			for (int32 i = 1; i <= N; ++i)
			{
				const double T = static_cast<double>(i) / N;
				const double U = 1.0 - T;
				Pts.Add(A * (U * U * U) + B * (3.0 * U * U * T) + C * (3.0 * U * T * T) + D * (T * T * T));
			}
		}
		void FillRect(double X, double Y, double W, double H, float Alpha = 1.f) const
		{
			FLinearColor C = Color;
			C.A *= Alpha;
			FSlateDrawElement::MakeBox(Out, Layer,
				Geo.ToPaintGeometry(FVector2f(W * Unit, H * Unit), FSlateLayoutTransform(FVector2f(P(X, Y)))),
				FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, C);
		}
		void Dot(double CX, double CY, double R) const { FillRect(CX - R, CY - R, R * 2.0, R * 2.0); }
		// 꽉 찬 작은 화살촉 (선 두 개를 겹쳐 그림)
		void ArrowHead(double CX, double CY, double DirDeg, double Size) const
		{
			const double A = FMath::DegreesToRadians(DirDeg);
			const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
			const FVector2D Side(-Dir.Y, Dir.X);
			const FVector2D Tip = FVector2D(CX, CY) + Dir * Size;
			const FVector2D L = FVector2D(CX, CY) - Dir * Size * 0.6 + Side * Size * 0.8;
			const FVector2D R = FVector2D(CX, CY) - Dir * Size * 0.6 - Side * Size * 0.8;
			Lines({ L, Tip, R }, 1.8f);
			Line((L.X + R.X) * 0.5, (L.Y + R.Y) * 0.5, Tip.X, Tip.Y, 2.2f);
		}
		// 속이 찬 원 (굵은 원 선으로 채움)
		void Disc(double CX, double CY, double R, float Alpha = 1.f) const { Lines(Arc(CX, CY, R * 0.5, 0.0, 360.0), static_cast<float>(R), Alpha); }
		// 지정한 색 글자 (채운 원 위에 어두운 글자 등)
		void TextColored(const FString& Str, double CX, double CY, float SizeUnits, const FLinearColor& InColor) const
		{
			if (Str.IsEmpty() || !FSlateApplication::IsInitialized()) return;
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FMath::Max(4, FMath::RoundToInt(SizeUnits * Unit)));
			const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font);
			const FVector2D TopLeft = P(CX, CY) - Size * 0.5;
			FSlateDrawElement::MakeText(Out, Layer + 1, Geo.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft))),
				Str, Font, ESlateDrawEffect::None, InColor);
		}
		void Text(const FString& Str, double CX, double CY, float SizeUnits) const
		{
			if (Str.IsEmpty() || !FSlateApplication::IsInitialized()) return;
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FMath::Max(4, FMath::RoundToInt(SizeUnits * Unit)));
			const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font);
			const FVector2D TopLeft = P(CX, CY) - Size * 0.5;
			FSlateDrawElement::MakeText(Out, Layer, Geo.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft))),
				Str, Font, ESlateDrawEffect::None, Color);
		}
	};

	FString StyleLabel(const FKey& Key)
	{
		return ULCOGameSettingsSubsystem::GetGamepadButtonLabel(Key).ToString();
	}

	int32 PaintGlyphKey(const FKey& Key, const FLinearColor& Tint, const FGeometry& AllottedGeometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle);

	// 글자 상자 옆 키캡 테두리를 그림 모드에서 숨겼다가 되돌리기 위한 원래 색
	// 지금 그림 줄로 대신 보여주는 글자 상자
	TSet<TWeakObjectPtr<UTextBlock>>& GlyphActiveTexts()
	{
		static TSet<TWeakObjectPtr<UTextBlock>> Set;
		return Set;
	}

	UHorizontalBox* FindGlyphRow(const UTextBlock* Text)
	{
		const UWidgetTree* Tree = Text ? Cast<UWidgetTree>(Text->GetOuter()) : nullptr;
		return Tree ? Cast<UHorizontalBox>(Tree->FindWidget(FName(*FString::Printf(TEXT("PadGlyphRow_%s"), *Text->GetName())))) : nullptr;
	}

	TMap<TWeakObjectPtr<UBorder>, FSlateBrush>& HiddenKeycapBorders()
	{
		static TMap<TWeakObjectPtr<UBorder>, FSlateBrush> Map;
		return Map;
	}
}

bool ULCOGamepadGlyph::HasGlyph(const FKey& InKey)
{
	return LCOGamepadGlyphPrivate::GlyphKeys().Contains(InKey);
}

bool ULCOGamepadGlyph::FindKeyForLabel(const FText& Label, FKey& OutKey)
{
	const FString Wanted = Label.ToString().TrimStartAndEnd();
	if (Wanted.IsEmpty()) return false;
	for (const FKey& Candidate : LCOGamepadGlyphPrivate::GlyphKeys())
	{
		if (LCOGamepadGlyphPrivate::StyleLabel(Candidate) == Wanted)
		{
			OutKey = Candidate;
			return true;
		}
	}
	return false;
}

UWidget* ULCOGamepadGlyph::Create(UWidgetTree* Tree, const FKey& InKey, float Size, const FLinearColor& InTint, ULCOGamepadGlyph** OutGlyph)
{
	if (!Tree) return nullptr;
	ULCOGamepadGlyph* Glyph = Tree->ConstructWidget<ULCOGamepadGlyph>(ULCOGamepadGlyph::StaticClass());
	Glyph->SetKey(InKey);
	Glyph->SetTint(InTint);
	Glyph->SetVisibility(ESlateVisibility::HitTestInvisible);
	USizeBox* Box = Tree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Size);
	Box->SetHeightOverride(Size);
	Box->SetContent(Glyph);
	if (OutGlyph) *OutGlyph = Glyph;
	return Box;
}

int32 ULCOGamepadGlyph::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	return PaintKey(Key, Tint, AllottedGeometry, OutDrawElements, MaxLayer, InWidgetStyle);
}

int32 ULCOGamepadGlyph::PaintKey(const FKey& InKey, const FLinearColor& InTint, const FGeometry& AllottedGeometry,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle)
{
	return LCOGamepadGlyphPrivate::PaintGlyphKey(InKey, InTint, AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
}

int32 LCOGamepadGlyphPrivate::PaintGlyphKey(const FKey& Key, const FLinearColor& Tint, const FGeometry& AllottedGeometry,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle)
{
	using namespace LCOGamepadGlyphPrivate;
	int32 MaxLayer = LayerId;
	if (!Key.IsValid()) return MaxLayer;

	const FVector2D Size = FVector2D(AllottedGeometry.GetLocalSize());
	const float Unit = FMath::Min(Size.X, Size.Y) / 48.f;
	if (Unit <= 0.f) return MaxLayer;
	FLinearColor Color = Tint;
	Color.A *= InWidgetStyle.GetColorAndOpacityTint().A;
	++MaxLayer;
	const FGlyphPen Pen{ OutDrawElements, AllottedGeometry, MaxLayer, Size * 0.5, Unit, Color };

	const ELCOGamepadStyle Style = ULCOGameSettingsSubsystem::GetCurrentGamepadStyle();
	const bool bPS = Style == ELCOGamepadStyle::PlayStation;
	const bool bNintendo = Style == ELCOGamepadStyle::Nintendo;
	const FString Label = StyleLabel(Key);

	// ---------- 페이스 버튼: 원 + 글자 (플스는 기호) ----------
	const bool bBottom = Key == EKeys::Gamepad_FaceButton_Bottom;
	const bool bRight = Key == EKeys::Gamepad_FaceButton_Right;
	const bool bLeft = Key == EKeys::Gamepad_FaceButton_Left;
	const bool bTop = Key == EKeys::Gamepad_FaceButton_Top;
	if (bBottom || bRight || bLeft || bTop)
	{
		Pen.Circle(0, 0, 18, 2.4f);
		if (!bPS)
		{
			Pen.Text(Label, 0, 0.5, 17.f);
		}
		else if (bBottom)
		{
			Pen.Line(-7.5, -7.5, 7.5, 7.5, 2.8f);
			Pen.Line(7.5, -7.5, -7.5, 7.5, 2.8f);
		}
		else if (bRight)
		{
			Pen.Circle(0, 0, 8, 2.6f);
		}
		else if (bLeft)
		{
			Pen.Lines({ FVector2D(-7.5, -7.5), FVector2D(7.5, -7.5), FVector2D(7.5, 7.5), FVector2D(-7.5, 7.5), FVector2D(-7.5, -7.5), FVector2D(7.5, -7.5) }, 2.6f);
		}
		else
		{
			Pen.Lines({ FVector2D(0, -9), FVector2D(9, 6.5), FVector2D(-9, 6.5), FVector2D(0, -9), FVector2D(9, 6.5) }, 2.6f);
		}
		return MaxLayer;
	}

	// ---------- 숄더 (LB / L1 / L): 위가 둥근 넓은 탭 ----------
	if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder)
	{
		TArray<FVector2D> Pts = { FVector2D(-22, 11), FVector2D(-22, -4) };
		FGlyphPen::Cubic(Pts, FVector2D(-22, -11), FVector2D(-15, -12), FVector2D(0, -12));
		FGlyphPen::Cubic(Pts, FVector2D(15, -12), FVector2D(22, -11), FVector2D(22, -4));
		Pts.Append({ FVector2D(22, 11), FVector2D(-22, 11), FVector2D(-22, -4) });
		Pen.Lines(Pts, 2.4f);
		Pen.Text(Label, 0, 0.5, 14.f);
		return MaxLayer;
	}

	// ---------- 트리거 (LT / L2 / ZL): 위가 둥근 세로 탭 ----------
	if (Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Gamepad_RightTrigger)
	{
		TArray<FVector2D> Pts = { FVector2D(-15, 17), FVector2D(-15, -6) };
		FGlyphPen::Cubic(Pts, FVector2D(-15, -17), FVector2D(15, -17), FVector2D(15, -6));
		Pts.Append({ FVector2D(15, 17), FVector2D(-15, 17), FVector2D(-15, -6) });
		Pen.Lines(Pts, 2.4f);
		Pen.Text(Label, 0, 2.5, 13.f);
		return MaxLayer;
	}

	// ---------- 스틱 이동: 큰 원 + 큰 글자 (장식 없음) ----------
	if (Key == EKeys::Gamepad_Left2D || Key == EKeys::Gamepad_Right2D)
	{
		const bool bLeftStick = Key == EKeys::Gamepad_Left2D;
		Pen.Circle(0, 0, 20, 2.8f);
		Pen.Text(bLeftStick ? TEXT("L") : TEXT("R"), 0, 0.5, 22.f);
		return MaxLayer;
	}

	// ---------- 스틱 누르기: 속이 찬 원 + 어두운 글자 (이동과 한눈에 구분) ----------
	if (Key == EKeys::Gamepad_LeftThumbstick || Key == EKeys::Gamepad_RightThumbstick)
	{
		const bool bLeftStick = Key == EKeys::Gamepad_LeftThumbstick;
		Pen.Disc(0, 0, 21);
		const FString StickLabel = bPS ? Label : FString(bLeftStick ? TEXT("LS") : TEXT("RS"));
		Pen.TextColored(StickLabel, 0, 0.5, 17.f, FLinearColor(0.05f, 0.05f, 0.05f, Pen.Color.A));
		return MaxLayer + 1;
	}

	// ---------- 십자키: 십자 외곽선 + 누를 방향 채움 ----------
	const bool bUp = Key == EKeys::Gamepad_DPad_Up;
	const bool bDown = Key == EKeys::Gamepad_DPad_Down;
	const bool bDLeft = Key == EKeys::Gamepad_DPad_Left;
	const bool bDRight = Key == EKeys::Gamepad_DPad_Right;
	if (bUp || bDown || bDLeft || bDRight)
	{
		constexpr double W = 7.5;
		constexpr double L = 19.0;
		Pen.Lines({ FVector2D(-W, -L), FVector2D(W, -L), FVector2D(W, -W), FVector2D(L, -W), FVector2D(L, W), FVector2D(W, W),
			FVector2D(W, L), FVector2D(-W, L), FVector2D(-W, W), FVector2D(-L, W), FVector2D(-L, -W), FVector2D(-W, -W),
			FVector2D(-W, -L), FVector2D(W, -L) }, 2.2f);
		const FVector2D C = bUp ? FVector2D(0, -12.5) : (bDown ? FVector2D(0, 12.5) : (bDLeft ? FVector2D(-12.5, 0) : FVector2D(12.5, 0)));
		Pen.FillRect(C.X - 5, C.Y - 5, 10, 10);
		return MaxLayer;
	}

	// ---------- 작은 메뉴 버튼 ----------
	if (Key == EKeys::Gamepad_Special_Left || Key == EKeys::Gamepad_Special_Right)
	{
		const bool bLeftSpecial = Key == EKeys::Gamepad_Special_Left;
		if (bNintendo)
		{
			// − / +
			Pen.Circle(0, 0, 17, 2.4f);
			Pen.Line(-8, 0, 8, 0, 3.f);
			if (!bLeftSpecial) Pen.Line(0, -8, 0, 8, 3.f);
		}
		else if (bPS)
		{
			// 세로로 긴 작은 버튼: Create(점 6개) / Options(줄 3개)
			Pen.Lines(FGlyphPen::RoundRect(-10, -17, 20, 34, 7), 2.4f);
			if (bLeftSpecial)
			{
				for (const FVector2D& D : { FVector2D(-3.5, -8), FVector2D(3.5, -8), FVector2D(-3.5, -1), FVector2D(3.5, -1), FVector2D(-3.5, 6), FVector2D(3.5, 6) })
				{
					Pen.Dot(D.X, D.Y, 1.6);
				}
			}
			else
			{
				for (const double Y : { -7.0, 0.0, 7.0 }) Pen.Line(-5, Y, 5, Y, 2.2f);
			}
		}
		else
		{
			// Xbox: View(겹친 창 두 개) / Menu(줄 3개)
			Pen.Lines(FGlyphPen::RoundRect(-17, -17, 34, 34, 9), 2.4f);
			if (bLeftSpecial)
			{
				Pen.Lines(FGlyphPen::RoundRect(-8, -7, 10, 8, 0.5), 1.8f);
				Pen.Lines(FGlyphPen::RoundRect(-3, -2, 10, 8, 0.5), 1.8f);
			}
			else
			{
				for (const double Y : { -6.0, 0.0, 6.0 }) Pen.Line(-8, Y, 8, Y, 2.2f);
			}
		}
		return MaxLayer;
	}

	// 그 밖의 패드 키: 둥근 상자 + 글자
	Pen.Lines(FGlyphPen::RoundRect(-20, -14, 40, 28, 6), 2.2f);
	Pen.Text(Label, 0, 0.5, 12.f);
	return MaxLayer;
}

// =====================================================================
// 글자 → 그림 변환 공용 함수
// =====================================================================
bool ULCOGamepadGlyph::ParseLabel(const FText& Label, TArray<FKey>& OutKeys)
{
	OutKeys.Reset();
	FString Source = Label.ToString();
	Source.ReplaceInline(TEXT("D-pad"), TEXT(""));
	Source.ReplaceInline(TEXT("·"), TEXT("/"));
	Source.ReplaceInline(TEXT(","), TEXT("/"));
	TArray<FString> Tokens;
	Source.ParseIntoArray(Tokens, TEXT("/"), true);
	for (FString& Token : Tokens)
	{
		Token.TrimStartAndEndInline();
		if (Token.IsEmpty()) continue;
		FKey Found;
		if (!FindKeyForLabel(FText::FromString(Token), Found)) return false;
		OutKeys.Add(Found);
	}
	return !OutKeys.IsEmpty();
}

namespace LCOGamepadGlyphPrivate
{
	// 가로/세로 상자 안 Index 위치 바로 뒤에 Row를 끼움. Slate는 맨 뒤에만 붙으므로 뒤쪽 칸을 떼었다가 같은 설정으로 다시 붙임
	template<typename TBox, typename TSlot>
	bool InsertAfterInBox(TBox* Box, UWidget* Text, UWidget* Row)
	{
		const int32 Index = Box->GetChildIndex(Text);
		if (Index == INDEX_NONE) return false;
		struct FSaved { UWidget* Widget; FMargin Padding; FSlateChildSize Size; EHorizontalAlignment H; EVerticalAlignment V; };
		auto Save = [](UWidget* Widget) -> FSaved
		{
			const TSlot* Slot = Cast<TSlot>(Widget->Slot);
			return Slot ? FSaved{ Widget, Slot->GetPadding(), Slot->GetSize(), Slot->GetHorizontalAlignment(), Slot->GetVerticalAlignment() }
				: FSaved{ Widget, FMargin(), FSlateChildSize(ESlateSizeRule::Automatic), HAlign_Fill, VAlign_Fill };
		};
		auto Restore = [Box](const FSaved& Saved)
		{
			if (TSlot* Slot = Cast<TSlot>(Box->AddChild(Saved.Widget)))
			{
				Slot->SetPadding(Saved.Padding);
				Slot->SetSize(Saved.Size);
				Slot->SetHorizontalAlignment(Saved.H);
				Slot->SetVerticalAlignment(Saved.V);
			}
		};
		TArray<FSaved> Tail;
		for (int32 i = Index + 1; i < Box->GetChildrenCount(); ++i) Tail.Add(Save(Box->GetChildAt(i)));
		for (const FSaved& Saved : Tail) Box->RemoveChild(Saved.Widget);
		FSaved RowSaved = Save(Text);
		RowSaved.Widget = Row;
		RowSaved.Size = FSlateChildSize(ESlateSizeRule::Automatic);
		// 글자 상자가 칸을 꽉 채우고 가운데 정렬로 글자를 놓던 경우 → 그림 줄도 가운데 (퀵슬롯 안내 등)
		if (RowSaved.H == HAlign_Fill)
		{
			if (const UTextBlock* TextBlock = Cast<UTextBlock>(Text))
			{
				const ETextJustify::Type Justify = GetTextJustification(TextBlock);
				RowSaved.H = Justify == ETextJustify::Center ? HAlign_Center : (Justify == ETextJustify::Right ? HAlign_Right : HAlign_Left);
			}
		}
		Restore(RowSaved);
		for (const FSaved& Saved : Tail) Restore(Saved);
		return true;
	}

	// 가운데 정렬 글자였으면 그림 줄 양 끝에 늘어나는 빈칸을 넣어 줄이 넓게 잡혀도 가운데에 모이게 함
	void AddCenterSpacer(UWidgetTree* Tree, UHorizontalBox* Row, const UTextBlock* Text)
	{
		if (!Tree || !Row || !Text || GetTextJustification(Text) != ETextJustify::Center) return;
		if (UHorizontalBoxSlot* SpacerSlot = Row->AddChildToHorizontalBox(Tree->ConstructWidget<USpacer>()))
		{
			SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}

	// 글자 상자 옆(같은 자리)에 그림 줄을 붙임. 이미 화면에 올라간 위젯도 안전하게 (구조를 바꾸는 방식이 부모 종류마다 다름)
	UHorizontalBox* AttachGlyphRow(UWidgetTree* Tree, UTextBlock* Text, const FName RowName)
	{
		UPanelWidget* Parent = Text->GetParent();
		if (!Parent) return nullptr;
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), RowName);
		Row->SetVisibility(ESlateVisibility::Collapsed);

		if (UOverlay* Overlay = Cast<UOverlay>(Parent))
		{
			const UOverlaySlot* TextSlot = Cast<UOverlaySlot>(Text->Slot);
			if (UOverlaySlot* RowSlot = Overlay->AddChildToOverlay(Row))
			{
				EHorizontalAlignment H = TextSlot ? TextSlot->GetHorizontalAlignment() : HAlign_Center;
				if (H == HAlign_Fill)
				{
					const ETextJustify::Type Justify = GetTextJustification(Text);
					H = Justify == ETextJustify::Center ? HAlign_Center : (Justify == ETextJustify::Right ? HAlign_Right : HAlign_Left);
				}
				RowSlot->SetHorizontalAlignment(H);
				RowSlot->SetVerticalAlignment(VAlign_Center);
				if (TextSlot) RowSlot->SetPadding(TextSlot->GetPadding());
			}
			return Row;
		}
		if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
		{
			const UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(Text->Slot);
			if (UCanvasPanelSlot* RowSlot = Canvas->AddChildToCanvas(Row))
			{
				if (TextSlot)
				{
					RowSlot->SetLayout(TextSlot->GetLayout());
					RowSlot->SetZOrder(TextSlot->GetZOrder());
				}
				RowSlot->SetAutoSize(true);
			}
			return Row;
		}
		if (UHorizontalBox* HBox = Cast<UHorizontalBox>(Parent))
		{
			return InsertAfterInBox<UHorizontalBox, UHorizontalBoxSlot>(HBox, Text, Row) ? Row : nullptr;
		}
		if (UVerticalBox* VBox = Cast<UVerticalBox>(Parent))
		{
			return InsertAfterInBox<UVerticalBox, UVerticalBoxSlot>(VBox, Text, Row) ? Row : nullptr;
		}
		if (UContentWidget* Content = Cast<UContentWidget>(Parent))
		{
			// 테두리 / 크기 상자 / 버튼: 안쪽을 [글자 + 그림] 겹침으로 바꿈
			FMargin Padding;
			EHorizontalAlignment H = HAlign_Center;
			EVerticalAlignment V = VAlign_Center;
			if (const UBorderSlot* BorderSlot = Cast<UBorderSlot>(Text->Slot))
			{
				Padding = BorderSlot->GetPadding();
				H = BorderSlot->GetHorizontalAlignment();
				V = BorderSlot->GetVerticalAlignment();
			}
			Text->RemoveFromParent();
			UOverlay* Wrap = Tree->ConstructWidget<UOverlay>();
			if (UOverlaySlot* TextSlot = Wrap->AddChildToOverlay(Text))
			{
				TextSlot->SetHorizontalAlignment(HAlign_Center);
				TextSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UOverlaySlot* RowSlot = Wrap->AddChildToOverlay(Row))
			{
				RowSlot->SetHorizontalAlignment(HAlign_Center);
				RowSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UBorderSlot* WrapSlot = Cast<UBorderSlot>(Content->SetContent(Wrap)))
			{
				WrapSlot->SetPadding(Padding);
				WrapSlot->SetHorizontalAlignment(H);
				WrapSlot->SetVerticalAlignment(V);
			}
			return Row;
		}
		return nullptr;
	}
}

void ULCOGamepadGlyph::SyncTextBlock(UTextBlock* Text, float SizeScale)
{
	if (!Text) return;
	UWidgetTree* Tree = Cast<UWidgetTree>(Text->GetOuter());
	if (!Tree) return;

	const bool bPad = ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(Text);
	TArray<FKey> Keys;
	const bool bShowGlyph = bPad && ParseLabel(Text->GetText(), Keys);

	const FName RowName(*FString::Printf(TEXT("PadGlyphRow_%s"), *Text->GetName()));
	UHorizontalBox* Row = Cast<UHorizontalBox>(Tree->FindWidget(RowName));
	if (!Row)
	{
		if (!bShowGlyph) return;	// 아직 그림이 필요 없으면 구조를 건드리지 않음
		Row = LCOGamepadGlyphPrivate::AttachGlyphRow(Tree, Text, RowName);
		if (!Row) return;
	}

	// 키캡 테두리(글자를 감싼 Border)는 그림일 때 숨김
	UBorder* Keycap = nullptr;
	for (UPanelWidget* Up = Text->GetParent(); Up && !Keycap; Up = Up->GetParent())
	{
		Keycap = Cast<UBorder>(Up);
		if (!Cast<UOverlay>(Up) && !Keycap) break;	// 바로 바깥(겹침 하나까지)만 봄
	}
	auto& Hidden = LCOGamepadGlyphPrivate::HiddenKeycapBorders();
	if (Keycap)
	{
		if (bShowGlyph && !Hidden.Contains(Keycap))
		{
			Hidden.Add(Keycap, Keycap->Background);
			FSlateBrush NoDraw = Keycap->Background;
			NoDraw.DrawAs = ESlateBrushDrawType::NoDrawType;
			Keycap->SetBrush(NoDraw);
		}
		else if (!bShowGlyph)
		{
			if (const FSlateBrush* Original = Hidden.Find(Keycap))
			{
				Keycap->SetBrush(*Original);
				Hidden.Remove(Keycap);
			}
		}
	}

	if (!bShowGlyph)
	{
		LCOGamepadGlyphPrivate::GlyphActiveTexts().Remove(Text);
		Row->SetVisibility(ESlateVisibility::Collapsed);
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	LCOGamepadGlyphPrivate::GlyphActiveTexts().Add(Text);

	const float Size = FMath::Max(16.f, Text->GetFont().Size * SizeScale);
	const FLinearColor Tint = Text->GetColorAndOpacity().GetSpecifiedColor();
	Row->ClearChildren();
	LCOGamepadGlyphPrivate::AddCenterSpacer(Tree, Row, Text);
	for (int32 Index = 0; Index < Keys.Num(); ++Index)
	{
		if (UHorizontalBoxSlot* GlyphSlot = Row->AddChildToHorizontalBox(Create(Tree, Keys[Index], Size, Tint)))
		{
			GlyphSlot->SetVerticalAlignment(VAlign_Center);
			GlyphSlot->SetPadding(FMargin(Index > 0 ? 2.f : 0.f, 0.f, 0.f, 0.f));
		}
	}
	LCOGamepadGlyphPrivate::AddCenterSpacer(Tree, Row, Text);
	Row->SetVisibility(ESlateVisibility::HitTestInvisible);
	Text->SetVisibility(ESlateVisibility::Collapsed);
}

void ULCOGamepadGlyph::SyncTextWithKey(UTextBlock* Text, const FText& Pattern, const FText& KeyLabel, float SizeScale)
{
	if (!Text) return;
	FString PatternString = Pattern.ToString();
	Text->SetText(FText::FromString(PatternString.Replace(TEXT("{0}"), *KeyLabel.ToString())));

	UWidgetTree* Tree = Cast<UWidgetTree>(Text->GetOuter());
	if (!Tree) return;
	TArray<FKey> Keys;
	const bool bShowGlyph = ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(Text) && ParseLabel(KeyLabel, Keys)
		&& PatternString.Contains(TEXT("{0}"));

	const FName RowName(*FString::Printf(TEXT("PadGlyphRow_%s"), *Text->GetName()));
	UHorizontalBox* Row = Cast<UHorizontalBox>(Tree->FindWidget(RowName));
	if (!Row)
	{
		if (!bShowGlyph) return;
		Row = LCOGamepadGlyphPrivate::AttachGlyphRow(Tree, Text, RowName);
		if (!Row) return;
	}
	if (!bShowGlyph)
	{
		LCOGamepadGlyphPrivate::GlyphActiveTexts().Remove(Text);
		Row->SetVisibility(ESlateVisibility::Collapsed);
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	LCOGamepadGlyphPrivate::GlyphActiveTexts().Add(Text);

	// [앞 글자][그림][뒤 글자] 한 줄 (글자 모양은 원래 상자를 따라함)
	FString Before, After;
	PatternString.Split(TEXT("{0}"), &Before, &After);
	auto AddPart = [&](const FString& Part, bool bLeadingSpace, bool bTrailingSpace)
	{
		FString Trimmed = Part;
		Trimmed.TrimStartAndEndInline();
		if (Trimmed.IsEmpty()) return;
		UTextBlock* PartText = Tree->ConstructWidget<UTextBlock>();
		PartText->SetFont(Text->GetFont());
		PartText->SetColorAndOpacity(Text->GetColorAndOpacity());
		PartText->SetShadowOffset(Text->GetShadowOffset());
		PartText->SetShadowColorAndOpacity(Text->GetShadowColorAndOpacity());
		PartText->SetText(FText::FromString(Trimmed));
		if (UHorizontalBoxSlot* PartSlot = Row->AddChildToHorizontalBox(PartText))
		{
			PartSlot->SetVerticalAlignment(VAlign_Center);
			PartSlot->SetPadding(FMargin(bLeadingSpace ? 6.f : 0.f, 0.f, bTrailingSpace ? 6.f : 0.f, 0.f));
		}
	};
	Row->ClearChildren();
	LCOGamepadGlyphPrivate::AddCenterSpacer(Tree, Row, Text);
	// 대괄호로 감싼 키("[{0}]")는 그림만 남김
	if (Before.EndsWith(TEXT("["))) Before.LeftChopInline(1);
	if (After.StartsWith(TEXT("]"))) After.RightChopInline(1);
	AddPart(Before, false, true);
	const float Size = FMath::Max(16.f, Text->GetFont().Size * SizeScale);
	const FLinearColor Tint = Text->GetColorAndOpacity().GetSpecifiedColor();
	for (int32 Index = 0; Index < Keys.Num(); ++Index)
	{
		if (UHorizontalBoxSlot* GlyphSlot = Row->AddChildToHorizontalBox(Create(Tree, Keys[Index], Size, Tint)))
		{
			GlyphSlot->SetVerticalAlignment(VAlign_Center);
			GlyphSlot->SetPadding(FMargin(Index > 0 ? 2.f : 0.f, 0.f, 0.f, 0.f));
		}
	}
	// 한국어 조사("을", "를")처럼 띄어 쓰지 않은 뒤 글자는 붙임
	AddPart(After, After.StartsWith(TEXT(" ")) || After.IsEmpty(), false);
	LCOGamepadGlyphPrivate::AddCenterSpacer(Tree, Row, Text);
	Row->SetVisibility(ESlateVisibility::HitTestInvisible);
	Text->SetVisibility(ESlateVisibility::Collapsed);
}

void ULCOGamepadGlyph::SetKeyTextVisibility(UTextBlock* Text, ESlateVisibility Visibility)
{
	if (!Text) return;
	UHorizontalBox* Row = LCOGamepadGlyphPrivate::FindGlyphRow(Text);
	const bool bActive = Row && LCOGamepadGlyphPrivate::GlyphActiveTexts().Contains(Text);
	if (bActive)
	{
		if (Text->GetVisibility() != ESlateVisibility::Collapsed) Text->SetVisibility(ESlateVisibility::Collapsed);
		if (Row->GetVisibility() != Visibility) Row->SetVisibility(Visibility);
		return;
	}
	if (Text->GetVisibility() != Visibility) Text->SetVisibility(Visibility);
	if (Row && Row->GetVisibility() != ESlateVisibility::Collapsed) Row->SetVisibility(ESlateVisibility::Collapsed);
}

void ULCOGamepadGlyph::MirrorRenderState(UTextBlock* Text)
{
	UHorizontalBox* Row = LCOGamepadGlyphPrivate::FindGlyphRow(Text);
	if (!Row || !LCOGamepadGlyphPrivate::GlyphActiveTexts().Contains(Text)) return;
	Row->SetRenderOpacity(Text->GetRenderOpacity());
	Row->SetRenderTranslation(Text->GetRenderTransform().Translation);
}

void ULCOGamepadGlyph::SyncTextBlocks(UUserWidget* Owner, float SizeScale)
{
	if (!Owner || !Owner->WidgetTree) return;
	// 이름이 Keycap / KeyCap 인 글자 상자 전부
	TArray<UWidget*> All;
	Owner->WidgetTree->GetAllWidgets(All);
	for (UWidget* Widget : All)
	{
		UTextBlock* Text = Cast<UTextBlock>(Widget);
		if (!Text) continue;
		const FString Name = Text->GetName();
		if (Name.Contains(TEXT("Keycap")) || Name.Contains(TEXT("KeyCap")))
		{
			SyncTextBlock(Text, SizeScale);
		}
	}
}

// ---------- Slate 버전 ----------
void SLCOPadGlyph::Construct(const FArguments& InArgs)
{
	Key = InArgs._Key;
	GlyphSize = InArgs._Size;
	Tint = InArgs._Tint;
	SetCanTick(false);
}

FVector2D SLCOPadGlyph::ComputeDesiredSize(float) const
{
	return Key.Get().IsValid() ? FVector2D(GlyphSize, GlyphSize) : FVector2D::ZeroVector;
}

int32 SLCOPadGlyph::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	return ULCOGamepadGlyph::PaintKey(Key.Get(), Tint.Get().GetSpecifiedColor(), AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
}

TSharedRef<SWidget> ULCOGamepadGlyph::MakeSlateKeyLabel(const UObject* Context, TAttribute<FText> Label, const FSlateFontInfo& Font,
	const FSlateColor& Color, float SizeScale)
{
	TWeakObjectPtr<const UObject> WeakContext = Context;
	auto KeysNow = [WeakContext, Label]() -> TArray<FKey>
	{
		TArray<FKey> Keys;
		if (WeakContext.IsValid() && ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(WeakContext.Get()))
		{
			ParseLabel(Label.Get(), Keys);
		}
		return Keys;
	};
	const float Size = FMath::Max(16.f, Font.Size * SizeScale);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		.Visibility_Lambda([KeysNow] { return KeysNow().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; });
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Index > 0 ? 2.f : 0.f, 0.f, 0.f, 0.f)
		[
			SNew(SLCOPadGlyph)
			.Size(Size)
			.Tint(Color)
			.Key_Lambda([KeysNow, Index] { const TArray<FKey> Keys = KeysNow(); return Keys.IsValidIndex(Index) ? Keys[Index] : FKey(); })
		];
	}
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(Font).ColorAndOpacity(Color).Text(Label)
			.Visibility_Lambda([KeysNow] { return KeysNow().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			Row
		];
}

TSharedRef<SWidget> ULCOGamepadGlyph::MakeSlateKeycap(const UObject* Context, TAttribute<FText> Label, const FSlateFontInfo& Font,
	const FSlateColor& Color, const FSlateBrush* Brush, const FMargin& Padding, float SizeScale)
{
	TWeakObjectPtr<const UObject> WeakContext = Context;
	return SNew(SBorder)
		.BorderImage_Lambda([WeakContext, Label, Brush]() -> const FSlateBrush*
		{
			return IsShowingGlyph(WeakContext.Get(), Label.Get()) ? FCoreStyle::Get().GetBrush(TEXT("NoBrush")) : Brush;
		})
		.Padding_Lambda([WeakContext, Label, Padding]() -> FMargin
		{
			return IsShowingGlyph(WeakContext.Get(), Label.Get()) ? FMargin(0.f) : Padding;
		})
		[
			MakeSlateKeyLabel(Context, Label, Font, Color, SizeScale)
		];
}

bool ULCOGamepadGlyph::IsShowingGlyph(const UObject* Context, const FText& Label)
{
	TArray<FKey> Keys;
	return Context && ULCOGameSettingsSubsystem::UsesGamepadControlHintsForWorld(Context) && ParseLabel(Label, Keys);
}
