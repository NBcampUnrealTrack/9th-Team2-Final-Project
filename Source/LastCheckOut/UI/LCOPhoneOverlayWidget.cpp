#include "UI/LCOPhoneOverlayWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOModalStyle.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOSenseComponent.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UI/LCOTutorialSubsystem.h"
#include "UI/LCOGamepadGlyph.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

// =====================================================================
// 픽토그램 그리기 도구 (시안 SVG와 같은 120 단위 좌표)
// =====================================================================
namespace
{
	constexpr float LineMain = 2.6f;	// 주 선
	constexpr float LineThin = 1.6f;	// 보조 선
	constexpr float AlphaThin = 0.35f;	// 보조 선 투명도
	constexpr float AlphaFace = 0.18f;	// 강조 면 투명도

	float Smooth(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }
	float Phase(float Time, float Period) { return FMath::Fmod(Time, Period) / Period; }

	struct FPicPen
	{
		FPaintContext& Ctx;
		FVector2D Origin;
		float Scale = 1.f;

		FVector2D P(const FVector2D& U) const { return Origin + U * Scale; }

		void Lines(const TArray<FVector2D>& Units, float Alpha, float Thick) const
		{
			if (Units.Num() < 2 || Alpha <= 0.f) return;
			TArray<FVector2D> Pts;
			Pts.Reserve(Units.Num());
			for (const FVector2D& U : Units) Pts.Add(P(U));
			UWidgetBlueprintLibrary::DrawLines(Ctx, Pts, FLinearColor(1.f, 1.f, 1.f, FMath::Min(Alpha, 1.f)), true, FMath::Max(1.f, Thick * Scale));
		}

		void Line(float X1, float Y1, float X2, float Y2, float Alpha, float Thick) const
		{
			Lines({ FVector2D(X1, Y1), FVector2D(X2, Y2) }, Alpha, Thick);
		}

		// 닫힌 도형: 끝점을 시작점에 붙이고 첫 변 방향으로 조금 더 그려 이음매 틈을 없앰
		void Loop(TArray<FVector2D> Units, float Alpha, float Thick) const
		{
			if (Units.Num() < 3) return;
			const FVector2D First = Units[0];
			const FVector2D Second = Units[1];
			if (!Units.Last().Equals(First, 0.001f)) Units.Add(First);
			const FVector2D Edge = Second - First;
			const float Overlap = FMath::Max(1.5f, Thick * Scale) / FMath::Max(Scale, 0.01f);
			Units.Add(First + Edge.GetSafeNormal() * FMath::Min(Overlap, static_cast<float>(Edge.Size())));
			Lines(Units, Alpha, Thick);
		}

		static TArray<FVector2D> ArcPts(float CX, float CY, float R, float StartDeg, float SweepDeg)
		{
			const int32 N = FMath::Clamp(FMath::CeilToInt(FMath::Abs(SweepDeg) / 6.f), 4, 90);
			TArray<FVector2D> Pts;
			Pts.Reserve(N + 1);
			for (int32 i = 0; i <= N; ++i)
			{
				const float A = FMath::DegreesToRadians(StartDeg + SweepDeg * i / N);
				Pts.Add(FVector2D(CX + FMath::Cos(A) * R, CY + FMath::Sin(A) * R));
			}
			return Pts;
		}

		// 2차 베지어 (T1 = 0~1 까지만 그림)
		static TArray<FVector2D> QuadPts(const FVector2D& A, const FVector2D& C, const FVector2D& B, float T1 = 1.f, int32 N = 18)
		{
			TArray<FVector2D> Pts;
			const int32 Steps = FMath::Max(2, FMath::CeilToInt(N * T1));
			Pts.Reserve(Steps + 1);
			for (int32 i = 0; i <= Steps; ++i)
			{
				const float T = T1 * i / Steps;
				const float U = 1.f - T;
				Pts.Add(A * (U * U) + C * (2.f * U * T) + B * (T * T));
			}
			return Pts;
		}

		static TArray<FVector2D> RoundRectPts(float X, float Y, float W, float H, float R)
		{
			R = FMath::Min(R, FMath::Min(W, H) * 0.5f);
			TArray<FVector2D> Pts;
			Pts.Append(ArcPts(X + W - R, Y + R, R, -90.f, 90.f));
			Pts.Append(ArcPts(X + W - R, Y + H - R, R, 0.f, 90.f));
			Pts.Append(ArcPts(X + R, Y + H - R, R, 90.f, 90.f));
			Pts.Append(ArcPts(X + R, Y + R, R, 180.f, 90.f));
			const FVector2D First = Pts[0];
			Pts.Add(First);
			return Pts;
		}

		static TArray<FVector2D> Rotated(TArray<FVector2D> Pts, float CX, float CY, float Deg)
		{
			const float A = FMath::DegreesToRadians(Deg);
			const float C = FMath::Cos(A);
			const float S = FMath::Sin(A);
			for (FVector2D& V : Pts)
			{
				const FVector2D D = V - FVector2D(CX, CY);
				V = FVector2D(CX + D.X * C - D.Y * S, CY + D.X * S + D.Y * C);
			}
			return Pts;
		}

		// 원: 이음매 없는 링 메시 (안팎 1px 페더로 안티앨리어싱, 겹쳐 그리는 곳 없음)
		void Circle(float CX, float CY, float R, float Alpha, float Thick) const { Ring(CX, CY, R, FLinearColor(1.f, 1.f, 1.f, Alpha), Thick * Scale); }

