#include "UI/LCOLocationCaptionWidget.h"
#include "Core/LCOAudio.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraTypes.h"
#include "QuickSlot/LCOQuickSlotComponent.h"

void ULCOLocationCaptionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UVerticalBox* Lines = Txt_Line1 ? Cast<UVerticalBox>(Txt_Line1->GetParent()) : nullptr;
	UCanvasPanel* Canvas = Lines ? Cast<UCanvasPanel>(Lines->GetParent()) : nullptr;
	if (!Canvas || !WidgetTree)
	{
		return;
	}

	const int32 ZOrder = CastChecked<UCanvasPanelSlot>(Lines->Slot)->GetZOrder();
	UScaleBox* FitBox = WidgetTree->ConstructWidget<UScaleBox>();
	FitBox->SetStretch(EStretch::ScaleToFit);
	FitBox->SetStretchDirection(EStretchDirection::DownOnly);

	// Fit the authored stack in the letterbox-safe canvas, with room below the final line.
	Lines->RemoveFromParent();
	UScaleBoxSlot* ContentSlot = CastChecked<UScaleBoxSlot>(FitBox->AddChild(Lines));
	ContentSlot->SetHorizontalAlignment(HAlign_Left);
	ContentSlot->SetVerticalAlignment(VAlign_Bottom);

	UCanvasPanelSlot* FitSlot = Canvas->AddChildToCanvas(FitBox);
	FitSlot->SetZOrder(ZOrder);
	FitSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FitSlot->SetOffsets(FMargin(48.f, 24.f, 48.f, 40.f));
}

void ULCOLocationCaptionWidget::StartCaption(const TArray<FLCOLocationCaptionLine>& InLines, int32 InClockStartSeconds)
{
	ClearTimers();

	const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;

	LineStrings.Reset();
	ClockLineIndex = INDEX_NONE;
	for (int32 Index = 0; Index < InLines.Num(); ++Index)
	{
		const FLCOLocationCaptionLine& Line = InLines[Index];
		LineStrings.Add(Localization ? Localization->GetUIText(Line.TextKey).ToString() : Line.TextKey.ToString());
		if (Line.bShowClock && ClockLineIndex == INDEX_NONE)
		{
			ClockLineIndex = Index;
		}
	}

	// 모든 줄 비우기
	for (int32 Index = 0; Index < 5; ++Index)
	{
		if (UTextBlock* Text = GetLineText(Index))
		{
			Text->SetText(FText::GetEmpty());
		}
	}

	ClockSeconds = FMath::Max(0, InClockStartSeconds);
	bClockRunning = false;
	CurrentLine = 0;
	CurrentChar = 0;
	bFadingOut = false;
	bCaptionFinished = false;
	ActiveFadeOutTime = 0.f;
	FadeAlpha = 1.f;
	SetRenderOpacity(1.f);
	LastTypingSoundTime = -1.0;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOLocationCaption] StartCaption: %d lines"), LineStrings.Num());

	ResumeTyping();
}

void ULCOLocationCaptionWidget::ResumeTyping()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TypeTimerHandle, this, &ThisClass::TypeNextChar, CharInterval, true);
	}
}

void ULCOLocationCaptionWidget::TypeNextChar()
{
	UWorld* World = GetWorld();
	if (!World || UGameplayStatics::IsGamePaused(this))
	{
		return;
	}

	// 모든 줄 끝 → 유지 후 사라짐
	if (CurrentLine >= LineStrings.Num())
	{
		World->GetTimerManager().ClearTimer(TypeTimerHandle);
		if (!bHoldUntilDismissed)
		{
			World->GetTimerManager().SetTimer(HoldTimerHandle, this, &ThisClass::BeginFadeOut,
				FMath::Max(HoldTime, 0.01f), false);
		}
		return;
	}

	const FString FullLine = GetFullLineString(CurrentLine);
	UTextBlock* Text = GetLineText(CurrentLine);

	// 표시할 텍스트 블록이 없거나 빈 줄이면 건너뜀
	if (!Text || FullLine.IsEmpty())
	{
		++CurrentLine;
		CurrentChar = 0;
		return;
	}

	++CurrentChar;
	Text->SetText(FText::FromString(FullLine.Left(CurrentChar)));
	PlayTypingSound(FullLine[CurrentChar - 1]);

	if (CurrentChar < FullLine.Len())
	{
		return;
	}

	// 한 줄 끝: 시계 줄이면 시계 시작
	if (CurrentLine == ClockLineIndex)
	{
		StartClock();
	}

	++CurrentLine;
	CurrentChar = 0;

	// 다음 줄까지 잠시 쉼
	if (LineInterval > 0.f)
	{
		World->GetTimerManager().ClearTimer(TypeTimerHandle);
		World->GetTimerManager().SetTimer(TypeTimerHandle, this, &ThisClass::ResumeTyping, LineInterval, false);
	}
}

