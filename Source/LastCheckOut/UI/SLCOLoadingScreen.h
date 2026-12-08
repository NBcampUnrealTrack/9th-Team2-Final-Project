#pragma once

#include "CoreMinimal.h"
#include "CoreGlobals.h"
#include "Misc/ScopeLock.h"
#include "HAL/CriticalSection.h"
#include "UI/LCOLoadingTipRotation.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "Fonts/SlateFontInfo.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// Shared by the movie screen, the travel guard and the UMG overlay.
// "수첩 메모" 느낌: 어두운 배경 + 비네트 / 옅은 먼지 점, 가운데 TIP + 명조체 팁, 왼쪽 아래 제목, 오른쪽 아래 LOADING + 점 3개.
// 이미지 에셋 없이 그림. 글꼴만 프로젝트 폰트를 쓰고, 못 불러오면 엔진 기본 글꼴로 대체.
namespace LCOLoadingScreenStyle
{
	// 1080p 기준으로 배치하고 화면 높이에 맞춰 키움 (MoviePlayer / 뷰포트 직접 부착 모두 DPI 배율이 없으므로)
	static constexpr float ReferenceHeight = 1080.0f;

	inline FSlateFontInfo MakeFont(const TCHAR* ObjectPath, int32 Size, const TCHAR* FallbackTypeface)
	{
		UObject* FontObject = FindObject<UObject>(nullptr, ObjectPath);
		if (!FontObject && IsInGameThread())
		{
			FontObject = LoadObject<UObject>(nullptr, ObjectPath);
		}
		if (FontObject)
		{
			// 맵 이동 중 GC로 글꼴이 사라지지 않게 고정 (로딩 화면은 여러 번 뜨므로 한 번 고정하면 계속 사용)
			if (!FontObject->IsRooted())
			{
				FontObject->AddToRoot();
			}
			return FSlateFontInfo(FontObject, Size);
		}
		return FCoreStyle::GetDefaultFontStyle(FName(FallbackTypeface), Size);
	}

	inline const TCHAR* MyeongjoFontPath() { return TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"); }
	inline const TCHAR* MyeongjoBoldFontPath() { return TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"); }
}

// Shared only by the guard, MoviePlayer and overlay of ONE loading session.
// Rendering may read the fade timestamp on MoviePlayer's thread.
struct FLCOLoadingScreenState
{
	TAtomic<double> FadeOutStartTime { -1.0 };
	// Texts are prepared/refreshed on the game thread. MoviePlayer never accesses UObjects.
	mutable FCriticalSection TipMutex;
	TArray<FText> TipTexts;
	int32 TipStartIndex = 0;
	double TipRotateSeconds = 7.0;
};
using FLCOLoadingScreenStatePtr = TSharedPtr<FLCOLoadingScreenState, ESPMode::ThreadSafe>;

class SLCOLoadingScreen final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLCOLoadingScreen) {}
		SLATE_ARGUMENT(FText, TipText)
		SLATE_ARGUMENT(double, StartTime)
		SLATE_ARGUMENT(FLCOLoadingScreenStatePtr, ScreenState)
	SLATE_END_ARGS()

	// Only the pre-travel viewport guard opts in; MoviePlayer instances never touch these counters.
	bool bTrackPresentedFrames = false;
	mutable uint64 LastOpaquePaintFrame = MAX_uint64;
	mutable int32 OpaquePaintFrames = 0;