		void Ring(float CX, float CY, float R, const FLinearColor& Color, float ThickPx) const
		{
			if (R <= 0.f || Color.A <= 0.f) return;
			const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
			FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
			if (!Brush || !Renderer) return;
			const FVector2D C = P(FVector2D(CX, CY));
			const float RadiusPx = R * Scale;
			const float Half = FMath::Max(0.5f, ThickPx * 0.5f);
			const float Feather = 1.f;
			const float Radii[4] = { FMath::Max(0.f, RadiusPx - Half - Feather), FMath::Max(0.f, RadiusPx - Half), RadiusPx + Half, RadiusPx + Half + Feather };
			FLinearColor Tinted = Color;
			Tinted.A = FMath::Min(Tinted.A, 1.f) * Ctx.WidgetStyle.GetColorAndOpacityTint().A;
			const FColor Solid = Tinted.ToFColor(true);
			FColor Clear = Solid;
			Clear.A = 0;
			const FColor RingColors[4] = { Clear, Solid, Solid, Clear };
			const FSlateResourceHandle Handle = Renderer->GetResourceHandle(*Brush);
			const FSlateRenderTransform& Transform = Ctx.AllottedGeometry.GetAccumulatedRenderTransform();
			const int32 Segs = FMath::Clamp(FMath::CeilToInt((RadiusPx + Half) * 0.8f), 24, 160);
			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			Verts.Reserve(Segs * 4);
			Indices.Reserve(Segs * 18);
			for (int32 i = 0; i < Segs; ++i)
			{
				const float A = 2.f * PI * i / Segs;
				const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
				for (int32 r = 0; r < 4; ++r)
				{
					const FVector2D V = C + Dir * Radii[r];
					Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(V.X, V.Y), FVector2f(0.f, 0.f), RingColors[r]));
				}
			}
			for (int32 i = 0; i < Segs; ++i)
			{
				const SlateIndex A0 = static_cast<SlateIndex>(i * 4);
				const SlateIndex B0 = static_cast<SlateIndex>(((i + 1) % Segs) * 4);
				for (int32 r = 0; r < 3; ++r)
				{
					Indices.Add(A0 + r); Indices.Add(B0 + r); Indices.Add(A0 + r + 1);
					Indices.Add(A0 + r + 1); Indices.Add(B0 + r); Indices.Add(B0 + r + 1);
				}
			}
			++Ctx.MaxLayer;
			FSlateDrawElement::MakeCustomVerts(Ctx.OutDrawElements, Ctx.MaxLayer, Handle, Verts, Indices, nullptr, 0, 0);
		}
		void Arc(float CX, float CY, float R, float StartDeg, float SweepDeg, float Alpha, float Thick) const { Lines(ArcPts(CX, CY, R, StartDeg, SweepDeg), Alpha, Thick); }

		void DashedCircle(float CX, float CY, float R, float DashDeg, float GapDeg, float Alpha, float Thick) const
		{
			for (float A = 0.f; A < 360.f; A += DashDeg + GapDeg) Arc(CX, CY, R, A, DashDeg, Alpha, Thick);
		}

		// 볼록 / 별 모양 다각형 채우기 (Center 기준 부채꼴 분할)
		void Fill(const TArray<FVector2D>& Units, const FLinearColor& Color, const FVector2D* Center = nullptr) const
		{
			if (Units.Num() < 3 || Color.A <= 0.f) return;
			const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
			FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
			if (!Brush || !Renderer) return;

			FLinearColor Tinted = Color;
			Tinted.A = FMath::Min(Tinted.A, 1.f) * Ctx.WidgetStyle.GetColorAndOpacityTint().A;
			const FColor Col = Tinted.ToFColor(true);
			const FSlateResourceHandle Handle = Renderer->GetResourceHandle(*Brush);
			const FSlateRenderTransform& Transform = Ctx.AllottedGeometry.GetAccumulatedRenderTransform();

			FVector2D Mid = FVector2D::ZeroVector;
			if (Center)
			{
				Mid = *Center;
			}
			else
			{
				for (const FVector2D& U : Units) Mid += U;
				Mid /= static_cast<double>(Units.Num());
			}

			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			Verts.Reserve(Units.Num() + 1);
			Indices.Reserve(Units.Num() * 3);
			auto AddVert = [&](const FVector2D& U)
			{
				const FVector2D L = P(U);
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(L.X, L.Y), FVector2f(0.f, 0.f), Col));
			};
			AddVert(Mid);
			for (const FVector2D& U : Units) AddVert(U);
			const int32 N = Units.Num();
			for (int32 i = 0; i < N; ++i)
			{
				Indices.Add(0);
				Indices.Add(static_cast<SlateIndex>(i + 1));
				Indices.Add(static_cast<SlateIndex>((i + 1) % N + 1));
			}
			++Ctx.MaxLayer;
			FSlateDrawElement::MakeCustomVerts(Ctx.OutDrawElements, Ctx.MaxLayer, Handle, Verts, Indices, nullptr, 0, 0);
		}

		void FillWhite(const TArray<FVector2D>& Units, float Alpha, const FVector2D* Center = nullptr) const
		{
			Fill(Units, FLinearColor(1.f, 1.f, 1.f, Alpha), Center);
		}

		// 채운 원 (가장자리에 얇은 안티앨리어싱 선을 한 번 더 그림)
		void Disk(float CX, float CY, float R, const FLinearColor& Color) const
		{
			if (R <= 0.f || Color.A <= 0.f) return;
			Fill(ArcPts(CX, CY, R, 0.f, 360.f), Color);
			Ring(CX, CY, R, Color, 1.f);
		}
		void DiskWhite(float CX, float CY, float R, float Alpha) const { Disk(CX, CY, R, FLinearColor(1.f, 1.f, 1.f, Alpha)); }
	};

	bool IsTilePicto(ELCOTutorialPicto Picto)
	{
		return Picto >= ELCOTutorialPicto::CameraWheel;
	}

	// 아몬드 모양 눈 (Open = 위아래로 벌어진 정도 0~1)
	TArray<FVector2D> EyePts(float Left, float Right, float CY, float Height, float Open)
	{
		const float MidX = (Left + Right) * 0.5f;
		TArray<FVector2D> Pts = FPicPen::QuadPts(FVector2D(Left, CY), FVector2D(MidX, CY - Height * Open), FVector2D(Right, CY));
		TArray<FVector2D> Lower = FPicPen::QuadPts(FVector2D(Right, CY), FVector2D(MidX, CY + Height * Open), FVector2D(Left, CY));
		Lower.RemoveAt(0);
		Pts.Append(Lower);
		return Pts;
	}

	// 전화 수화기 외곽선 (24 격자, 윗귀 / 아래 송화구가 대각선 대칭). 반환 = Offset + 격자 좌표 * GridScale
	TArray<FVector2D> HandsetPts(const FVector2D& Offset, float GridScale)
	{
		auto Cubic = [](TArray<FVector2D>& Out, const FVector2D& B, const FVector2D& C, const FVector2D& D, int32 N)
		{
			const FVector2D A = Out.Last();
			for (int32 i = 1; i <= N; ++i)
			{
				const double T = static_cast<double>(i) / N;
				const double U = 1.0 - T;
				Out.Add(A * (U * U * U) + B * (3.0 * U * U * T) + C * (3.0 * U * T * T) + D * (T * T * T));
			}
		};

		// 귀 쪽 절반: 왼쪽 위 모서리 → 귀 윗면 → 귀 바깥 → 손잡이 안쪽으로 꺾이는 곳
		TArray<FVector2D> Ear = { FVector2D(3.0, 4.2) };
		Cubic(Ear, FVector2D(3.0, 3.5), FVector2D(3.5, 3.0), FVector2D(4.2, 3.0), 6);
		Ear.Add(FVector2D(7.6, 3.0));
		Cubic(Ear, FVector2D(8.2, 3.0), FVector2D(8.6, 3.4), FVector2D(8.6, 4.0), 6);
		Cubic(Ear, FVector2D(8.6, 5.0), FVector2D(8.75, 6.0), FVector2D(9.05, 6.9), 8);
		Cubic(Ear, FVector2D(9.2, 7.35), FVector2D(9.1, 7.8), FVector2D(8.75, 8.1), 6);
		Ear.Add(FVector2D(7.2, 9.5));

		// 손잡이 안쪽 곡선 → 송화구 쪽 (귀 쪽을 (x, y) → (24 - y, 24 - x)로 뒤집음) → 손잡이 바깥 곡선
		TArray<FVector2D> Pts = Ear;
		Cubic(Pts, FVector2D(8.3, 11.9), FVector2D(12.1, 15.7), FVector2D(14.5, 16.8), 30);
		for (int32 i = Ear.Num() - 2; i >= 0; --i)
		{
			Pts.Add(FVector2D(24.0 - Ear[i].Y, 24.0 - Ear[i].X));
		}
		Cubic(Pts, FVector2D(10.6, 21.0), FVector2D(3.0, 13.4), FVector2D(3.0, 4.2), 40);
		Pts.Pop();	// 시작점과 같은 점

		// 꺾인 곳만 살짝 둥글게 (곡선 위 점은 그대로)
		const int32 Num = Pts.Num();
		TArray<FVector2D> Out;
		Out.Reserve(Num * 2);
		for (int32 i = 0; i < Num; ++i)
		{
			const FVector2D& V = Pts[i];
			const FVector2D D1 = Pts[(i + Num - 1) % Num] - V;
			const FVector2D D2 = Pts[(i + 1) % Num] - V;
			const double L1 = D1.Size();
			const double L2 = D2.Size();
			if (L1 < KINDA_SMALL_NUMBER || L2 < KINDA_SMALL_NUMBER || FVector2D::DotProduct(D1 / L1, D2 / L2) < -0.98)
			{
				Out.Add(V);
				continue;
			}
			const double Cut = FMath::Min(0.4, FMath::Min(L1, L2) * 0.5);
			const FVector2D A = V + D1 / L1 * Cut;
			const FVector2D B = V + D2 / L2 * Cut;
			for (int32 k = 0; k <= 4; ++k)
			{
				const double T = k / 4.0;
				const double U = 1.0 - T;
				Out.Add(A * (U * U) + V * (2.0 * U * T) + B * (T * T));
			}
		}
		for (FVector2D& P : Out)
		{
			P = Offset + P * GridScale;
		}
		return Out;
	}

	void DrawPicto(const FPicPen& Pen, ELCOTutorialPicto Picto, float Time, float Progress, int32 PageIndex, int32 PageCount, const FVector2D& Size)
	{
		switch (Picto)
		{
		case ELCOTutorialPicto::Handset:	// 36 x 24 단위: 깜빡이는 점 + 수화기
		{
			const float Blink = 0.6f + 0.4f * FMath::Cos(Time * 2.f * PI / 1.6f);
			Pen.DiskWhite(3.f, 12.f, 3.f, Blink);
			// 격자 3~21 → x 12.5~33.5, y 1.5~22.5
			constexpr float GridScale = 21.f / 18.f;
			Pen.Loop(HandsetPts(FVector2D(12.5f - 3.f * GridScale, 1.5f - 3.f * GridScale), GridScale), 1.f, 1.6f);	// 반투명이면 겹치는 이음매가 진해짐
			break;
		}
		case ELCOTutorialPicto::SavePhone:	// 120 단위: 격자 3~21 → 15~105
			Pen.Loop(HandsetPts(FVector2D::ZeroVector, 5.f), 1.f, 3.5f);	// 반투명이면 겹치는 이음매가 진해짐
			break;

		case ELCOTutorialPicto::Next:	// 24 단위
			Pen.Lines({ FVector2D(9.f, 5.f), FVector2D(16.f, 12.f), FVector2D(9.f, 19.f) }, 0.3f, 1.8f);
			break;

		case ELCOTutorialPicto::PageDots:	// 픽셀 단위
		{
			const float R = FMath::Min(3.5f, Size.Y * 0.4f);
			for (int32 i = 0; i < PageCount; ++i)
			{
				const float X = R + 1.f + i * (R * 2.f + 8.f);
				if (i == PageIndex) Pen.DiskWhite(X, Size.Y * 0.5f, R, 1.f);
				else Pen.Circle(X, Size.Y * 0.5f, R, 0.55f, 1.f);
			}
			break;
		}
		case ELCOTutorialPicto::HoldRing:	// 46 단위
			Pen.Circle(23.f, 23.f, 21.f, 0.2f, 2.f);
			if (Progress > 0.001f) Pen.Arc(23.f, 23.f, 21.f, -90.f, 360.f * Progress, 1.f, 2.f);
			break;

		// ---------------- 카메라 ----------------
		case ELCOTutorialPicto::CameraWheel:
		{
			Pen.DashedCircle(60.f, 60.f, 50.f, 2.3f, 5.7f, AlphaThin, LineThin);
			// 선택된 칸 (위)
			TArray<FVector2D> Wedge = FPicPen::ArcPts(60.f, 60.f, 42.f, -120.f, 60.f);
			Wedge.Append(FPicPen::ArcPts(60.f, 60.f, 18.f, -60.f, -60.f));
			const FVector2D WedgeCenter(60.f, 30.f);
			Pen.FillWhite(Wedge, AlphaFace, &WedgeCenter);
			const FVector2D WedgeFirst = Wedge[0];
			Wedge.Add(WedgeFirst);	// TArray::Add에 자기 원소 참조를 넘기면 assert
			Pen.Loop(Wedge, 1.f, LineMain);
			Pen.Circle(60.f, 60.f, 42.f, AlphaThin, LineThin);
			Pen.Circle(60.f, 60.f, 18.f, AlphaThin, LineThin);
			Pen.Line(78.f, 60.f, 102.f, 60.f, AlphaThin, LineThin);
			Pen.Line(42.f, 60.f, 18.f, 60.f, AlphaThin, LineThin);
			Pen.Line(69.f, 75.6f, 81.f, 96.4f, AlphaThin, LineThin);
			Pen.Line(51.f, 75.6f, 39.f, 96.4f, AlphaThin, LineThin);
			// 카메라 아이콘
			Pen.Loop(FPicPen::RoundRectPts(52.5f, 28.f, 15.f, 10.f, 2.f), 1.f, 2.f);
			Pen.Circle(60.f, 33.f, 2.6f, 1.f, 2.f);
			Pen.Lines({ FVector2D(56.5f, 28.f), FVector2D(56.5f, 26.2f), FVector2D(60.5f, 26.2f), FVector2D(60.5f, 28.f) }, 1.f, 2.f);
			// 나머지 칸
			const FVector2D Others[5] = { FVector2D(86.f, 45.f), FVector2D(86.f, 75.f), FVector2D(60.f, 90.f), FVector2D(34.f, 75.f), FVector2D(34.f, 45.f) };
			for (const FVector2D& O : Others) Pen.DiskWhite(O.X, O.Y, 2.2f, 0.45f);
			// 마우스 방향 커서
			const float Bob = FMath::Sin(Time * 2.f * PI / 1.6f) * 2.5f;
			const FVector2D CursorCenter(60.f, 56.f + Bob);
			Pen.FillWhite({ FVector2D(60.f, 51.f + Bob), FVector2D(64.5f, 62.f + Bob), FVector2D(60.f, 59.2f + Bob), FVector2D(55.5f, 62.f + Bob) }, 1.f, &CursorCenter);
			break;
		}
		case ELCOTutorialPicto::CameraAim:
		{
			const float T = Phase(Time, 2.6f);
			const float Align = Smooth((T - 0.25f) / 0.3f);
			const float Lock = Smooth((T - 0.45f) / 0.15f);
			const float BracketAlpha = FMath::Lerp(0.45f, 1.f, Lock);
			const float Shrink = FMath::Lerp(1.f, 0.94f, Lock);
			auto B = [Shrink](float X, float Y) { return FVector2D(60.f + (X - 60.f) * Shrink, 60.f + (Y - 60.f) * Shrink); };
			Pen.Lines({ B(20.f, 40.f), B(20.f, 28.f), B(32.f, 28.f) }, BracketAlpha, LineMain);
			Pen.Lines({ B(88.f, 28.f), B(100.f, 28.f), B(100.f, 40.f) }, BracketAlpha, LineMain);
			Pen.Lines({ B(100.f, 80.f), B(100.f, 92.f), B(88.f, 92.f) }, BracketAlpha, LineMain);
			Pen.Lines({ B(32.f, 92.f), B(20.f, 92.f), B(20.f, 80.f) }, BracketAlpha, LineMain);
			Pen.Circle(60.f, 60.f, 17.f, 1.f, LineMain);
			Pen.DashedCircle(60.f, 60.f, 24.f, 3.5f, 8.5f, AlphaThin, LineThin);
			Pen.Line(43.f, 60.f, 77.f, 60.f, AlphaThin, LineThin);
			const float Off = FMath::Lerp(7.f, 0.f, Align);
			Pen.Line(60.f + Off, 44.f, 60.f + Off, 59.f, 1.f, LineMain);
			Pen.Line(60.f, 61.f, 60.f, 76.f, 1.f, LineMain);
			// 노출계 바늘
			Pen.Line(108.f, 46.f, 108.f, 74.f, AlphaThin, LineThin);
			const float NeedleY = FMath::Lerp(68.f, 60.f, Align);
			Pen.Line(104.f, NeedleY, 112.f, NeedleY, 1.f, 2.f);
			break;
		}
		case ELCOTutorialPicto::CameraShot:
		{
			const float T = Phase(Time, 2.4f);
			const float Flash = FMath::Clamp(1.f - FMath::Abs(T - 0.66f) / 0.08f, 0.f, 1.f);
			Pen.Loop(FPicPen::RoundRectPts(12.f, 50.f, 54.f, 36.f, 5.f), 1.f, LineMain);
			Pen.Lines({ FVector2D(22.f, 50.f), FVector2D(22.f, 44.f), FVector2D(35.f, 44.f), FVector2D(35.f, 50.f) }, 1.f, LineMain);
			Pen.Circle(39.f, 68.f, 10.f, 1.f, LineMain);
			Pen.Circle(39.f, 68.f, 3.5f, 1.f, LineMain);
			Pen.Line(57.f, 40.f, 61.f, 33.f, Flash, 2.2f);
			Pen.Line(64.f, 44.f, 71.f, 40.f, Flash, 2.2f);
			Pen.Line(49.f, 37.f, 48.f, 29.f, Flash, 2.2f);
			// 폴라로이드 (플래시 순간 사진 면이 밝아짐)
			Pen.FillWhite(FPicPen::Rotated({ FVector2D(81.5f, 55.5f), FVector2D(102.5f, 55.5f), FVector2D(102.5f, 74.5f), FVector2D(81.5f, 74.5f) }, 92.f, 70.f, 8.f), AlphaFace + Flash * 0.3f);
			Pen.Loop(FPicPen::Rotated(FPicPen::RoundRectPts(78.f, 52.f, 28.f, 34.f, 1.5f), 92.f, 70.f, 8.f), 1.f, LineMain);
			Pen.Lines(FPicPen::Rotated({ FVector2D(83.f, 81.f), FVector2D(95.f, 81.f) }, 92.f, 70.f, 8.f), AlphaThin, LineThin);
			Pen.Lines(FPicPen::QuadPts(FVector2D(68.f, 66.f), FVector2D(73.f, 63.f), FVector2D(77.f, 65.f), 1.f, 6), AlphaThin, LineThin);
			break;
		}

		// ---------------- 감각 ----------------
		case ELCOTutorialPicto::FlashlightBeam:
		case ELCOTutorialPicto::UVTrace:
		{
			const bool bUV = Picto == ELCOTutorialPicto::UVTrace;
			const float Beam = 0.66f + 0.34f * Smooth(Phase(Time, 1.8f));
			Pen.Loop({ {25.f, 53.f}, {48.f, 53.f}, {59.f, 46.f}, {65.f, 46.f}, {65.f, 74.f},
				{59.f, 74.f}, {48.f, 67.f}, {25.f, 67.f} }, 1.f, LineMain);
			Pen.Line(32.f, 53.f, 32.f, 67.f, AlphaThin, LineThin);
			Pen.Line(70.f, 49.f, 96.f, 36.f, Beam, LineThin);
			Pen.Line(70.f, 71.f, 96.f, 84.f, Beam, LineThin);
			if (bUV)
			{
				Pen.Lines({ {78.f, 62.f}, {85.f, 54.f}, {91.f, 66.f}, {98.f, 57.f} }, Beam, LineMain);
			}
			else
			{
				Pen.Line(72.f, 60.f, 97.f, 60.f, Beam, LineThin);
			}
			break;
		}
		case ELCOTutorialPicto::SenseHold:
		{
			// 누르는 동안 감은 눈 → 서서히 뜬 눈 (원 게이지 없음)
			const float T = Phase(Time, 2.4f);
			const float Open = Smooth((T - 0.15f) / 0.55f);
			const float Lash = 1.f - FMath::Clamp((T - 0.15f) / 0.2f, 0.f, 1.f);
			Pen.Lines(FPicPen::QuadPts(FVector2D(36.f, 58.f), FVector2D(60.f, 74.f), FVector2D(84.f, 58.f)), Lash, LineMain);
			Pen.Line(43.f, 65.f, 39.5f, 71.f, Lash, 2.2f);
			Pen.Line(60.f, 68.5f, 60.f, 75.5f, Lash, 2.2f);
			Pen.Line(77.f, 65.f, 80.5f, 71.f, Lash, 2.2f);
			if (Open > 0.02f)
			{
				Pen.Lines(EyePts(34.f, 86.f, 60.f, 20.f, Open), 1.f, LineMain);
				if (Open > 0.2f)
				{
					Pen.DiskWhite(60.f, 60.f, 8.f * Open, 1.f);
				}
			}
			break;
		}
		case ELCOTutorialPicto::SenseActive:
		{
			for (int32 i = 0; i < 3; ++i)
			{
				const float Local = Time - i * 0.3f;
				if (Local < 0.f) continue;
				const float Q = Phase(Local, 1.8f);
				Pen.Circle(60.f, 60.f, 40.f * FMath::Lerp(0.55f, 1.25f, Q), 0.9f * (1.f - Q), LineThin);
			}
			Pen.Lines(EyePts(32.f, 88.f, 60.f, 24.f, 1.f), 1.f, LineMain);
			Pen.DiskWhite(60.f, 60.f, 9.f, 1.f);
			break;
		}
		case ELCOTutorialPicto::SenseCharges:
		{
			// Illustrate one charge recovering without implying a fixed maximum.
			const float T = Phase(Time, 2.4f);
			const float Drain = Smooth((T - 0.4f) / 0.2f);
			Pen.Circle(60.f, 49.f, 17.f, AlphaThin, LineThin);
			Pen.Arc(60.f, 49.f, 17.f, -90.f, 360.f * FMath::Lerp(0.12f, 1.f, T), 1.f, LineMain);
			Pen.DiskWhite(60.f, 49.f, 5.f, FMath::Lerp(AlphaThin, 1.f, T));
			Pen.Loop(FPicPen::RoundRectPts(24.f, 72.f, 72.f, 9.f, 4.5f), AlphaThin, LineThin);
			Pen.FillWhite(FPicPen::RoundRectPts(26.f, 74.f, FMath::Lerp(68.f, 16.f, Drain), 5.f, 2.5f), 1.f);
			TArray<FVector2D> Wave = FPicPen::QuadPts(FVector2D(52.f, 90.f), FVector2D(56.f, 86.f), FVector2D(60.f, 90.f), 1.f, 8);
			Wave.Append(FPicPen::QuadPts(FVector2D(60.f, 90.f), FVector2D(64.f, 94.f), FVector2D(68.f, 90.f), 1.f, 8));
			Pen.Lines(Wave, AlphaThin * Drain, LineThin);
			break;
		}

		// ---------------- 수첩 ----------------
		case ELCOTutorialPicto::NotebookOpen:
			Pen.Loop(FPicPen::RoundRectPts(34.f, 24.f, 52.f, 72.f, 4.f), 1.f, LineMain);
			Pen.Line(43.f, 24.f, 43.f, 96.f, 1.f, LineMain);
			Pen.Line(78.f, 24.f, 78.f, 96.f, 1.f, 2.f);
			Pen.Lines({ FVector2D(62.f, 96.f), FVector2D(62.f, 106.f), FVector2D(66.f, 103.f), FVector2D(70.f, 106.f), FVector2D(70.f, 96.f) }, 1.f, 2.f);
			Pen.Line(52.f, 46.f, 70.f, 46.f, AlphaThin, LineThin);
			Pen.Line(52.f, 54.f, 64.f, 54.f, AlphaThin, LineThin);
			break;

		case ELCOTutorialPicto::NotebookRecord:
		{
			TArray<FVector2D> Book = FPicPen::QuadPts(FVector2D(60.f, 38.f), FVector2D(44.f, 30.f), FVector2D(22.f, 34.f));
			Book.Add(FVector2D(22.f, 88.f));
			Book.Append(FPicPen::QuadPts(FVector2D(22.f, 88.f), FVector2D(44.f, 84.f), FVector2D(60.f, 92.f)));
			Book.Append(FPicPen::QuadPts(FVector2D(60.f, 92.f), FVector2D(76.f, 84.f), FVector2D(98.f, 88.f)));
			Book.Add(FVector2D(98.f, 34.f));
			Book.Append(FPicPen::QuadPts(FVector2D(98.f, 34.f), FVector2D(76.f, 30.f), FVector2D(60.f, 38.f)));
			Pen.Lines(Book, 1.f, LineMain);
			Pen.Line(60.f, 38.f, 60.f, 92.f, 1.f, 2.f);
			Pen.Line(30.f, 46.f, 50.f, 46.f, AlphaThin, LineThin);
			Pen.Line(30.f, 54.f, 46.f, 54.f, AlphaThin, LineThin);
			Pen.Line(30.f, 62.f, 50.f, 62.f, AlphaThin, LineThin);
			Pen.Line(30.f, 70.f, 42.f, 70.f, AlphaThin, LineThin);
			const TArray<FVector2D> Photo = { FVector2D(68.f, 44.f), FVector2D(88.f, 44.f), FVector2D(88.f, 61.f), FVector2D(68.f, 61.f) };
			Pen.FillWhite(Photo, AlphaFace);
			TArray<FVector2D> PhotoLine = Photo;
			PhotoLine.Add(Photo[0]);
			Pen.Loop(PhotoLine, 1.f, 1.8f);
			Pen.Line(68.f, 70.f, 88.f, 70.f, AlphaThin, LineThin);
			Pen.Line(68.f, 77.f, 82.f, 77.f, AlphaThin, LineThin);
			const float TabY[3] = { 40.f, 54.f, 68.f };
			for (const float Y : TabY)
			{
				Pen.Lines({ FVector2D(98.f, Y), FVector2D(105.f, Y), FVector2D(105.f, Y + 9.f), FVector2D(98.f, Y + 9.f) }, 1.f, 1.8f);
			}
			break;
		}
		case ELCOTutorialPicto::NotebookCombine:
		{
			// 두 카드 사이 실이 이어지고, 이어지면 전구가 밝아짐
			const float T = Phase(Time, 2.8f);
			const float Link = Smooth((T - 0.3f) / 0.4f);
			Pen.FillWhite(FPicPen::Rotated({ FVector2D(18.f, 52.f), FVector2D(42.f, 52.f), FVector2D(42.f, 70.f), FVector2D(18.f, 70.f) }, 30.f, 66.f, -7.f), AlphaFace);
			Pen.Loop(FPicPen::Rotated(FPicPen::RoundRectPts(14.f, 48.f, 32.f, 38.f, 2.f), 30.f, 66.f, -7.f), 1.f, LineMain);
			Pen.FillWhite(FPicPen::Rotated({ FVector2D(78.f, 52.f), FVector2D(102.f, 52.f), FVector2D(102.f, 70.f), FVector2D(78.f, 70.f) }, 90.f, 66.f, 7.f), AlphaFace);
			Pen.Loop(FPicPen::Rotated(FPicPen::RoundRectPts(74.f, 48.f, 32.f, 38.f, 2.f), 90.f, 66.f, 7.f), 1.f, LineMain);
			if (Link > 0.01f) Pen.Lines(FPicPen::QuadPts(FVector2D(31.f, 50.f), FVector2D(60.f, 70.f), FVector2D(89.f, 50.f), Link, 24), 1.f, 1.8f);
			Pen.DiskWhite(31.f, 50.f, 4.f, 1.f);
			Pen.DiskWhite(89.f, 50.f, 4.f, 1.f);
			const float Bulb = FMath::Lerp(0.4f, 1.f, Link);
			TArray<FVector2D> Glass = FPicPen::ArcPts(60.f, 25.85f, 6.5f, 140.3f, 259.4f);
			Glass.Append({ FVector2D(63.f, 34.5f), FVector2D(57.f, 34.5f) });
			const FVector2D GlassFirst = Glass[0];
			Glass.Add(GlassFirst);
			Pen.Loop(Glass, Bulb, 2.f);
			Pen.Line(57.5f, 38.5f, 62.5f, 38.5f, Bulb, 2.f);
			Pen.Line(60.f, 13.f, 60.f, 17.f, AlphaThin * Link * 2.f, LineThin);
			Pen.Line(47.f, 19.f, 50.f, 22.f, AlphaThin * Link * 2.f, LineThin);
			Pen.Line(73.f, 19.f, 70.f, 22.f, AlphaThin * Link * 2.f, LineThin);
			break;
		}

		// ---------------- 이동 ----------------
		case ELCOTutorialPicto::MoveWalk:
		{
			// 가운데 사람(위에서 본 머리·어깨), 사방 화살표가 바깥으로 살짝 밀려나며 반복
			Pen.DashedCircle(60.f, 60.f, 36.f, 2.3f, 5.7f, AlphaThin, LineThin);
			Pen.FillWhite(FPicPen::ArcPts(60.f, 60.f, 10.f, 0.f, 360.f), AlphaFace);
			Pen.Circle(60.f, 60.f, 10.f, 1.f, LineMain);
			Pen.Arc(60.f, 60.f, 17.f, 200.f, 140.f, 0.6f, LineMain);
			const float Push = Smooth(Phase(Time, 1.4f)) * 6.f;
			for (int32 Dir = 0; Dir < 4; ++Dir)
			{
				const float A = FMath::DegreesToRadians(Dir * 90.f - 90.f);
				const FVector2D D(FMath::Cos(A), FMath::Sin(A));
				const FVector2D S(-D.Y, D.X);
				const FVector2D Tip = FVector2D(60.f, 60.f) + D * (44.f + Push);
				const float Alpha = Dir == 0 ? 1.f : 0.55f;
				Pen.Lines({ Tip - D * 8.f + S * 7.f, Tip, Tip - D * 8.f - S * 7.f }, Alpha, LineMain);
			}
			break;
		}
		case ELCOTutorialPicto::MoveSprint:
		{
			// 앞으로 가는 큰 화살표 + 뒤로 흐르는 속도선, 아래 스태미나가 줄어듦
			const float T = Phase(Time, 1.2f);
			Pen.Lines({ FVector2D(58.f, 34.f), FVector2D(84.f, 56.f), FVector2D(58.f, 78.f) }, 1.f, LineMain + 0.6f);
			Pen.Lines({ FVector2D(42.f, 34.f), FVector2D(68.f, 56.f), FVector2D(42.f, 78.f) }, 0.55f, LineMain);
			for (int32 i = 0; i < 3; ++i)
			{
				const float Y = 44.f + i * 12.f;
				const float Shift = FMath::Fmod(T * 30.f + i * 10.f, 30.f);
				const float X1 = 34.f - Shift;
				Pen.Line(X1, Y, X1 + 14.f, Y, AlphaThin * 2.f * (1.f - Shift / 30.f), LineThin);
			}
			const float Stamina = 1.f - 0.7f * Smooth(Phase(Time, 3.f));
			Pen.Loop(FPicPen::RoundRectPts(30.f, 92.f, 60.f, 7.f, 3.f), 0.6f, LineThin);
			Pen.FillWhite({ FVector2D(31.5f, 93.5f), FVector2D(31.5f + 57.f * Stamina, 93.5f), FVector2D(31.5f + 57.f * Stamina, 97.5f), FVector2D(31.5f, 97.5f) }, 0.75f);
			break;
		}
		case ELCOTutorialPicto::MoveLook:
		{
			// 걷기와 같은 위에서 본 사람, 시야 부채꼴이 좌우로 천천히 훑음 (바깥 호 = 돌릴 수 있는 범위)
			const FVector2D Head(60.f, 74.f);
			const float Gaze = -90.f + FMath::Sin(Time * 2.f * PI / 2.6f) * 24.f;
			constexpr float ConeHalf = 25.f;
			constexpr float ConeR = 46.f;

			TArray<FVector2D> Cone = { Head };
			Cone.Append(FPicPen::ArcPts(Head.X, Head.Y, ConeR, Gaze - ConeHalf, ConeHalf * 2.f));
			Pen.FillWhite(Cone, AlphaFace, &Head);
			for (const float Edge : { Gaze - ConeHalf, Gaze + ConeHalf })
			{
				const FVector2D D(FMath::Cos(FMath::DegreesToRadians(Edge)), FMath::Sin(FMath::DegreesToRadians(Edge)));
				Pen.Lines({ Head + D * 14.f, Head + D * ConeR }, 0.5f, LineThin);
			}
			Pen.Arc(Head.X, Head.Y, ConeR, Gaze - ConeHalf, ConeHalf * 2.f, 1.f, LineMain);

			// 돌릴 수 있는 범위 호 + 양 끝 꺾쇠
			constexpr float RangeR = 53.f;
			constexpr float RangeHalf = 58.f;
			Pen.Arc(Head.X, Head.Y, RangeR, -90.f - RangeHalf, RangeHalf * 2.f, AlphaThin * 2.f, LineThin);
			for (const float Sign : { -1.f, 1.f })
			{
				const float EndDeg = -90.f + Sign * RangeHalf;
				const FVector2D P = Head + FVector2D(FMath::Cos(FMath::DegreesToRadians(EndDeg)), FMath::Sin(FMath::DegreesToRadians(EndDeg))) * RangeR;
				const float TangentDeg = EndDeg + Sign * 90.f;
				const FVector2D T(FMath::Cos(FMath::DegreesToRadians(TangentDeg)), FMath::Sin(FMath::DegreesToRadians(TangentDeg)));
				const FVector2D N(-T.Y, T.X);
				Pen.Lines({ P - T * 5.f + N * 4.5f, P, P - T * 5.f - N * 4.5f }, 0.55f, LineThin);
			}

			// 머리 + 어깨 (어깨도 시선 따라 살짝 돌아감)
			Pen.FillWhite(FPicPen::ArcPts(Head.X, Head.Y, 10.f, 0.f, 360.f), AlphaFace);
			Pen.Circle(Head.X, Head.Y, 10.f, 1.f, LineMain);
			Pen.Arc(Head.X, Head.Y, 17.f, Gaze - 70.f, 140.f, 0.6f, LineMain);
			break;
		}
		case ELCOTutorialPicto::MoveCrouch:
		{
			// 아래로 내려가는 꺾쇠 두 개 (반복) + 바닥선 위 작은 물건
			const float Down = 0.5f - 0.5f * FMath::Cos(Phase(Time, 1.6f) * 2.f * PI);
			const float Y = 26.f + Down * 8.f;
			Pen.Lines({ FVector2D(40.f, Y), FVector2D(60.f, Y + 16.f), FVector2D(80.f, Y) }, 0.55f, LineMain);
			Pen.Lines({ FVector2D(40.f, Y + 16.f), FVector2D(60.f, Y + 32.f), FVector2D(80.f, Y + 16.f) }, 1.f, LineMain + 0.6f);
			Pen.Line(26.f, 92.f, 94.f, 92.f, AlphaThin * 2.f, LineThin);
			Pen.FillWhite(FPicPen::RoundRectPts(53.f, 76.f, 14.f, 16.f, 2.f), AlphaFace);
			Pen.Loop(FPicPen::RoundRectPts(53.f, 76.f, 14.f, 16.f, 2.f), 1.f, LineThin + 0.4f);
			break;
		}
		default:
			break;
		}
	}
}

