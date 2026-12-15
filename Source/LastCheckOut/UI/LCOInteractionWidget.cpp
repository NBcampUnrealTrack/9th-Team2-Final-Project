#include "UI/LCOInteractionWidget.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOGamepadGlyph.h"
#include "Blueprint/WidgetTree.h"

void ULCOInteractionWidget::ShowInteraction(const FText& Prompt)
{
	if (UBorder* Keycap = Cast<UBorder>(GetWidgetFromName(TEXT("Border_KeyCap"))))
	{
		if (!KeyCapText) KeyCapText = Cast<UTextBlock>(Keycap->GetContent());
		if (!bKeyCapBrushSaved)
		{
			KeyCapBrushColor = Keycap->GetBrushColor();
			bKeyCapBrushSaved = true;
		}

		// 패드 모드: 키 상자 대신 패드 버튼 그림 (패드 종류 설정에 맞춤)
		const FKey PadKey = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("Interact"));
		if (LCOControlHints::UsesGamepad(this) && ULCOGamepadGlyph::HasGlyph(PadKey) && WidgetTree)
		{
			if (!KeyCapGlyphBox)
			{
				ULCOGamepadGlyph* Glyph = nullptr;
				KeyCapGlyphBox = ULCOGamepadGlyph::Create(WidgetTree, PadKey, 36.f, FLinearColor::White, &Glyph);
				KeyCapGlyph = Glyph;
			}
			if (KeyCapGlyph) KeyCapGlyph->SetKey(PadKey);
			if (Keycap->GetContent() != KeyCapGlyphBox) Keycap->SetContent(KeyCapGlyphBox);
			Keycap->SetBrushColor(FLinearColor::Transparent);
		}
		else
		{
			if (KeyCapText && Keycap->GetContent() != KeyCapText) Keycap->SetContent(KeyCapText);
			Keycap->SetBrushColor(KeyCapBrushColor);
			if (KeyCapText) KeyCapText->SetText(LCOControlHints::GetActionKeyDisplayText(this, TEXT("Interact"), EKeys::F));
		}
	}
	if (PromptTextBlock)
	{
		PromptTextBlock->SetText(Prompt);
	}

	// 숨어 있다가 새로 뜰 때만 처음부터 페이드 (보이는 중 문구만 바뀌면 그대로)
	if (GetVisibility() == ESlateVisibility::Collapsed || GetVisibility() == ESlateVisibility::Hidden)
	{
		FadeAlpha = FadeTime > 0.f ? 0.f : 1.f;
	}
	bWantShown = true;
	ApplyFadePose();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOInteractionWidget::HideInteraction()
{
	bWantShown = false;

	// 이미 숨어 있거나 페이드 없이 바로 숨길 때
	if (FadeTime <= 0.f || FadeAlpha <= 0.f || GetVisibility() == ESlateVisibility::Collapsed)
	{
		FadeAlpha = 0.f;
		SetVisibility(ESlateVisibility::Collapsed);
	}
	// 그 외에는 NativeTick에서 서서히 사라진 뒤 접음
}

void ULCOInteractionWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const float Target = bWantShown ? 1.f : 0.f;
	if (FMath::IsNearlyEqual(FadeAlpha, Target))
	{
		return;
	}

	const float Speed = FadeTime > 0.f ? 1.f / FadeTime : 1000.f;
	FadeAlpha = FMath::FInterpConstantTo(FadeAlpha, Target, InDeltaTime, Speed);
	ApplyFadePose();

	if (!bWantShown && FadeAlpha <= 0.f)
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULCOInteractionWidget::ApplyFadePose()
{
	const float Eased = FMath::SmoothStep(0.f, 1.f, FadeAlpha);
	SetRenderOpacity(Eased);
	SetRenderTranslation(FVector2D(0.f, (1.f - Eased) * SlideDistance));
}