	void Construct(const FArguments& InArgs)
	{
		using namespace LCOLoadingScreenStyle;

		TipText = InArgs._TipText;
		StartTime = InArgs._StartTime;
		ScreenState = InArgs._ScreenState.IsValid() ? InArgs._ScreenState : MakeShared<FLCOLoadingScreenState, ESPMode::ThreadSafe>();
		// 화면이 바뀔 때(MoviePlayer → 이동 가드 → 오버레이) 첫 프레임 크기가 튀지 않게 마지막 배율로 시작
		ContentScale = SharedContentScale();

		FSlateFontInfo TipFont = MakeFont(MyeongjoFontPath(), 25, TEXT("Regular"));
		FSlateFontInfo TipLabelFont = MakeFont(MyeongjoBoldFontPath(), 13, TEXT("Bold"));
		TipLabelFont.LetterSpacing = 600;
		FSlateFontInfo TitleFont = MakeFont(MyeongjoBoldFontPath(), 20, TEXT("Bold"));
		TitleFont.LetterSpacing = 450;
		FSlateFontInfo SubTitleFont = MakeFont(MyeongjoFontPath(), 12, TEXT("Regular"));
		SubTitleFont.LetterSpacing = 300;
		FSlateFontInfo LabelFont = MakeFont(MyeongjoFontPath(), 15, TEXT("Regular"));
		LabelFont.LetterSpacing = 320;
		FSlateFontInfo DotFont = MakeFont(MyeongjoFontPath(), 18, TEXT("Bold"));

		ChildSlot
		[
			SAssignNew(ContentRoot, SDPIScaler)
			.DPIScale(TAttribute<float>::CreateSP(this, &SLCOLoadingScreen::GetContentScale))
			[
				SNew(SOverlay)

				// 가운데: TIP 라벨 + 짧은 선 + 팁 (대화창과 같은 명조체)
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Padding(FMargin(32.0f, 60.0f, 32.0f, 0.0f))
				[
					SAssignNew(TipBox, SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.0f, 0.0f, 0.0f, 12.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("TIP")))
						.Font(TipLabelFont)
						.ColorAndOpacity(FSlateColor(AccentColor))
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.0f, 0.0f, 0.0f, 26.0f))
					[
						SNew(SBox)
						.WidthOverride(40.0f)
						.HeightOverride(1.0f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(AccentColor)
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(SBox)
						.MaxDesiredWidth(980.0f)
						[
							SNew(SScaleBox)
							.Stretch(EStretch::ScaleToFitX)
							.StretchDirection(EStretchDirection::DownOnly)
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Top)
							[
								SNew(STextBlock)
								.Text(this, &SLCOLoadingScreen::GetTipText)
								.Font(TipFont)
								.ColorAndOpacity(FSlateColor(PaperColor))
								.Justification(ETextJustify::Center)
								.LineHeightPercentage(1.35f)
								.AutoWrapText(false)
								.ShadowOffset(FVector2D(1.0f, 1.5f))
								.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f))
							]
						]
					]
				]

				// 왼쪽 아래: 게임 제목 + 부제
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(64.0f, 0.0f, 0.0f, 46.0f))
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("HOTEL HOSTIA")))
						.Font(TitleFont)
						.ColorAndOpacity(FSlateColor(TitleColor))
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(FMargin(2.0f, 8.0f, 0.0f, 0.0f))
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(0.0f, 0.0f, 12.0f, 0.0f))
						[
							SNew(SBox)
							.WidthOverride(28.0f)
							.HeightOverride(1.0f)
							[
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
								.BorderBackgroundColor(AccentColor)
							]
						]

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("CASE FILE  1993")))
							.Font(SubTitleFont)
							.ColorAndOpacity(FSlateColor(LabelColor))
						]
					]
				]

				// 오른쪽 아래: LOADING + 점 3개 (차례로 밝아짐)
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(0.0f, 0.0f, 64.0f, 50.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(FMargin(0.0f, 0.0f, 10.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("LOADING")))
						.Font(LabelFont)
						.ColorAndOpacity(FSlateColor(LabelColor))
					]

					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SAssignNew(Dots[0], STextBlock).Text(FText::FromString(TEXT("."))).Font(DotFont).ColorAndOpacity(FSlateColor(LabelColor)) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.0f, 0.0f, 0.0f, 0.0f))
					[ SAssignNew(Dots[1], STextBlock).Text(FText::FromString(TEXT("."))).Font(DotFont).ColorAndOpacity(FSlateColor(LabelColor)) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.0f, 0.0f, 0.0f, 0.0f))
					[ SAssignNew(Dots[2], STextBlock).Text(FText::FromString(TEXT("."))).Font(DotFont).ColorAndOpacity(FSlateColor(LabelColor)) ]
				]
			]
		];

		UpdateAnimation();
	}

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

		const float Height = AllottedGeometry.GetLocalSize().Y;
		if (Height > 1.0f)
		{
			ContentScale = FMath::Clamp(Height / LCOLoadingScreenStyle::ReferenceHeight, 0.5f, 4.0f);
			SharedContentScale() = ContentScale;
		}

		UpdateAnimation();

		// 종료 페이드 중 배경 투명도가 매 프레임 반영되도록
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		const FVector2D Size = AllottedGeometry.GetLocalSize();

		// 바탕 (가운데가 아주 살짝 밝은 짙은 갈색빛 검정)
		const float BackAlpha = GetBackgroundAlpha() * InWidgetStyle.GetColorAndOpacityTint().A;
		if (BackAlpha <= 0.0f)
		{
			if (bTrackPresentedFrames)
			{
				OpaquePaintFrames = 0;
				LastOpaquePaintFrame = MAX_uint64;
			}
			return LayerId;
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), White,
			ESlateDrawEffect::None, BackgroundColor.CopyWithNewOpacity(BackAlpha));

		// 비네트: 2px 띠를 아주 옅게 여러 번 겹쳐 가장자리로 갈수록 부드럽게 어두워짐 (텍스처 없이)
		const float BandX = Size.X * 0.24f;
		const float BandY = Size.Y * 0.32f;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(FMath::Max(BandX, BandY) / 2.0f), 8, 400);
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			const float T = static_cast<float>(Index) / Steps;
			// 겹칠수록 진해지므로 바깥쪽 띠일수록 큰 값 (가장자리에서 약 VignetteStrength)
			const float Alpha = VignetteStrength * 2.2f / Steps * FMath::Square(1.0f - T);
			const FLinearColor Shade(0.0f, 0.0f, 0.0f, Alpha * BackAlpha);
			const float Oy = BandY * T;
			const float Ox = BandX * T;
			const float H = BandY / Steps + 0.5f;
			const float W = BandX / Steps + 0.5f;

			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, H), FSlateLayoutTransform(FVector2f(0.0f, Oy))), White, ESlateDrawEffect::None, Shade);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, H), FSlateLayoutTransform(FVector2f(0.0f, Size.Y - Oy - H))), White, ESlateDrawEffect::None, Shade);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(W, Size.Y), FSlateLayoutTransform(FVector2f(Ox, 0.0f))), White, ESlateDrawEffect::None, Shade);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(W, Size.Y), FSlateLayoutTransform(FVector2f(Size.X - Ox - W, 0.0f))), White, ESlateDrawEffect::None, Shade);
		}

		// 먼지 같은 옅은 점 (고정 위치: 깜빡이면 화면이 튀어 보여서 움직이지 않게)
		FRandomStream Grain(7319);
		const float Scale = FMath::Max(ContentScale, 0.5f);
		for (int32 Index = 0; Index < GrainCount; ++Index)
		{
			const float Px = Grain.FRand() * Size.X;
			const float Py = Grain.FRand() * Size.Y;
			const float Dot = (1.0f + Grain.FRand() * 1.2f) * Scale;
			const float A = (0.015f + Grain.FRand() * 0.035f) * BackAlpha;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Dot, Dot), FSlateLayoutTransform(FVector2f(Px, Py))), White, ESlateDrawEffect::None,
				FLinearColor(0.95f, 0.88f, 0.75f, A));
		}

		const int32 Result = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
		if (bTrackPresentedFrames)
		{
			const float ParentAlpha = InWidgetStyle.GetColorAndOpacityTint().A;
			const float ContentAlpha = ContentRoot.IsValid() ? ParentAlpha * ContentRoot->GetRenderOpacity() : 0.f;
			const float LogoAlpha = ContentAlpha * TitleColor.A;
			const float TipAlpha = TipBox.IsValid() ? ContentAlpha * TipBox->GetRenderOpacity() * PaperColor.A : 0.f;
			const bool bOpaque = BackAlpha >= 1.f - KINDA_SMALL_NUMBER && LogoAlpha >= 1.f - KINDA_SMALL_NUMBER
				&& TipAlpha >= 1.f - KINDA_SMALL_NUMBER && Size.X > 0.f && Size.Y > 0.f
				&& ContentRoot.IsValid() && TipBox.IsValid()
				&& ContentRoot->GetVisibility().IsVisible() && TipBox->GetVisibility().IsVisible();
			if (bOpaque && LastOpaquePaintFrame != GFrameCounter)
			{
				LastOpaquePaintFrame = GFrameCounter;
				++OpaquePaintFrames;
			}
			else if (!bOpaque)
			{
				OpaquePaintFrames = 0;
				LastOpaquePaintFrame = MAX_uint64;
			}
		}
		return Result;
	}