// =====================================================================
// ULCOTutorialPictogram
// =====================================================================
void ULCOTutorialPictogram::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Time += InDeltaTime;
	if (Time > 1000.f) Time = FMath::Fmod(Time, 100.8f);	// 주기(1.6 / 1.8 / 2.4 / 2.6 / 2.8)가 크게 어긋나지 않게 되감기
}

int32 ULCOTutorialPictogram::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (Picto == ELCOTutorialPicto::None) return MaxLayer;

	FPaintContext Context(AllottedGeometry, MyCullingRect, OutDrawElements, MaxLayer, InWidgetStyle, bParentEnabled);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const float Short = FMath::Min(Size.X, Size.Y);

	FPicPen Pen{ Context, FVector2D::ZeroVector, 1.f };
	if (IsTilePicto(Picto))
	{
		// 원형 칸 배경 (8% 면 + 15% 테두리), 120 단위 그림을 168 단위 원 가운데에
		Pen.DiskWhite(Center.X, Center.Y, Short * 0.5f - 1.f, 0.08f);
		Pen.Circle(Center.X, Center.Y, Short * 0.5f - 1.f, 0.15f, 1.f);
		Pen.Scale = Short / 168.f;
		Pen.Origin = Center - FVector2D(60.f, 60.f) * Pen.Scale;
	}
	else if (Picto == ELCOTutorialPicto::Handset)
	{
		Pen.Scale = FMath::Min(Size.X / 36.f, Size.Y / 24.f);
		Pen.Origin = Center - FVector2D(18.f, 12.f) * Pen.Scale;
	}
	else if (Picto == ELCOTutorialPicto::Next)
	{
		Pen.Scale = Short * 0.7f / 24.f;
		Pen.Origin = Center - FVector2D(12.f, 12.f) * Pen.Scale;
	}
	else if (Picto == ELCOTutorialPicto::HoldRing)
	{
		Pen.Scale = Short / 46.f;
		Pen.Origin = Center - FVector2D(23.f, 23.f) * Pen.Scale;
	}
	// PageDots: 픽셀 단위 그대로

	DrawPicto(Pen, Picto, Time, Progress, PageIndex, PageCount, Size);
	return FMath::Max(MaxLayer, Context.MaxLayer);
}

