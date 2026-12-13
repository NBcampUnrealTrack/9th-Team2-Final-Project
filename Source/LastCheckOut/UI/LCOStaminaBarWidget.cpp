#include "UI/LCOStaminaBarWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LCOBellboyChaseEvent.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOStaminaComponent.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarLCOStaminaBarDebug(
		TEXT("lco.StaminaBar.Debug"), 0,
		TEXT("Log stamina bar creation, layout, alpha and suppression reasons every 0.5 seconds."),
		ECVF_Default);
}

bool ULCOStaminaBarWidget::IsDebugEnabled()
{
	return CVarLCOStaminaBarDebug.GetValueOnGameThread() != 0;
}

void ULCOStaminaBarWidget::LogDebugState(const TCHAR* CreationStatus) const
{
	FString Reasons;
	const bool bSuppressed = IsSuppressed(&Reasons);
	const FVector2D GeometrySize = GetCachedGeometry().GetLocalSize();
	const FVector2D AbsolutePosition = GetCachedGeometry().LocalToAbsolute(FVector2D::ZeroVector);
	const FVector2D RootDesiredSize = WidgetTree && WidgetTree->RootWidget ? WidgetTree->RootWidget->GetDesiredSize() : FVector2D::ZeroVector;
	const APlayerController* PC = GetOwningPlayer();
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	UE_LOG(LogTemp, Log, TEXT("[StaminaBar] Created=1 InViewport=%d Status=%s Geometry=(%.1f,%.1f) Position=(%.1f,%.1f) RootDesired=(%.1f,%.1f) TargetPercent=%.3f VisibilityAlpha=%.3f Suppressed=%d Reasons=%s Full=%d Ticks=%llu Paints=%llu PC=%s Pawn=%s Source=%s Cursor=%d MoveIgnored=%d LookIgnored=%d ActionRestricted=%d UIMode=%d BellboyChase=%d"),
		IsInViewport(), CreationStatus, GeometrySize.X, GeometrySize.Y, AbsolutePosition.X, AbsolutePosition.Y, RootDesiredSize.X, RootDesiredSize.Y,
		TargetPercent, VisibilityAlpha, bSuppressed, Reasons.IsEmpty() ? TEXT("None") : *Reasons, TargetPercent >= 1.f,
		static_cast<uint64>(TickCount), static_cast<uint64>(PaintCount), *GetNameSafe(PC), *GetNameSafe(PC ? PC->GetPawn() : nullptr), *GetNameSafe(StaminaCharacter.Get()),
		PC && PC->bShowMouseCursor, PC && PC->IsMoveInputIgnored(), PC && PC->IsLookInputIgnored(), LCOPC && LCOPC->IsActionRestricted(), LCOPC && LCOPC->IsInUIMode(), IsBellboyChaseActive());
}

void ULCOStaminaBarWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ForceVolatile(true);
	if (WidgetTree)
	{
		USizeBox* BarBounds = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StaminaBarBounds"));
		BarBounds->SetWidthOverride(BarWidth + FMath::Max(0.f, static_cast<float>(BackdropPadding.X)) * 2.f);
		BarBounds->SetHeightOverride(BarHeight + FMath::Max(0.f, static_cast<float>(BackdropPadding.Y)) * 2.f);
		WidgetTree->RootWidget = BarBounds;
	}
}

void ULCOStaminaBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Viewport offsets and size are in Slate units; the player's DPI scale is applied by UMG.
	const FVector2D BarBackdropPadding(FMath::Max(0.0, BackdropPadding.X), FMath::Max(0.0, BackdropPadding.Y));
	SetDesiredSizeInViewport(FVector2D(BarWidth, BarHeight) + BarBackdropPadding * 2.0);
	// Keep the bar's bottom at BottomMargin; the backdrop extends BarBackdropPadding.Y below it.
	SetPositionInViewport(FVector2D(0.f, -BottomMargin + BarBackdropPadding.Y), false);
	SetAlignmentInViewport(FVector2D(0.5f, 1.f));
	// UE resets anchors to (0,0) when setting position or size. Apply the bottom-center anchor last.
	SetAnchorsInViewport(FAnchors(0.5f, 1.f));
}

