#include "LCOTeamIntroWidget.h"

#include "UI/LCOLoadingSubsystem.h"
#include "Engine/GameInstance.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	// Loading covers and level-BP focus changes must not swallow an explicit intro skip.
	class FLCOTeamIntroInputProcessor final : public IInputProcessor
	{
	public:
		explicit FLCOTeamIntroInputProcessor(ULCOTeamIntroWidget* InIntro) : Intro(InIntro) {}
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
		{
			if (!CanSkip(App)) return false;
			if (!Event.IsRepeat()) Intro->RequestSkip(Event.GetKey().GetFName());
			return true;
		}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			if (!CanSkip(App)) return false;
			Intro->RequestSkip(Event.GetEffectingButton().GetFName());
			return true;
		}
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			return HandleMouseButtonDownEvent(App, Event);
		}
	private:
		bool CanSkip(FSlateApplication& App) const
		{
			const ULCOTeamIntroWidget* Widget = Intro.Get();
			if (!IsInGameThread() || !Widget || !Widget->IsInViewport() || Widget->HasFinishedIntro()) return false;
			const UGameInstance* GI = Widget->GetGameInstance();
			const UGameViewportClient* Viewport = GI ? GI->GetGameViewportClient() : nullptr;
			return Viewport && Viewport->GetWindow().IsValid() && Viewport->GetWindow() == App.GetActiveTopLevelRegularWindow();
		}
		TWeakObjectPtr<ULCOTeamIntroWidget> Intro;
	};
}

void ULCOTeamIntroWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bSkipRequested = false;
	FadeStartRealTime = 0.0;
	bTimelineStarted = false;
	LoadingClearTime = -1.0;
	StableFramesAfterLoading = 0;
	ElapsedTime = 0.f;
	LogoSoundEndTime = 0.0;
	FadeElapsedTime = 0.f;
	ActiveFadeDuration = 0.f;
	RevealElapsedTime = 0.f;
	bRevealing = false;
	bLogoSoundPlayed = false;
	bFadingOut = false;
	bFinished = false;
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);

	if (Img_Background)
	{
		Img_Background->SetColorAndOpacity(FLinearColor::White);
		Img_Background->SetRenderOpacity(1.f);
	}
	if (Img_Logo)
	{
		Img_Logo->SetRenderOpacity(0.f);
		Img_Logo->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Img_Logo->SetRenderScale(FVector2D(0.85f, 0.85f));
	}
	if (Txt_TeamName) Txt_TeamName->SetRenderOpacity(0.f);
	if (Img_FadeBlack)
	{
		Img_FadeBlack->SetColorAndOpacity(FLinearColor::Black);
		Img_FadeBlack->SetRenderOpacity(0.f);
	}

	SetKeyboardFocus();
	if (FSlateApplication::IsInitialized() && !SkipInputProcessor.IsValid())
	{
		SkipInputProcessor = MakeShared<FLCOTeamIntroInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(SkipInputProcessor, 0);
	}
	UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Waiting for loading screens to clear: t=%.3f"), FPlatformTime::Seconds());
}

void ULCOTeamIntroWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// Inspect the original Slate delta for stability; cap only animation advancement.
	const float RawDelta = FMath::Max(0.f, InDeltaTime);
	const float Delta = FMath::Min(RawDelta, MaxStepDelta);
	if (bRevealing)
	{
		UpdateReveal(Delta);
		return;
	}
	if (bFinished) return;
	// Fade processing takes priority over loading/settling and every logo timeline branch.
	if (bFadingOut)
	{
		UpdateFadeOut(Delta);
		return;
	}

	if (!bTimelineStarted)
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOLoadingSubsystem* Loading = GameInstance ? GameInstance->GetSubsystem<ULCOLoadingSubsystem>() : nullptr;
		if (Loading && (Loading->IsLoading() || Loading->IsLoadingScreenVisible()))
		{
			LoadingClearTime = -1.0;
			StableFramesAfterLoading = 0;
			return;
		}

		const double Now = FPlatformTime::Seconds();
		if (LoadingClearTime < 0.0)
		{
			LoadingClearTime = Now;
			UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Loading screens cleared; waiting for stable frames: t=%.3f"), Now);
		}
		StableFramesAfterLoading = RawDelta <= 0.1f ? StableFramesAfterLoading + 1 : 0;
		const double ClearSeconds = Now - LoadingClearTime;
		if (StableFramesAfterLoading < 3 && ClearSeconds < FMath::Max(0.f, StartDelayAfterLoading)) return;

		bTimelineStarted = true;
		UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Timeline started: t=%.3f, settle=%.3fs, stableFrames=%d"),
			Now, ClearSeconds, StableFramesAfterLoading);
		// The frame just observed may include covered time. Start InitialWhiteHold next tick.
		return;
	}

	// Slate time is independent of world pause/dilation; hitches slow the intro instead of skipping it.
	ElapsedTime += Delta;
	if (!bFadingOut && ElapsedTime >= FMath::Max(0.f, InitialWhiteHold))
	{
		const float LogoTime = ElapsedTime - FMath::Max(0.f, InitialWhiteHold);
		if (!bLogoSoundPlayed)
		{
			bLogoSoundPlayed = true;
			if (LogoSound)
			{
				LogoSoundEndTime = FPlatformTime::Seconds() + FMath::Max(0.f, LogoSound->GetDuration());
				UGameplayStatics::PlaySound2D(this, LogoSound, LogoSoundVolume, 1.f, 0.f, nullptr, nullptr, true);
			}
		}

		const float PopAlpha = LogoPopDuration > 0.f ? FMath::Clamp(LogoTime / LogoPopDuration, 0.f, 1.f) : 1.f;
		if (Img_Logo)
		{
			// Ease-out-back; the explicit cap keeps the logo overshoot below 1.04.
			const float T = PopAlpha - 1.f;
			const float Back = 1.f + 2.70158f * T * T * T + 1.70158f * T * T;
			const float Scale = FMath::Clamp(FMath::Lerp(0.85f, 1.f, Back), 0.85f, 1.04f);
			Img_Logo->SetRenderOpacity(PopAlpha);
			Img_Logo->SetRenderScale(FVector2D(Scale, Scale));
		}

		const float NameTime = LogoTime - FMath::Max(0.f, NameDelay);
		if (Txt_TeamName && NameTime >= 0.f)
		{
			const float Alpha = NameFadeDuration > 0.f ? FMath::Clamp(NameTime / NameFadeDuration, 0.f, 1.f) : 1.f;
			Txt_TeamName->SetRenderOpacity(Alpha);
		}

		if (LogoTime >= FMath::Max(0.f, HoldDuration))
		{
			BeginFadeOut(FadeOutDuration);
			// Only count the portion of this frame after the scheduled fade start.
			FadeElapsedTime = LogoTime - FMath::Max(0.f, HoldDuration);
		}
	}
	if (bFadingOut) UpdateFadeOut(0.f);
}