// =====================================================================
// ULCOPhoneOverlayWidget
// =====================================================================
TSharedRef<SWidget> ULCOPhoneOverlayWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		Background = WidgetTree->ConstructWidget<UBorder>();
		Background->SetBrushColor(FLinearColor::Black);
		WidgetTree->RootWidget = Background;
	}
	return Super::RebuildWidget();
}

void ULCOPhoneOverlayWidget::ConfigureFade()
{
	TakeWidget();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOPhoneOverlayWidget::BeginFadeToBlack(float Duration)
{
	BackdropFadeDuration = Duration;
	BackdropFadeElapsed = 0.f;
	SetFadeOpacity(Duration > 0.f ? 0.f : 1.f);
}

void ULCOPhoneOverlayWidget::ShowSaveSuccess(bool bKeepBlackAfterNotice)
{
	if (!Background || SaveBadge) return;
	bKeepBlackAfterSaveNotice = bKeepBlackAfterNotice;

	SaveBadge = WidgetTree->ConstructWidget<UHorizontalBox>();
	SaveCheck = MakeText(FText::AsCultureInvariant(TEXT("\u2713")), nullptr, 24.f, 1.f);
	SaveCheck->SetColorAndOpacity(FLinearColor(0.92f, 0.80f, 0.58f));
	FontBody = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	SaveLabel = MakeText(ResolveUIText(TEXT("PHONE_SAVE_COMPLETED"),
		NSLOCTEXT("LCOPhoneOverlay", "SaveCompleted", "저장됨")), FontBody.Get(), 20.f, 1.f);
	SaveBadge->AddChildToHorizontalBox(SaveCheck)->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	SaveBadge->AddChildToHorizontalBox(SaveLabel)->SetVerticalAlignment(VAlign_Center);
	SaveCheck->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	SaveBadge->SetRenderOpacity(0.f);
	Background->SetHorizontalAlignment(HAlign_Right);
	Background->SetVerticalAlignment(VAlign_Top);
	Background->SetPadding(FMargin(32.f, 30.f));
	Background->SetContent(SaveBadge);
}

FText ULCOPhoneOverlayWidget::ResolveUIText(const TCHAR* Key, const FText& Fallback) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Localization)
	{
		const FText Text = Localization->GetUIText(FName(Key));
		if (!Text.IsEmpty() && Text.ToString() != Key) return Text;
	}
	return Fallback;
}

