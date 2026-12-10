#include "UI/LCODialogueChoiceWidget.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void ULCODialogueChoiceWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Choice)
	{
		Button_Choice->OnClicked.RemoveDynamic(this, &ThisClass::HandleChoiceClicked);
		Button_Choice->OnClicked.AddDynamic(this, &ThisClass::HandleChoiceClicked);
		Button_Choice->OnHovered.RemoveDynamic(this, &ThisClass::HandleChoiceHovered);
		Button_Choice->OnHovered.AddDynamic(this, &ThisClass::HandleChoiceHovered);

		BaseButtonStyle = Button_Choice->GetStyle();
	}
	if (Text_Choice)
	{
		BaseTextColor = Text_Choice->GetColorAndOpacity();
	}
	bBaseLookCaptured = true;

	SetHighlighted(false);
}

void ULCODialogueChoiceWidget::SetChoice(FName InChoiceID, const FText& InChoiceText)
{
	ChoiceID = InChoiceID;

	if (Text_Choice)
	{
		Text_Choice->SetText(InChoiceText);
	}

	// 선택지가 새로 뜬 시점부터 잠깐 선택 입력 무시
	SelectableTime = FPlatformTime::Seconds() + SelectInputDelay;
}

void ULCODialogueChoiceWidget::FocusChoice(bool bPlaySound)
{
	if (!Button_Choice)
	{
		return;
	}

	// 이미 포커스가 있으면 포커스 이벤트가 안 오므로 소리 억제 표시도 남기지 않음
	if (Button_Choice->HasKeyboardFocus())
	{
		bSuppressNextFocusSound = false;
		SetHighlighted(true);
		return;
	}

	bSuppressNextFocusSound = !bPlaySound;
	Button_Choice->SetKeyboardFocus();
}

void ULCODialogueChoiceWidget::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnAddedToFocusPath(InFocusEvent);

	SetHighlighted(true);
	if (!bSuppressNextFocusSound)
	{
		PlayChoiceSound(FocusSound);
	}
	bSuppressNextFocusSound = false;
}

void ULCODialogueChoiceWidget::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnRemovedFromFocusPath(InFocusEvent);

	SetHighlighted(false);
}

FReply ULCODialogueChoiceWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 선택 키 (Enter / Space / 패드 확인 + F): 누르고 있는 반복 입력과 뜬 직후 입력은 버튼에 닿기 전에 먹음
	if (ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InKeyEvent.GetKey())) return FReply::Handled();
	const bool bAcceptKey = FSlateApplication::Get().GetNavigationActionFromKey(InKeyEvent) == EUINavigationAction::Accept;
	if (bAcceptKey || ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InKeyEvent.GetKey()))
	{
		if (InKeyEvent.IsRepeat() || IsSelectInputLocked())
		{
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCODialogueChoiceWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// F = 대사 넘기기 키와 같은 키로 선택 (Enter / Space는 버튼이 직접 처리)
	if (ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, InKeyEvent.GetKey()) && !InKeyEvent.IsRepeat())
	{
		if (!IsSelectInputLocked())
		{
			PlayChoiceSound(ConfirmSound);
			HandleChoiceClicked();
		}
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void ULCODialogueChoiceWidget::HandleChoiceClicked()
{
	if (IsSelectInputLocked())
	{
		return;
	}

	OnChoiceSelected.Broadcast(ChoiceID);
}

void ULCODialogueChoiceWidget::HandleChoiceHovered()
{
	// 마우스 = 키보드 포커스 (강조는 항상 한 줄, 소리도 포커스 이동 때 한 번)
	FocusChoice(/*bPlaySound*/ true);
}

bool ULCODialogueChoiceWidget::IsSelectInputLocked() const
{
	return FPlatformTime::Seconds() < SelectableTime;
}

void ULCODialogueChoiceWidget::SetHighlighted(bool bInHighlighted)
{
	bHighlighted = bInHighlighted;

	if (Button_Choice && bBaseLookCaptured)
	{
		FButtonStyle Style = BaseButtonStyle;
		if (bHighlighted)
		{
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			FLinearColor Outline = HighlightColor;
			Outline.A = HighlightOutlineAlpha;
			Brush.TintColor = FSlateColor(HighlightFillColor);
			Brush.OutlineSettings.Color = FSlateColor(Outline);
			Brush.OutlineSettings.Width = 1.f;
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Brush.OutlineSettings.CornerRadii = FVector4(0.f, 0.f, 0.f, 0.f);

			Style.Normal = Brush;
			Style.Hovered = Brush;
			Style.Pressed = Brush;
		}
		Button_Choice->SetStyle(Style);
	}

	if (Text_Choice && bBaseLookCaptured)
	{
		Text_Choice->SetColorAndOpacity(bHighlighted ? FSlateColor(HighlightTextColor) : BaseTextColor);
	}

	if (ChoiceMarker)
	{
		ChoiceMarker->SetVisibility(bHighlighted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void ULCODialogueChoiceWidget::PlayChoiceSound(const TSoftObjectPtr<USoundBase>& Sound) const
{
	if (Sound.IsNull())
	{
		return;
	}

	if (USoundBase* LoadedSound = Sound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, LoadedSound, 1.f, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}