void ULCOStaminaBarWidget::SetStaminaSource(ALCOPlayerCharacter* InCharacter)
{
	if (StaminaCharacter.Get() == InCharacter) return;
	StaminaCharacter = InCharacter;
	TargetPercent = InCharacter ? FMath::Clamp(InCharacter->GetStaminaPercent(), 0.f, 1.f) : 1.f;
	PreviousTargetPercent = DisplayPercent = TrailPercent = TargetPercent;
	TrailHoldRemaining = 0.f;
	FullElapsed = FullHoldSeconds;
	VisibilityAlpha = FadeStartAlpha = FadeElapsed = FadeDuration = 0.f;
	LowColorAlpha = ExhaustedColorAlpha = RegenBuffAlpha = PulsePhase = 0.f;
	bWantsVisible = false;
	bWasSuppressed = true;
}

void ULCOStaminaBarWidget::SetStaminaPercent(float Percent)
{
	TargetPercent = FMath::Clamp(Percent, 0.f, 1.f);
}

bool ULCOStaminaBarWidget::IsBellboyChaseActive() const
{
	UWorld* World = GetWorld();
	if (!World) return false;
	for (TActorIterator<ALCOBellboyChaseEvent> It(World); It; ++It)
		if (It->IsChasing()) return true;
	return false;
}

bool ULCOStaminaBarWidget::IsSuppressed(FString* OutReasons) const
{
	if (OutReasons) OutReasons->Reset();
	bool bSuppressed = false;
	auto Check = [&](bool bCondition, const TCHAR* Reason)
	{
		if (bCondition)
		{
			bSuppressed = true;
			if (OutReasons)
			{
				if (!OutReasons->IsEmpty()) *OutReasons += TEXT("|");
				*OutReasons += Reason;
			}
		}
	};
	const bool bChasing = IsBellboyChaseActive();
	const ALCOPlayerCharacter* PlayerCharacter = StaminaCharacter.Get();
	const APlayerController* PC = GetOwningPlayer();
	Check(!PlayerCharacter, TEXT("NoSourceCharacter"));
	Check(PlayerCharacter && !PlayerCharacter->GetStamina(), TEXT("NoStaminaComponent"));
	Check(!PC, TEXT("NoOwningController"));
	Check(PC && PlayerCharacter && PC->GetPawn() != PlayerCharacter, TEXT("PawnSourceMismatch"));
	Check(!GetWorld(), TEXT("NoWorld"));
	Check(GetWorld() && GetWorld()->IsPaused(), TEXT("Paused"));
	if (const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		Check(LCOPC->IsInUIMode(), TEXT("UIMode"));
		Check(LCOPC->IsInPuzzleView(), TEXT("PuzzleView"));
		Check(!bChasing && LCOPC->IsActionRestricted(), TEXT("ActionRestricted"));
		Check(LCOPC->IsDialogueLogOpen(), TEXT("DialogueLog"));
		Check(LCOPC->IsPhoneMenuOpen(), TEXT("PhoneMenu"));
		Check(LCOPC->IsContainerOpen(), TEXT("Container"));
		Check(LCOPC->IsLoadingActive(), TEXT("Loading"));
	}
	if (const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr)
	{
		const ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>();
		// Chase subtitles are passive dialogue; ordinary conversations still hide the bar.
		Check(Dialogue && Dialogue->IsDialogueActive() && !(bChasing && Dialogue->IsPassiveDialogueActive()), TEXT("Dialogue"));
	}
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		const ULCOTutorialSubsystem* Tutorial = GameInstance->GetSubsystem<ULCOTutorialSubsystem>();
		Check(Tutorial && Tutorial->IsTutorialOpen(), TEXT("TutorialCard"));
	}
	// Cursor and move/look ignore counters are not reliable indicators of an open menu.
	// Do not call IsHUDSuppressed(), which also suppresses merely because the cursor is visible.
	return bSuppressed;
}