FText ULCOPhoneOverlayWidget::ResolveKeyText(FName MappingName, const FKey& DefaultKey) const
{
	return LCOControlHints::GetActionKeyDisplayText(this, MappingName, DefaultKey);
}

UTextBlock* ULCOPhoneOverlayWidget::MakeText(const FText& Text, const UObject* FontObject, float Size, float Alpha)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
	FString Display = Text.ToString();
	// Tutorial CSV rows may contain explicit line breaks without spanning physical rows.
	Block->SetText(Display.ReplaceInline(TEXT("\\n"), TEXT("\n")) > 0 ? FText::FromString(Display) : Text);
	FSlateFontInfo Font = Block->GetFont();
	if (FontObject)
	{
		Font.FontObject = FontObject;
		Font.TypefaceFontName = NAME_None;
	}
	Font.Size = Size;
	Block->SetFont(Font);
	Block->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, Alpha)));
	Block->SetJustification(ETextJustify::Center);
	return Block;
}

UWidget* ULCOPhoneOverlayWidget::MakeKeyCap(const FText& Label)
{
	// 패드 모드: 패드 버튼 글자면 버튼 그림으로 (패드 종류 설정에 맞춤)
	FKey PadKey;
	if (LCOControlHints::UsesGamepad(this) && ULCOGamepadGlyph::FindKeyForLabel(Label, PadKey))
	{
		return ULCOGamepadGlyph::Create(WidgetTree, PadKey, 42.f, FLinearColor(1.f, 1.f, 1.f, 0.95f));
	}

	UBorder* Cap = WidgetTree->ConstructWidget<UBorder>();
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.TintColor = FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.05f));
	Brush.OutlineSettings.CornerRadii = FVector4(2.f, 2.f, 2.f, 2.f);
	Brush.OutlineSettings.Color = FSlateColor(LCOModalStyle::Line);
	Brush.OutlineSettings.Width = 1.f;
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Cap->SetBrush(Brush);
	Cap->SetPadding(FMargin(10.f, 1.f));
	Cap->SetHorizontalAlignment(HAlign_Center);
	Cap->SetVerticalAlignment(VAlign_Center);
	Cap->SetContent(MakeText(Label, FontTitle, 12.f, 1.f));

	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetMinDesiredWidth(34.f);
	Box->SetHeightOverride(32.f);
	Box->SetContent(Cap);
	return Box;
}

UWidget* ULCOPhoneOverlayWidget::MakeDivider()
{
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetHeightOverride(1.f);
	UImage* Line = WidgetTree->ConstructWidget<UImage>();
	Line->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.15f));
	Box->SetContent(Line);
	return Box;
}

UWidget* ULCOPhoneOverlayWidget::MakeStep(int32 Number, ELCOTutorialPicto Picto, const TArray<UWidget*>& KeyRow, const FText& Caption, const FText& Sub)
{
	UVerticalBox* Step = WidgetTree->ConstructWidget<UVerticalBox>();

	// 원형 칸 + 번호
	UOverlay* Tile = WidgetTree->ConstructWidget<UOverlay>();
	USizeBox* TileSize = WidgetTree->ConstructWidget<USizeBox>();
	TileSize->SetWidthOverride(180.f);
	TileSize->SetHeightOverride(180.f);
	ULCOTutorialPictogram* Pictogram = WidgetTree->ConstructWidget<ULCOTutorialPictogram>(ULCOTutorialPictogram::StaticClass());
	Pictogram->SetPicto(Picto);
	TileSize->SetContent(Pictogram);
	Tile->AddChildToOverlay(TileSize);
	if (Picto != ELCOTutorialPicto::SavePhone)
	{
		UTextBlock* NumberText = MakeText(FText::FromString(FString::Printf(TEXT("%02d"), Number)), FontBody, 9.f, 0.55f);
		if (UOverlaySlot* NumSlot = Tile->AddChildToOverlay(NumberText))
		{
			NumSlot->SetHorizontalAlignment(HAlign_Left);
			NumSlot->SetVerticalAlignment(VAlign_Top);
			NumSlot->SetPadding(FMargin(8.f, -4.f, 0.f, 0.f));
		}
	}
	if (UVerticalBoxSlot* TileSlot = Step->AddChildToVerticalBox(Tile))
	{
		TileSlot->SetHorizontalAlignment(HAlign_Center);
	}

	// 키 / 조작 줄
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (UWidget* Part : KeyRow)
	{
		if (!Part) continue;
		if (UHorizontalBoxSlot* PartSlot = Row->AddChildToHorizontalBox(Part))
		{
			PartSlot->SetVerticalAlignment(VAlign_Center);
			PartSlot->SetPadding(FMargin(3.f, 0.f));
		}
	}
	USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>();
	RowSize->SetMinDesiredHeight(34.f);
	RowSize->SetContent(Row);
	if (UVerticalBoxSlot* RowSlot = Step->AddChildToVerticalBox(RowSize))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Center);
		RowSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 6.f));
	}

	UTextBlock* CaptionText = MakeText(Caption, FontTitle, 17.f, 1.f);
	CaptionText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* CapSlot = Step->AddChildToVerticalBox(CaptionText))
	{
		CapSlot->SetHorizontalAlignment(HAlign_Fill);
	}

	if (!Sub.IsEmpty())
	{
		UTextBlock* SubText = MakeText(Sub, FontBody, 15.f, 0.75f);
		SubText->SetAutoWrapText(true);
		if (UVerticalBoxSlot* SubSlot = Step->AddChildToVerticalBox(SubText))
		{
			SubSlot->SetHorizontalAlignment(HAlign_Fill);
			SubSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
		}
	}
	return Step;
}