public:
	// Content fades first, then the background. Only the session owns the timestamp.
	static constexpr double ContentFadeSeconds = 0.5;
	static constexpr double BackgroundFadeDelay = 0.35;
	static constexpr double BackgroundFadeSeconds = 1.05;
	static constexpr double TotalFadeSeconds = BackgroundFadeDelay + BackgroundFadeSeconds;

private:
	float GetContentScale() const { return ContentScale; }

	FText GetTipText() const
	{
		FScopeLock Lock(&ScreenState->TipMutex);
		int32 Index;
		float Opacity;
		LCOLoadingTips::Evaluate(FPlatformTime::Seconds() - StartTime, ScreenState->TipRotateSeconds,
			ScreenState->TipTexts.Num(), ScreenState->TipStartIndex, Index, Opacity);
		return ScreenState->TipTexts.IsValidIndex(Index) ? ScreenState->TipTexts[Index] : TipText;
	}

	static float FadeAlpha(double Elapsed, double Delay, double Duration)
	{
		const float T = static_cast<float>(FMath::Clamp((Elapsed - Delay) / FMath::Max(Duration, 0.001), 0.0, 1.0));
		return 1.0f - FMath::SmoothStep(0.0f, 1.0f, T);
	}

	float GetBackgroundAlpha() const
	{
		const double Start = ScreenState->FadeOutStartTime.Load();
		return Start < 0.0 ? 1.0f : FadeAlpha(FPlatformTime::Seconds() - Start, BackgroundFadeDelay, BackgroundFadeSeconds);
	}

	// 로딩 화면 인스턴스끼리 공유하는 마지막 배율 (게임 스레드 / 로딩 스레드에서 float 하나만 읽고 씀)
	static float& SharedContentScale()
	{
		static float Value = 1.0f;
		return Value;
	}

	void UpdateAnimation()
	{
		// 세 화면(MoviePlayer / 이동 가드 / 오버레이)이 같은 시작 시각을 쓰므로 바뀌어도 이어짐
		const double Elapsed = FMath::Max(0.0, FPlatformTime::Seconds() - StartTime);

		if (ContentRoot.IsValid())
		{
			const double FadeStart = ScreenState->FadeOutStartTime.Load();
			ContentRoot->SetRenderOpacity(FadeStart < 0.0 ? 1.0f : FadeAlpha(FPlatformTime::Seconds() - FadeStart, 0.0, ContentFadeSeconds));
		}

		if (TipBox.IsValid())
		{
			const float FadeIn = FMath::SmoothStep(0.0f, 1.0f, static_cast<float>(FMath::Clamp((Elapsed - 0.15) / 0.9, 0.0, 1.0)));
			int32 Index;
			float RotateOpacity;
			{
				FScopeLock Lock(&ScreenState->TipMutex);
				LCOLoadingTips::Evaluate(Elapsed, ScreenState->TipRotateSeconds, ScreenState->TipTexts.Num(),
					ScreenState->TipStartIndex, Index, RotateOpacity);
			}
			TipBox->SetRenderOpacity(FadeIn * RotateOpacity);
		}

		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (!Dots[Index].IsValid())
			{
				continue;
			}
			// 점이 하나씩 차례로 밝아졌다 어두워짐
			const double Phase = FMath::Fmod(Elapsed / DotCycleSeconds - Index * 0.18, 1.0);
			const float Wave = 0.5f - 0.5f * FMath::Cos(static_cast<float>(FMath::Clamp(Phase / 0.5, 0.0, 1.0)) * UE_TWO_PI);
			Dots[Index]->SetRenderOpacity(FMath::Lerp(0.25f, 1.0f, Wave));
		}
	}

	static constexpr double DotCycleSeconds = 1.4;
	static constexpr float VignetteStrength = 0.6f;
	static constexpr int32 GrainCount = 180;
	inline static const FLinearColor BackgroundColor = FLinearColor(0.016f, 0.013f, 0.011f, 1.0f);
	inline static const FLinearColor PaperColor = FLinearColor(0.86f, 0.80f, 0.68f, 1.0f);
	inline static const FLinearColor AccentColor = FLinearColor(0.62f, 0.48f, 0.30f, 0.8f);
	inline static const FLinearColor LabelColor = FLinearColor(0.55f, 0.51f, 0.46f, 1.0f);
	inline static const FLinearColor TitleColor = FLinearColor(0.78f, 0.72f, 0.62f, 1.0f);

	FLCOLoadingScreenStatePtr ScreenState;
	FText TipText;
	TSharedPtr<SVerticalBox> TipBox;
	TSharedPtr<SDPIScaler> ContentRoot;
	TSharedPtr<STextBlock> Dots[3];
	double StartTime = 0.0;
	float ContentScale = 1.0f;
};