void ULCOStaminaBarWidget::StartVisibilityFade(bool bVisible, float Duration)
{
	bWantsVisible = bVisible;
	FadeStartAlpha = VisibilityAlpha;
	FadeElapsed = 0.f;
	FadeDuration = FMath::Max(0.f, Duration);
}

void ULCOStaminaBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	++TickCount;
	const float DeltaTime = FMath::Max(0.f, InDeltaTime);
	const bool bRecovering = TargetPercent > PreviousTargetPercent;
	if (TargetPercent < PreviousTargetPercent)
	{
		TrailPercent = FMath::Max(TrailPercent, FMath::Max(DisplayPercent, PreviousTargetPercent));
		TrailHoldRemaining = TrailHoldSeconds;
	}
	DisplayPercent = FillInterpSpeed > 0.f ? FMath::FInterpTo(DisplayPercent, TargetPercent, DeltaTime, FillInterpSpeed) : TargetPercent;
	if (bRecovering)
	{
		// Recovery shows only the growing fill, with no residual bar.
		TrailPercent = DisplayPercent;
		TrailHoldRemaining = 0.f;
	}
	else
	{
		const float CatchupTime = FMath::Max(0.f, DeltaTime - TrailHoldRemaining);
		TrailHoldRemaining = FMath::Max(0.f, TrailHoldRemaining - DeltaTime);
		TrailPercent = FMath::FInterpConstantTo(TrailPercent, DisplayPercent, CatchupTime, TrailCatchupSpeed);
		TrailPercent = FMath::Max(TrailPercent, DisplayPercent);
	}
	PreviousTargetPercent = TargetPercent;

	const ALCOPlayerCharacter* PlayerCharacter = StaminaCharacter.Get();
	const ULCOStaminaComponent* Stamina = PlayerCharacter ? PlayerCharacter->GetStamina() : nullptr;
	const bool bExhausted = Stamina && Stamina->IsExhausted();
	const bool bLow = TargetPercent < LowStaminaThreshold;
	auto BlendState = [DeltaTime](float Current, bool bActive, float Seconds)
	{
		return Seconds > 0.f ? FMath::FInterpConstantTo(Current, bActive ? 1.f : 0.f, DeltaTime, 1.f / Seconds) : (bActive ? 1.f : 0.f);
	};
	LowColorAlpha = BlendState(LowColorAlpha, bLow, ColorBlendSeconds);
	ExhaustedColorAlpha = BlendState(ExhaustedColorAlpha, bExhausted, ColorBlendSeconds);
	const bool bRegenBuff = PlayerCharacter && PlayerCharacter->IsStaminaRegenBuffActive();
	const bool bSprintRecovery = Stamina && Stamina->HasSprintRecoveryBonus();
	const bool bEnhancedRecovery = bRegenBuff || bSprintRecovery;
	if (bEnhancedRecovery && RegenBuffAlpha <= 0.f) FullElapsed = 0.f;
	RegenBuffAlpha = BlendState(RegenBuffAlpha, bEnhancedRecovery, RegenBuffBlendSeconds);
	PulsePhase = FMath::Fmod(PulsePhase + DeltaTime * FMath::Max(0.f, PulseFrequencyHz), 1.f);

	const bool bFull = TargetPercent >= 1.f;
	const bool bChasing = IsBellboyChaseActive();
	FullElapsed = bFull && !bChasing ? FullElapsed + DeltaTime : 0.f;
	const bool bSuppressed = IsSuppressed();
	const bool bVisible = !bSuppressed && (bChasing || !bFull || FullElapsed < FullHoldSeconds);
	if (bVisible != bWantsVisible || (bSuppressed && !bWasSuppressed))
	{
		StartVisibilityFade(bVisible, bVisible ? FadeInSeconds : (bSuppressed ? SuppressedFadeOutSeconds : FullFadeOutSeconds));
	}
	bWasSuppressed = bSuppressed;
	FadeElapsed += DeltaTime;
	const float FadeAlpha = FadeDuration > 0.f ? FMath::Clamp(FadeElapsed / FadeDuration, 0.f, 1.f) : 1.f;
	VisibilityAlpha = FMath::Lerp(FadeStartAlpha, bWantsVisible ? 1.f : 0.f, FadeAlpha);
}