void ULCOPhoneOverlayWidget::ConfigureTutorial(FName TutorialId, bool bPhoneCall)
{
	TutorialFadeElapsed = 0.f;
	TutorialFadeState = TutorialFadeInSeconds > 0.f ? ETutorialFadeState::FadingIn : ETutorialFadeState::Ready;
	SetRenderOpacity(TutorialFadeInSeconds > 0.f ? 0.f : 1.f);
	TakeWidget();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (!Background) return;

	FontTitle = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"));
	FontBody = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	FontPen = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumPen_Font.NanumPen_Font"));

	Background->SetBrushColor(FLinearColor(0.015f, 0.015f, 0.015f, 0.97f));
	Background->SetHorizontalAlignment(HAlign_Center);
	Background->SetVerticalAlignment(VAlign_Center);

	// ---- 튜토리얼별 내용 ----
	struct FStepDef
	{
		ELCOTutorialPicto Picto;
		TArray<UWidget*> KeyRow;
		FText Caption;
		FText Sub;
	};
	auto Label = [this](const FText& Text) -> UWidget* { return MakeText(Text, FontBody, 14.f, 0.68f); };
	auto Text = [this](const TCHAR* Key, const FText& Fallback) { return ResolveUIText(Key, Fallback); };

	int32 PageIndex = 0;
	FText Title;
	TArray<FStepDef> Steps;
	if (TutorialId == FName(TEXT("Sense")))
	{
		PageIndex = 1;
		const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetOwningPlayerPawn());
		const ULCOSenseComponent* Sense = Player ? Player->GetSenseComponent() : nullptr;
		if (!Sense)
		{
			Sense = GetDefault<ULCOSenseComponent>();
		}

		Title = Text(TEXT("PHONE_TUT_SENSE_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "Sense", "직감"));
		Steps.Add({ ELCOTutorialPicto::SenseHold,
			{ MakeKeyCap(ResolveKeyText(TEXT("Sense"), EKeys::Tab)), Label(FText::Format(Text(TEXT("PHONE_TUT_SENSE_1_KEY"), NSLOCTEXT("LCOPhoneTutorial", "Sense1Key", "{0}초간 누르기")),
				FText::AsNumber(Sense->GetSenseHoldTime()))) },
			Text(TEXT("PHONE_TUT_SENSE_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Sense1Cap", "직감 사용하기")),
			Text(TEXT("PHONE_TUT_SENSE_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Sense1Sub", "스태미나가 충분할 때\n사용할 수 있습니다.")) });
		Steps.Add({ ELCOTutorialPicto::SenseActive,
			{ Label(Text(TEXT("PHONE_TUT_SENSE_2_KEY"), NSLOCTEXT("LCOPhoneTutorial", "Sense2Key", "주변 탐색"))) },
			Text(TEXT("PHONE_TUT_SENSE_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Sense2Cap", "단서와 아이템 찾기")),
			FText::Format(Text(TEXT("PHONE_TUT_SENSE_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Sense2Sub", "가까운 대상부터 표시됩니다.\n{0}초 뒤 서서히 사라집니다.")),
				FText::AsNumber(Sense->GetSenseRevealDuration())) });
		Steps.Add({ ELCOTutorialPicto::SenseCharges,
			{ Label(FText::Format(Text(TEXT("PHONE_TUT_SENSE_3_KEY"), NSLOCTEXT("LCOPhoneTutorial", "Sense3Key", "최대 {0}회")),
				FText::AsNumber(Sense->GetMaxSenseCharges()))) },
			Text(TEXT("PHONE_TUT_SENSE_3_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Sense3Cap", "사용 횟수 회복")),
			FText::Format(Text(TEXT("PHONE_TUT_SENSE_3_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Sense3Sub", "쓸 때마다 스태미나를 소모합니다.\n{0}초마다 1회 회복됩니다.")),
				FText::AsNumber(Sense->GetSenseRechargeInterval())) });
	}
	else if (TutorialId == FName(TEXT("Notebook")))
	{
		PageIndex = 2;
		Title = Text(TEXT("PHONE_TUT_NOTEBOOK_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "Notebook", "수첩 및 추리"));
		const FText Kinds = FText::Format(INVTEXT("{0} · {1} · {2}"),
			Text(TEXT("NOTEBOOK_CLUES"), NSLOCTEXT("LCOPhoneTutorial", "Clues", "단서")),
			Text(TEXT("NOTEBOOK_TESTIMONIES"), NSLOCTEXT("LCOPhoneTutorial", "Testimonies", "증언")),
			Text(TEXT("NOTEBOOK_PHOTOS"), NSLOCTEXT("LCOPhoneTutorial", "Photos", "사진")));
		Steps.Add({ ELCOTutorialPicto::NotebookOpen,
			{ MakeKeyCap(ResolveKeyText(TEXT("Notebook"), EKeys::J)) },
			Text(TEXT("PHONE_TUT_NOTEBOOK_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Notebook1Cap", "수첩 열기")),
			Text(TEXT("PHONE_TUT_NOTEBOOK_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Notebook1Sub", "목표 탭에서 현재 조사 목표를\n확인하세요.")) });
		Steps.Add({ ELCOTutorialPicto::NotebookRecord,
			{ Label(Kinds) },
			Text(TEXT("PHONE_TUT_NOTEBOOK_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Notebook2Cap", "조사 기록 다시 보기")),
			Text(TEXT("PHONE_TUT_NOTEBOOK_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Notebook2Sub", "모은 단서와 증언·사진이\n각 탭에 기록됩니다.")) });
		// 단서 조합은 산책로 조합 연습(Combine 카드)에서 따로 알려줌
	}
	else if (TutorialId == ULCOTutorialSubsystem::CombineTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_COMBINE_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "CombineTitle", "단서 조합"));
		const FText CombineTab = FText::Format(
			Text(TEXT("PHONE_TUT_TAB_FORMAT"), NSLOCTEXT("LCOPhoneTutorial", "TabFormat", "{0} 탭")),
			Text(TEXT("NOTEBOOK_COMBINE"), NSLOCTEXT("LCOPhoneTutorial", "Combine", "조합")));
		Steps.Add({ ELCOTutorialPicto::NotebookRecord,
			{ Label(CombineTab) },
			Text(TEXT("PHONE_TUT_COMBINE_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Combine1Cap", "조합 탭 열기")),
			Text(TEXT("PHONE_TUT_COMBINE_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Combine1Sub", "수첩의 조합 탭을 누르세요.")) });
		Steps.Add({ ELCOTutorialPicto::NotebookCombine,
			{ Label(Text(TEXT("NOTEBOOK_DEDUCTION_COMBINE"), NSLOCTEXT("LCOPhoneTutorial", "CombineButton", "연결하기"))) },
			Text(TEXT("PHONE_TUT_COMBINE_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Combine2Cap", "단서 두 개 연결")),
			Text(TEXT("PHONE_TUT_COMBINE_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Combine2Sub", "사고 경위서와 현장 사진을 골라\n연결하세요.")) });
	}
	else if (TutorialId == ULCOTutorialSubsystem::MoveTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_MOVE_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "MoveTitle", "이동"));
		const bool bPad = LCOControlHints::UsesGamepad(this);
		// 걷기: WASD / 왼쪽 스틱
		TArray<UWidget*> WalkKeys;
		if (bPad)
		{
			WalkKeys.Add(ULCOGamepadGlyph::Create(WidgetTree, EKeys::Gamepad_Left2D, 42.f, FLinearColor(1.f, 1.f, 1.f, 0.95f)));
		}
		else
		{
			for (const TCHAR* Letter : { TEXT("W"), TEXT("A"), TEXT("S"), TEXT("D") })
			{
				WalkKeys.Add(MakeKeyCap(FText::AsCultureInvariant(Letter)));
			}
		}
		Steps.Add({ ELCOTutorialPicto::MoveWalk, WalkKeys,
			Text(TEXT("PHONE_TUT_MOVE_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Move1Cap", "걷기")),
			bPad ? Text(TEXT("PHONE_TUT_MOVE_1_SUB_PAD"), NSLOCTEXT("LCOPhoneTutorial", "Move1SubPad", "왼쪽 스틱을 기울여\n원하는 방향으로 걷습니다."))
				: Text(TEXT("PHONE_TUT_MOVE_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Move1Sub", "원하는 방향으로\n걸어 다닐 수 있습니다.")) });
		// 달리기: Shift 홀드 / 달리기 버튼
		TArray<UWidget*> SprintKeys = { MakeKeyCap(ResolveKeyText(TEXT("Sprint"), EKeys::LeftShift)) };
		SprintKeys.Add(Label(Text(TEXT("PHONE_TUT_HOLD"), NSLOCTEXT("LCOPhoneTutorial", "Hold", "홀드"))));
		Steps.Add({ ELCOTutorialPicto::MoveSprint, SprintKeys,
			Text(TEXT("PHONE_TUT_MOVE_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Move2Cap", "달리기")),
			bPad ? Text(TEXT("PHONE_TUT_MOVE_2_SUB_PAD"), NSLOCTEXT("LCOPhoneTutorial", "Move2SubPad", "걷는 중 왼쪽 스틱을 누르고 있으면\n달립니다. 스태미나를 소모합니다."))
				: Text(TEXT("PHONE_TUT_MOVE_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Move2Sub", "달리는 동안\n스태미나를 소모합니다.")) });
		// 둘러보기: 마우스 / 오른쪽 스틱
		TArray<UWidget*> LookKeys;
		if (bPad)
		{
			LookKeys.Add(ULCOGamepadGlyph::Create(WidgetTree, EKeys::Gamepad_Right2D, 42.f, FLinearColor(1.f, 1.f, 1.f, 0.95f)));
		}
		else
		{
			LookKeys.Add(MakeKeyCap(Text(TEXT("PHONE_TUT_KEY_MOUSE"), NSLOCTEXT("LCOPhoneTutorial", "KeyMouse", "마우스"))));
		}
		Steps.Add({ ELCOTutorialPicto::MoveLook, LookKeys,
			Text(TEXT("PHONE_TUT_MOVE_3_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Move3Cap", "둘러보기")),
			bPad ? Text(TEXT("PHONE_TUT_MOVE_3_SUB_PAD"), NSLOCTEXT("LCOPhoneTutorial", "Move3SubPad", "오른쪽 스틱으로\n시점을 돌립니다."))
				: Text(TEXT("PHONE_TUT_MOVE_3_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Move3Sub", "마우스로\n시점을 돌립니다.")) });
	}
	else if (TutorialId == ULCOTutorialSubsystem::CrouchTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_CROUCH_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "CrouchTitle", "앉기"));
		const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetOwningPlayerPawn());
		TArray<UWidget*> CrouchKeys = { MakeKeyCap(ResolveKeyText(TEXT("Crouch"), EKeys::C)) };
		// 누르고 있는 동안만 앉는 설정이면 "홀드"
		if (Player && !Player->IsToggleCrouch())
		{
			CrouchKeys.Add(Label(Text(TEXT("PHONE_TUT_HOLD"), NSLOCTEXT("LCOPhoneTutorial", "Hold", "홀드"))));
		}
		Steps.Add({ ELCOTutorialPicto::MoveCrouch, CrouchKeys,
			Text(TEXT("PHONE_TUT_CROUCH_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Crouch1Cap", "자세 낮추기")),
			Text(TEXT("PHONE_TUT_CROUCH_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Crouch1Sub", "몸을 낮추면 낮은 곳의 물건을\n집기 쉬워집니다.")) });
	}
	else if (TutorialId == ULCOTutorialSubsystem::PhoneSaveTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_SAVE_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "SaveTitle", "저장하기"));
		Steps.Add({ ELCOTutorialPicto::SavePhone,
			{ MakeKeyCap(ResolveKeyText(TEXT("Interact"), EKeys::F)) },
			Text(TEXT("PHONE_TUT_SAVE_CAP"), NSLOCTEXT("LCOPhoneTutorial", "SaveCap", "전화기로 저장")),
			Text(TEXT("PHONE_TUT_SAVE_SUB"), NSLOCTEXT("LCOPhoneTutorial", "SaveSub",
				"「회사에 전화한다」를 선택하세요.\n이어서 저장 슬롯을 고르세요.")) });
	}
	else if (TutorialId == ULCOTutorialSubsystem::FlashlightTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_FLASHLIGHT_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "Flashlight", "손전등"));
		Steps.Add({ ELCOTutorialPicto::FlashlightBeam,
			{ MakeKeyCap(ResolveKeyText(TEXT("QuickSlot"), EKeys::Q)),
				Label(Text(TEXT("PHONE_TUT_HOLD"), NSLOCTEXT("LCOPhoneTutorial", "Hold", "홀드"))) },
			Text(TEXT("PHONE_TUT_FLASHLIGHT_CAP"), NSLOCTEXT("LCOPhoneTutorial", "FlashlightCap", "손전등 켜기")),
			Text(TEXT("PHONE_TUT_FLASHLIGHT_SUB"), NSLOCTEXT("LCOPhoneTutorial", "FlashlightSub",
				"퀵슬롯에서 손전등을 고르고\n키를 놓아 켜세요.\n같은 조작으로 끌 수 있습니다.")) });
	}
	else if (TutorialId == ULCOTutorialSubsystem::UVLightTutorialId)
	{
		Title = Text(TEXT("PHONE_TUT_UV_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "UV", "자외선 손전등"));
		const ALCOPlayerCharacter* Player = Cast<ALCOPlayerCharacter>(GetOwningPlayerPawn());
		const ULCOQuickSlotComponent* QuickSlot = Player ? Player->GetQuickSlot() : nullptr;
		const bool bHasNormalLight = QuickSlot && QuickSlot->HasFlashlight();
		const FText QuickSlotKey = ResolveKeyText(TEXT("QuickSlot"), EKeys::Q);
		const FText ModeKey = LCOControlHints::UsesGamepad(this)
			? LCOControlHints::GetGamepadActionLabel(this, TEXT("PadLight"))
			: Text(TEXT("PHONE_TUT_UV_MOUSE_WHEEL"), NSLOCTEXT("LCOPhoneTutorial", "UVMouseWheel", "마우스 휠"));
		Steps.Add({ ELCOTutorialPicto::FlashlightBeam,
			{ MakeKeyCap(bHasNormalLight ? ModeKey : QuickSlotKey) },
			Text(TEXT("PHONE_TUT_UV_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "UV1Cap", "자외선 켜기")),
			bHasNormalLight
				? Text(TEXT("PHONE_TUT_UV_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "UV1Sub",
					"퀵슬롯에서 손전등을 켠 뒤\n조명 모드를 UV로 전환하세요."))
				: Text(TEXT("PHONE_TUT_UV_1_SUB_ONLY"), NSLOCTEXT("LCOPhoneTutorial", "UV1SubOnly",
					"퀵슬롯을 길게 눌러 손전등을\n고른 뒤 키를 놓으세요.")) });
		Steps.Add({ ELCOTutorialPicto::UVTrace,
			{ Label(Text(TEXT("PHONE_TUT_UV_2_KEY"), NSLOCTEXT("LCOPhoneTutorial", "UV2Key", "빛 비추기"))) },
			Text(TEXT("PHONE_TUT_UV_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "UV2Cap", "숨은 흔적 찾기")),
			Text(TEXT("PHONE_TUT_UV_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "UV2Sub",
				"의심스러운 곳에 자외선을 비춰\n숨은 글씨나 흔적을 찾아보세요.")) });
	}
	else	// Camera (기본)
	{
		PageIndex = 0;
		Title = Text(TEXT("PHONE_TUT_CAMERA_TITLE"), NSLOCTEXT("LCOPhoneTutorial", "Camera", "카메라"));
		Steps.Add({ ELCOTutorialPicto::CameraWheel,
			{ MakeKeyCap(ResolveKeyText(TEXT("QuickSlot"), EKeys::Q)), Label(Text(TEXT("PHONE_TUT_HOLD"), NSLOCTEXT("LCOPhoneTutorial", "Hold", "홀드"))) },
			Text(TEXT("PHONE_TUT_CAMERA_1_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Camera1Cap", "카메라 장착")),
			Text(TEXT("PHONE_TUT_CAMERA_1_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Camera1Sub", "퀵슬롯에서 카메라를 고르고\n키를 놓아 장착하세요.")) });
		Steps.Add({ ELCOTutorialPicto::CameraAim,
			{ Label(Text(TEXT("PHONE_TUT_CAMERA_2_KEY"), NSLOCTEXT("LCOPhoneTutorial", "Camera2Key", "단서에 조준"))) },
			Text(TEXT("PHONE_TUT_CAMERA_2_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Camera2Cap", "촬영할 단서 찾기")),
			Text(TEXT("PHONE_TUT_CAMERA_2_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Camera2Sub", "프레임이 밝아지면\n촬영할 수 있습니다.")) });
		Steps.Add({ ELCOTutorialPicto::CameraShot,
			{ MakeKeyCap(ResolveKeyText(TEXT("Capture"), EKeys::LeftMouseButton)) },
			Text(TEXT("PHONE_TUT_CAMERA_3_CAP"), NSLOCTEXT("LCOPhoneTutorial", "Camera3Cap", "증거 사진 찍기")),
			Text(TEXT("PHONE_TUT_CAMERA_3_SUB"), NSLOCTEXT("LCOPhoneTutorial", "Camera3Sub", "찍은 증거는 수첩의\n사진 탭에 기록됩니다.")) });
	}
	// 통화 카드는 감각 1장, 카메라·수첩은 단독 팝업이라 페이지 표시 없음
	constexpr int32 PageCount = 1;

	// ---- 카드 ----
	USizeBox* Card = WidgetTree->ConstructWidget<USizeBox>();
	Card->SetWidthOverride(320.f * Steps.Num() + 80.f);
	Background->SetContent(Card);
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Card->SetContent(Content);

	// 헤더: [● 수화기 선배와 통화 중]   제목   [1 / 3]
	UOverlay* Header = WidgetTree->ConstructWidget<UOverlay>();
	{
		UHorizontalBox* Calling = WidgetTree->ConstructWidget<UHorizontalBox>();
		USizeBox* HandsetSize = WidgetTree->ConstructWidget<USizeBox>();
		HandsetSize->SetWidthOverride(40.f);
		HandsetSize->SetHeightOverride(26.f);
		ULCOTutorialPictogram* Handset = WidgetTree->ConstructWidget<ULCOTutorialPictogram>(ULCOTutorialPictogram::StaticClass());
		Handset->SetPicto(ELCOTutorialPicto::Handset);
		HandsetSize->SetContent(Handset);
		if (UHorizontalBoxSlot* S = Calling->AddChildToHorizontalBox(HandsetSize)) S->SetVerticalAlignment(VAlign_Center);
		UTextBlock* CallingText = MakeText(Text(TEXT("PHONE_TUT_CALLING"), NSLOCTEXT("LCOPhoneTutorial", "Calling", "선배와 통화 중")), FontPen, 18.f, 0.55f);
		if (UHorizontalBoxSlot* S = Calling->AddChildToHorizontalBox(CallingText))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));
		}
		if (UOverlaySlot* S = Header->AddChildToOverlay(Calling))
		{
			S->SetHorizontalAlignment(HAlign_Left);
			S->SetVerticalAlignment(VAlign_Center);
		}
		// 단독 팝업(카메라·수첩)은 통화 중이 아니므로 "선배와 통화 중" 숨김
		if (!bPhoneCall) Calling->SetVisibility(ESlateVisibility::Collapsed);

		if (UOverlaySlot* S = Header->AddChildToOverlay(MakeText(Title, FontTitle, 28.f, 1.f)))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Center);
		}

		if (PageCount > 1)
		{
			UTextBlock* Page = MakeText(FText::FromString(FString::Printf(TEXT("%d  /  %d"), PageIndex + 1, PageCount)), FontBody, 10.f, 0.55f);
			if (UOverlaySlot* S = Header->AddChildToOverlay(Page))
			{
				S->SetHorizontalAlignment(HAlign_Right);
				S->SetVerticalAlignment(VAlign_Center);
			}
		}
	}
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Header)) S->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
	Content->AddChildToVerticalBox(MakeDivider());

	// 스텝 3칸 (사이에 화살표)
	UHorizontalBox* StepRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		if (i > 0)
		{
			USizeBox* ArrowSize = WidgetTree->ConstructWidget<USizeBox>();
			ArrowSize->SetWidthOverride(32.f);
			ArrowSize->SetHeightOverride(180.f);
			ULCOTutorialPictogram* Arrow = WidgetTree->ConstructWidget<ULCOTutorialPictogram>(ULCOTutorialPictogram::StaticClass());
			Arrow->SetPicto(ELCOTutorialPicto::Next);
			ArrowSize->SetContent(Arrow);
			if (UHorizontalBoxSlot* S = StepRow->AddChildToHorizontalBox(ArrowSize)) S->SetVerticalAlignment(VAlign_Top);
		}
		const FStepDef& Def = Steps[i];
		UWidget* StepWidget = MakeStep(i + 1, Def.Picto, Def.KeyRow, Def.Caption, Def.Sub);
		if (UHorizontalBoxSlot* S = StepRow->AddChildToHorizontalBox(StepWidget))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Top);
			S->SetPadding(FMargin(6.f, 0.f));
		}
	}
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(StepRow)) S->SetPadding(FMargin(8.f, 32.f, 8.f, 28.f));
	Content->AddChildToVerticalBox(MakeDivider());

	// 푸터: 페이지 점 ........ (F 게이지) 길게 눌러 닫기
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	{
		USizeBox* DotsSize = WidgetTree->ConstructWidget<USizeBox>();
		DotsSize->SetWidthOverride(60.f);
		DotsSize->SetHeightOverride(10.f);
		ULCOTutorialPictogram* Dots = WidgetTree->ConstructWidget<ULCOTutorialPictogram>(ULCOTutorialPictogram::StaticClass());
		Dots->SetPicto(ELCOTutorialPicto::PageDots);
		Dots->SetPageInfo(PageIndex, PageCount);
		DotsSize->SetContent(Dots);
		if (PageCount <= 1) DotsSize->SetVisibility(ESlateVisibility::Hidden);
		if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(DotsSize)) S->SetVerticalAlignment(VAlign_Center);

		USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>();
		if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(Spacer)) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		UOverlay* HoldKey = WidgetTree->ConstructWidget<UOverlay>();
		USizeBox* HoldSize = WidgetTree->ConstructWidget<USizeBox>();
		HoldSize->SetWidthOverride(46.f);
		HoldSize->SetHeightOverride(46.f);
		HoldRing = WidgetTree->ConstructWidget<ULCOTutorialPictogram>(ULCOTutorialPictogram::StaticClass());
		HoldRing->SetPicto(ELCOTutorialPicto::HoldRing);
		HoldSize->SetContent(HoldRing);
		HoldKey->AddChildToOverlay(HoldSize);
		if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(HoldKey)) S->SetVerticalAlignment(VAlign_Center);
		if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(MakeKeyCap(LCOControlHints::GetInteractHoldKeyDisplayText(this))))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
		}

		UTextBlock* HoldText = MakeText(Text(TEXT("PHONE_TUT_HOLD_CLOSE"), NSLOCTEXT("LCOPhoneTutorial", "HoldClose", "길게 눌러 닫기")), FontPen, 19.f, 0.8f);
		if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(HoldText))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));
		}
	}
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Footer)) S->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
}