void ULCOLocationCaptionWidget::PlayTypingSound(TCHAR Character)
{
	if (!TypingSound || FChar::IsWhitespace(Character))
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetRealTimeSeconds();
	if (LastTypingSoundTime >= 0.0 && Now - LastTypingSoundTime < TypingSoundInterval)
	{
		return;
	}
	LastTypingSoundTime = Now;

	const float Pitch = FMath::FRandRange(FMath::Min(TypingPitchMin, TypingPitchMax), FMath::Max(TypingPitchMin, TypingPitchMax));
	LCOAudio::PlayGameplaySound2D(this, TypingSound, TypingVolume, Pitch);
}

void ULCOLocationCaptionWidget::TickClock()
{
	if (UGameplayStatics::IsGamePaused(this)) return;
	ClockSeconds = (ClockSeconds + 1) % 86400;
	if (UTextBlock* Text = GetLineText(ClockLineIndex))
	{
		Text->SetText(FText::FromString(GetFullLineString(ClockLineIndex)));
	}
}

void ULCOLocationCaptionWidget::StartClock()
{
	UWorld* World = GetWorld();
	if (!World || bClockRunning || !LineStrings.IsValidIndex(ClockLineIndex) || !GetLineText(ClockLineIndex)) return;
	bClockRunning = true;
	if (ClockSound)
	{
		ClockAudio = LCOAudio::SpawnGameplaySound2D(this, ClockSound, ClockVolume);
	}
	World->GetTimerManager().SetTimer(ClockTimerHandle, this, &ThisClass::TickClock, 1.f, true);
}

void ULCOLocationCaptionWidget::CompleteTyping()
{
	for (int32 Index = 0; Index < LineStrings.Num(); ++Index)
	{
		if (UTextBlock* Text = GetLineText(Index))
		{
			Text->SetText(FText::FromString(GetFullLineString(Index)));
		}
	}
	CurrentLine = LineStrings.Num();
	CurrentChar = 0;
	StartClock();
}

void ULCOLocationCaptionWidget::DismissCaption(float FadeSeconds)
{
	if (bCaptionFinished || bFadingOut) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TypeTimerHandle);
		World->GetTimerManager().ClearTimer(HoldTimerHandle);
	}
	CompleteTyping();
	ActiveFadeOutTime = FMath::Max(0.f, FadeSeconds);
	bFadingOut = true;
	if (ActiveFadeOutTime <= 0.f)
	{
		FinishCaption();
		return;
	}
	if (ClockAudio)
	{
		ClockAudio->FadeOut(ActiveFadeOutTime, 0.f);
	}
}

void ULCOLocationCaptionWidget::BeginFadeOut()
{
	DismissCaption(FadeOutTime);
}

void ULCOLocationCaptionWidget::FinishCaption()
{
	if (bCaptionFinished) return;
	bCaptionFinished = true;
	bFadingOut = false;
	FadeAlpha = 0.f;
	SetRenderOpacity(0.f);
	ClearTimers();
	UE_LOG(LogTemp, Warning, TEXT("[LCOLocationCaption] Caption finished"));
	OnCaptionFinished.Broadcast();
}