int32 ULCOStaminaBarWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	++PaintCount;
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (VisibilityAlpha <= 0.f) return BaseLayer;
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float PadX = FMath::Max(0.f, static_cast<float>(BackdropPadding.X));
	const float PadY = FMath::Max(0.f, static_cast<float>(BackdropPadding.Y));
	const float Width = FMath::Max(0.f, static_cast<float>(Size.X) - PadX * 2.f);
	const float Height = FMath::Max(0.f, static_cast<float>(Size.Y) - PadY * 2.f);
	const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	// Thin strips provide rounded corners and a smooth horizontal alpha ramp without an asset.
	const float BackWidth = Width + PadX * 2.f;
	const float BackHeight = Height + PadY * 2.f;
	const float Radius = FMath::Clamp(BackdropCornerRadius, 0.f, FMath::Min(BackWidth, BackHeight) * 0.5f);
	const float EdgeFade = FMath::Clamp(BackdropEdgeFade, 0.f, BackWidth * 0.5f);
	const float EdgeSpan = FMath::Max(Radius, EdgeFade);
	auto DrawBackdropStrip = [&](float X, float StripWidth)
	{
		if (StripWidth <= 0.f || BackHeight <= 0.f) return;
		const float EdgeDistance = FMath::Min(X + StripWidth * 0.5f, BackWidth - X - StripWidth * 0.5f);
		const float CircleX = FMath::Max(0.f, Radius - EdgeDistance);
		const float Inset = Radius - FMath::Sqrt(FMath::Max(0.f, Radius * Radius - CircleX * CircleX));
		FLinearColor Color = BackdropColor * InWidgetStyle.GetColorAndOpacityTint();
		const float EdgeT = EdgeFade > 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(EdgeDistance / EdgeFade, 0.f, 1.f)) : 1.f;
		Color.A *= VisibilityAlpha * EdgeT * EdgeT;
		const float StripHeight = FMath::Max(0.f, BackHeight - Inset * 2.f);
		const float Feather = FMath::Min(0.5f, StripHeight * 0.5f);
		auto Draw = [&](float Y, float H, FLinearColor Tint)
		{
			if (H <= 0.f) return;
			FSlateDrawElement::MakeBox(OutDrawElements, BaseLayer + 1,
				AllottedGeometry.ToPaintGeometry(FVector2D(StripWidth, H), FSlateLayoutTransform(FVector2D(X, Y))),
				Brush, ESlateDrawEffect::None, Tint);
		};
		// 세로로 겹친 얇은 층으로 부드러운 그림자처럼 (가운데가 가장 어둡고 위아래로 사라짐)
		const int32 Layers = FMath::Max(1, BackdropSoftLayers);
		const float CenterY = BackHeight * 0.5f;
		const float CoreHalf = FMath::Max(0.5f, Height * 0.5f + 1.f);
		FLinearColor LayerColor = Color;
		LayerColor.A /= static_cast<float>(Layers);
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			const float T = Layers > 1 ? static_cast<float>(Layer) / static_cast<float>(Layers - 1) : 1.f;
			const float Half = FMath::Lerp(CoreHalf, StripHeight * 0.5f, FMath::Pow(T, 1.6f)); // 가운데에 층을 몰아 가장자리가 길게 옅어지게
			Draw(CenterY - Half, Half * 2.f, LayerColor);
		}
		(void)Feather;
	};
	const int32 EdgeSteps = FMath::CeilToInt(EdgeSpan);
	for (int32 Step = 0; Step < EdgeSteps; ++Step)
	{
		const float X = static_cast<float>(Step);
		const float StripWidth = FMath::Min(1.f, EdgeSpan - X);
		DrawBackdropStrip(X, StripWidth);
		DrawBackdropStrip(BackWidth - X - StripWidth, StripWidth);
	}
	DrawBackdropStrip(EdgeSpan, BackWidth - EdgeSpan * 2.f);
	auto DrawSegment = [&](float X, float SegmentWidth, FLinearColor Color, int32 DrawLayer, bool bFeatherLeft, bool bFeatherRight)
	{
		if (SegmentWidth <= 0.f || Height <= 0.f) return;
		Color *= InWidgetStyle.GetColorAndOpacityTint();
		Color.A *= VisibilityAlpha;
		const float EdgeWidth = FMath::Min(FMath::Max(0.f, EdgeFeatherWidth), SegmentWidth * 0.5f);
		const float LeftEdge = bFeatherLeft ? EdgeWidth : 0.f;
		const float RightEdge = bFeatherRight ? EdgeWidth : 0.f;
		auto DrawBox = [&](float BoxX, float BoxWidth, FLinearColor BoxColor)
		{
			if (BoxWidth <= 0.f) return;
			FSlateDrawElement::MakeBox(OutDrawElements, DrawLayer,
				AllottedGeometry.ToPaintGeometry(FVector2D(BoxWidth, Height), FSlateLayoutTransform(FVector2D(BoxX + PadX, PadY))),
				Brush, ESlateDrawEffect::None, BoxColor);
		};
		DrawBox(X + LeftEdge, SegmentWidth - LeftEdge - RightEdge, Color);
		Color.A *= EdgeAlphaMultiplier;
		DrawBox(X, LeftEdge, Color);
		DrawBox(X + SegmentWidth - RightEdge, RightEdge, Color);
	};

	FLinearColor CurrentTrackColor = TrackColor;
	CurrentTrackColor.A = FMath::Lerp(TrackColor.A, ExhaustedTrackAlpha, ExhaustedColorAlpha);
	DrawSegment(0.f, Width, CurrentTrackColor, BaseLayer + 2, true, true);
	const float FillWidth = Width * DisplayPercent;
	const float TrailWidth = Width * FMath::Max(TrailPercent, DisplayPercent);
	const float TrailSideWidth = (TrailWidth - FillWidth) * 0.5f;
	DrawSegment((Width - TrailWidth) * 0.5f, TrailSideWidth, TrailColor, BaseLayer + 3, true, false);
	DrawSegment((Width + FillWidth) * 0.5f, TrailSideWidth, TrailColor, BaseLayer + 3, false, true);

	FLinearColor CurrentFillColor = FMath::Lerp(FillColor, LowStaminaColor, LowColorAlpha);
	CurrentFillColor = FMath::Lerp(CurrentFillColor, RegenBuffColor, RegenBuffAlpha);
	CurrentFillColor = FMath::Lerp(CurrentFillColor, ExhaustedColor, ExhaustedColorAlpha);
	const float Brightness = 1.f + RegenBuffBrightnessBoost * RegenBuffAlpha;
	CurrentFillColor.R = FMath::Min(1.f, CurrentFillColor.R * Brightness);
	CurrentFillColor.G = FMath::Min(1.f, CurrentFillColor.G * Brightness);
	CurrentFillColor.B = FMath::Min(1.f, CurrentFillColor.B * Brightness);
	const float Pulse = FMath::Lerp(PulseMinAlpha, PulseMaxAlpha, 0.5f + 0.5f * FMath::Sin(2.f * PI * PulsePhase));
	CurrentFillColor.A *= FMath::Lerp(1.f, Pulse, FMath::Max(LowColorAlpha, ExhaustedColorAlpha));
	DrawSegment((Width - FillWidth) * 0.5f, FillWidth, CurrentFillColor, BaseLayer + 4, true, true);
	return BaseLayer + 4;
}