void ULCOPhoneOverlayWidget::SetHoldProgress(float Progress)
{
	if (HoldRing) HoldRing->SetProgress(Progress);
}

// =====================================================================
// 단독 팝업 (카메라·수첩 튜토리얼): 카드가 직접 F 홀드를 받아 닫힘
// =====================================================================
void ULCOPhoneOverlayWidget::BeginStandaloneHold(float InHoldSeconds, bool bWaitRelease, FSimpleDelegate InOnHoldComplete, bool bFinishOnRelease)
{
	bStandalone = true;
	bStandaloneWaitRelease = bWaitRelease;
	bStandaloneFinishOnRelease = bFinishOnRelease;
	bStandaloneHolding = false;
	bStandaloneDone = false;
	StandaloneHoldSeconds = FMath::Max(0.01f, InHoldSeconds);
	StandaloneHeldSeconds = 0.f;
	OnStandaloneHoldComplete = MoveTemp(InOnHoldComplete);
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);	// 키보드 포커스를 받으려면 Visible
	SetHoldProgress(0.f);
}

void ULCOPhoneOverlayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (BackdropFadeDuration > 0.f)
	{
		BackdropFadeElapsed += InDeltaTime;
		SetFadeOpacity(Smooth(BackdropFadeElapsed / BackdropFadeDuration));
		if (BackdropFadeElapsed >= BackdropFadeDuration) BackdropFadeDuration = 0.f;
	}
	if (SaveBadge)
	{
		SaveSuccessElapsed += InDeltaTime;
		const float Intro = Smooth(SaveSuccessElapsed / 0.22f);
		SaveBadge->SetRenderOpacity(Intro);
		SaveLabel->SetRenderOpacity(Smooth((SaveSuccessElapsed - 0.08f) / 0.18f));
		const float CheckScale = FMath::Lerp(0.65f, 1.f, Intro) + 0.14f * FMath::Sin(PI * Intro);
		SaveCheck->SetRenderScale(FVector2D(CheckScale, CheckScale));
		constexpr float ReturnFadeSeconds = 0.45f;
		const float Fade = Smooth((SaveSuccessDuration - SaveSuccessElapsed) / ReturnFadeSeconds);
		if (bKeepBlackAfterSaveNotice) SaveBadge->SetRenderOpacity(Intro * Fade);
		else SetFadeOpacity(Fade);
		return;
	}
	const bool bWasReady = IsTutorialInputReady();
	UpdateTutorialFade(InDeltaTime);
	// Do not count a fade-completion frame toward a hold.
	if (!bWasReady || !IsTutorialInputReady()) return;
	if (!bStandalone || bStandaloneDone || !bStandaloneHolding) return;

	// 일시정지 중에도 실제 시간 기준으로 진행 (위젯 틱은 일시정지와 무관)
	StandaloneHeldSeconds += InDeltaTime;
	SetHoldProgress(StandaloneHeldSeconds / StandaloneHoldSeconds);
	if (StandaloneHeldSeconds >= StandaloneHoldSeconds)
	{
		bStandaloneDone = true;
		bStandaloneHolding = false;
		if (!bStandaloneFinishOnRelease) OnStandaloneHoldComplete.ExecuteIfBound();
	}
}

FReply ULCOPhoneOverlayWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!bStandalone) return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (!IsTutorialInputReady())
	{
		if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()) && TutorialFadeState == ETutorialFadeState::FadingIn)
			bStandaloneWaitRelease = true;
		return FReply::Handled();
	}
	if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()) && !bStandaloneWaitRelease && !bStandaloneDone && !InKeyEvent.IsRepeat())
	{
		bStandaloneHolding = true;
		StandaloneHeldSeconds = 0.f;
	}
	return FReply::Handled();	// 카드가 떠 있는 동안 다른 키 입력은 막음
}

FReply ULCOPhoneOverlayWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!bStandalone) return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
	if (TutorialFadeState == ETutorialFadeState::FadingOut || TutorialFadeState == ETutorialFadeState::Finished)
		return FReply::Handled();
	if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()))
	{
		bStandaloneWaitRelease = false;
		bStandaloneHolding = false;
		StandaloneHeldSeconds = 0.f;
		if (!bStandaloneDone) SetHoldProgress(0.f);
		else if (bStandaloneFinishOnRelease)
		{
			bStandaloneFinishOnRelease = false;
			OnStandaloneHoldComplete.ExecuteIfBound();
		}
	}
	return FReply::Handled();
}

FReply ULCOPhoneOverlayWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bStandalone) return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	// 클릭으로 포커스가 빠지지 않도록 다시 잡음
	return FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

void ULCOPhoneOverlayWidget::SetFadeOpacity(float Opacity)
{
	SetRenderOpacity(Opacity);
}

void ULCOPhoneOverlayWidget::BeginTutorialFadeOut()
{
	if (TutorialFadeState == ETutorialFadeState::Inactive || TutorialFadeState == ETutorialFadeState::FadingOut
		|| TutorialFadeState == ETutorialFadeState::Finished) return;
	TutorialFadeOutStartOpacity = GetRenderOpacity();
	TutorialFadeElapsed = 0.f;
	bStandaloneHolding = false;
	bStandaloneDone = true;
	TutorialFadeState = ETutorialFadeState::FadingOut;
	if (TutorialFadeOutSeconds <= 0.f)
	{
		SetRenderOpacity(0.f);
		TutorialFadeState = ETutorialFadeState::Finished;
	}
}

void ULCOPhoneOverlayWidget::UpdateTutorialFade(float DeltaTime)
{
	if (TutorialFadeState != ETutorialFadeState::FadingIn && TutorialFadeState != ETutorialFadeState::FadingOut) return;
	// Widget delta is real time and continues while gameplay is paused.
	TutorialFadeElapsed += FMath::Max(0.f, DeltaTime);
	const bool bFadingIn = TutorialFadeState == ETutorialFadeState::FadingIn;
	const float Duration = bFadingIn ? TutorialFadeInSeconds : TutorialFadeOutSeconds;
	const float Alpha = Duration > 0.f ? FMath::Clamp(TutorialFadeElapsed / Duration, 0.f, 1.f) : 1.f;
	if (bFadingIn)
	{
		SetRenderOpacity(FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f));
		if (Alpha >= 1.f) TutorialFadeState = ETutorialFadeState::Ready;
	}
	else
	{
		SetRenderOpacity(FMath::InterpEaseInOut(TutorialFadeOutStartOpacity, 0.f, Alpha, 2.f));
		if (Alpha >= 1.f) TutorialFadeState = ETutorialFadeState::Finished;
	}
}