void ULCOLocationCaptionWidget::UpdateLetterboxSafeArea(const FGeometry& MyGeometry)
{
	float HorizontalInset = 0.f;
	float VerticalInset = 0.f;
	const FVector2D LocalSize = MyGeometry.GetLocalSize();
	const float LocalWidth = static_cast<float>(LocalSize.X);
	const float LocalHeight = static_cast<float>(LocalSize.Y);
	const APlayerController* PC = GetOwningPlayer();
	if (bApplyLetterboxSafeArea && PC && PC->PlayerCameraManager
		&& LocalWidth > 0.f && LocalHeight > 0.f)
	{
		const FMinimalViewInfo& ViewInfo = PC->PlayerCameraManager->GetCameraCacheView();
		const float CameraAspect = ViewInfo.AspectRatio;
		if (ViewInfo.bConstrainAspectRatio && CameraAspect > 0.f && FMath::IsFinite(CameraAspect))
		{
			if (LocalWidth / LocalHeight > CameraAspect)
			{
				HorizontalInset = (LocalWidth - LocalHeight * CameraAspect) * 0.5f;
			}
			else if (LocalWidth / LocalHeight < CameraAspect)
			{
				VerticalInset = (LocalHeight - LocalWidth / CameraAspect) * 0.5f;
			}
		}
	}

	const FMargin SafeAreaPadding(HorizontalInset, VerticalInset, HorizontalInset, VerticalInset);
	const bool bNearlyUnchanged = FMath::IsNearlyEqual(AppliedLetterboxPadding.Left, SafeAreaPadding.Left, 0.5f)
		&& FMath::IsNearlyEqual(AppliedLetterboxPadding.Top, SafeAreaPadding.Top, 0.5f)
		&& FMath::IsNearlyEqual(AppliedLetterboxPadding.Right, SafeAreaPadding.Right, 0.5f)
		&& FMath::IsNearlyEqual(AppliedLetterboxPadding.Bottom, SafeAreaPadding.Bottom, 0.5f);
	// Restore exact zero when disabled or unconstrained, even after a subpixel inset.
	const bool bClearPreviousInset = HorizontalInset == 0.f && VerticalInset == 0.f
		&& (AppliedLetterboxPadding.Left != 0.f || AppliedLetterboxPadding.Top != 0.f
			|| AppliedLetterboxPadding.Right != 0.f || AppliedLetterboxPadding.Bottom != 0.f);
	if (!bHasAppliedLetterboxPadding || !bNearlyUnchanged || bClearPreviousInset)
	{
		SetPadding(SafeAreaPadding);
		AppliedLetterboxPadding = SafeAreaPadding;
		bHasAppliedLetterboxPadding = true;
	}
}

void ULCOLocationCaptionWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateLetterboxSafeArea(MyGeometry);
	if (UGameplayStatics::IsGamePaused(this)) return;

	// 촬영 모드(뷰파인더)에서는 자막을 숨김
	{
		const APawn* Pawn = GetOwningPlayerPawn();
		const ULCOQuickSlotComponent* QuickSlot = Pawn ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr;
		const bool bHide = bHideWhileCameraEquipped && QuickSlot && QuickSlot->IsCameraEquipped();
		const float Target = bHide ? 0.f : 1.f;
		if (!FMath::IsNearlyEqual(CameraVisibleAlpha, Target))
		{
			CameraVisibleAlpha = FMath::FInterpConstantTo(CameraVisibleAlpha, Target, InDeltaTime, CameraHideSpeed);
			SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, CameraVisibleAlpha));
		}
	}

	if (!bFadingOut)
	{
		return;
	}

	FadeAlpha -= InDeltaTime / FMath::Max(ActiveFadeOutTime, KINDA_SMALL_NUMBER);
	SetRenderOpacity(FMath::Max(FadeAlpha, 0.f));

	if (FadeAlpha <= 0.f)
	{
		FinishCaption();
	}
}

void ULCOLocationCaptionWidget::NativeDestruct()
{
	bCaptionFinished = true;
	bFadingOut = false;
	ClearTimers();
	Super::NativeDestruct();
}

void ULCOLocationCaptionWidget::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TypeTimerHandle);
		World->GetTimerManager().ClearTimer(ClockTimerHandle);
		World->GetTimerManager().ClearTimer(HoldTimerHandle);
	}

	StopClockSound();
}

void ULCOLocationCaptionWidget::StopClockSound()
{
	if (ClockAudio)
	{
		ClockAudio->Stop();
		ClockAudio = nullptr;
	}
}

UTextBlock* ULCOLocationCaptionWidget::GetLineText(int32 Index) const
{
	switch (Index)
	{
	case 0: return Txt_Line1;
	case 1: return Txt_Line2;
	case 2: return Txt_Line3;
	case 3: return Txt_Line4;
	case 4: return Txt_Line5;
	default: return nullptr;
	}
}

FString ULCOLocationCaptionWidget::GetFullLineString(int32 Index) const
{
	if (!LineStrings.IsValidIndex(Index))
	{
		return FString();
	}

	return Index == ClockLineIndex ? LineStrings[Index] + TEXT(" - ") + GetClockString() : LineStrings[Index];
}

FString ULCOLocationCaptionWidget::GetClockString() const
{
	return FString::Printf(TEXT("%02d:%02d:%02d"), ClockSeconds / 3600, (ClockSeconds / 60) % 60, ClockSeconds % 60);
}