void ULCOTeamIntroWidget::NativeDestruct()
{
	UnregisterSkipInput();
	Super::NativeDestruct();
}

void ULCOTeamIntroWidget::UnregisterSkipInput()
{
	if (SkipInputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SkipInputProcessor);
	}
	SkipInputProcessor.Reset();
}

void ULCOTeamIntroWidget::RequestSkip(FName InputSource)
{
	if (bFinished || bFadingOut) return;
	bSkipRequested = true;
	UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Skip input: t=%.3f, source=%s, waiting=%d"),
		FPlatformTime::Seconds(), *InputSource.ToString(), bTimelineStarted ? 0 : 1);
	BeginFadeOut(SkipFadeOutDuration);
	UpdateFadeOut(0.f);
}

void ULCOTeamIntroWidget::UpdateFadeOut(float DeltaTime)
{
	// A skip is a real-time deadline, independent of clamped animation delta or loading stalls.
	if (bSkipRequested) FadeElapsedTime = static_cast<float>(FMath::Max(0.0, FPlatformTime::Seconds() - FadeStartRealTime));
	else FadeElapsedTime += DeltaTime;
	const float Alpha = ActiveFadeDuration > 0.f ? FMath::Clamp(FadeElapsedTime / ActiveFadeDuration, 0.f, 1.f) : 1.f;
	if (Img_FadeBlack) Img_FadeBlack->SetRenderOpacity(Alpha);
	if (Alpha >= 1.f) FinishIntro();
}

void ULCOTeamIntroWidget::BeginFadeOut(float Duration)
{
	if (bFadingOut || bFinished) return;
	bFadingOut = true;
	FadeElapsedTime = 0.f;
	ActiveFadeDuration = FMath::Max(0.f, Duration);
	FadeStartRealTime = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Fade started: t=%.3f, duration=%.3f, skip=%d"),
		FadeStartRealTime, ActiveFadeDuration, bSkipRequested ? 1 : 0);
}

void ULCOTeamIntroWidget::FinishIntro()
{
	if (bFinished) return;
	bFinished = true;
	UnregisterSkipInput();
	bRevealing = true;
	RevealElapsedTime = 0.f;
	if (Img_Background) Img_Background->SetRenderOpacity(0.f);
	if (Img_Logo) Img_Logo->SetRenderOpacity(0.f);
	if (Txt_TeamName) Txt_TeamName->SetRenderOpacity(0.f);
	if (Img_FadeBlack) Img_FadeBlack->SetRenderOpacity(1.f);
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().ReleaseAllPointerCapture();

	UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] FinishIntro; revealing menu: t=%.3f"), FPlatformTime::Seconds());
	OnIntroFinished.Broadcast();
	UpdateReveal(0.f);
}

void ULCOTeamIntroWidget::UpdateReveal(float DeltaTime)
{
	RevealElapsedTime += DeltaTime;
	const float Alpha = RevealDuration > 0.f ? FMath::Clamp(RevealElapsedTime / RevealDuration, 0.f, 1.f) : 1.f;
	const float EasedAlpha = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f);
	if (Img_FadeBlack) Img_FadeBlack->SetRenderOpacity(1.f - EasedAlpha);
	if (Alpha >= 1.f)
	{
		bRevealing = false;
		UE_LOG(LogTemp, Log, TEXT("[LCOTeamIntro] Reveal finished; removing overlay: t=%.3f"), FPlatformTime::Seconds());
		RemoveFromParent();
	}
}

FReply ULCOTeamIntroWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	return NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOTeamIntroWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bFinished) return FReply::Unhandled();
	if (!InKeyEvent.IsRepeat()) RequestSkip(InKeyEvent.GetKey().GetFName());
	return FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOTeamIntroWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bFinished) return FReply::Unhandled();
	RequestSkip(InMouseEvent.GetEffectingButton().GetFName());
	return FReply::Handled().ReleaseMouseCapture();
}

FReply ULCOTeamIntroWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOTeamIntroWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	return bFinished ? FReply::Unhandled() : FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharacterEvent)
{
	return bFinished ? FReply::Unhandled() : FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return bFinished ? FReply::Unhandled() : FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return bFinished ? FReply::Unhandled() : FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return bFinished ? FReply::Unhandled() : FReply::Handled();
}

FReply ULCOTeamIntroWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	return bFinished ? FReply::Unhandled() : Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}
