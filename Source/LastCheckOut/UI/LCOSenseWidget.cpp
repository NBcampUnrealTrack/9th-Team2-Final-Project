#include "UI/LCOSenseWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "CameraCapture/LCOCameraCapturePointComponent.h"
#include "Widgets/SWidget.h"
#include "Player/LCOPlayerCharacter.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

// ======================================================================
// 직감 HUD
// ======================================================================

void ULCOSenseWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (SenseIcon)
	{
		SenseIcon->SetEyeState(0.f, 0.f);
		SenseIcon->SetCharges(0, 0, 0.f);
	}
}

void ULCOSenseWidget::NativeDestruct()
{
	UnbindFromCharacter();

	Super::NativeDestruct();
}

void ULCOSenseWidget::BindToCharacter(ALCOPlayerCharacter* Character)
{
	if (BoundCharacter.Get() == Character)
	{
		SyncChargesFromCharacter();
		RefreshHoldState();
		return;
	}

	UnbindFromCharacter();
	BoundCharacter = Character;

	if (ULCOSenseComponent* Sense = Character ? Character->GetSenseComponent() : nullptr)
	{
		Sense->OnSenseChargesChanged.AddUniqueDynamic(this, &ThisClass::HandleSenseChargesChanged);
		Sense->OnSenseUsed.AddUniqueDynamic(this, &ThisClass::HandleSenseUsed);
		Sense->OnSenseDenied.AddUniqueDynamic(this, &ThisClass::HandleSenseDenied);
	}

	// 처음 연결할 때는 회복 파문이 나오지 않도록 기준값만 맞춤
	LastKnownCharges = INDEX_NONE;
	SyncChargesFromCharacter();
	RefreshHoldState();
}

void ULCOSenseWidget::UnbindFromCharacter()
{
	if (ALCOPlayerCharacter* Character = BoundCharacter.Get())
	{
		if (ULCOSenseComponent* Sense = Character->GetSenseComponent())
		{
			Sense->OnSenseChargesChanged.RemoveDynamic(this, &ThisClass::HandleSenseChargesChanged);
			Sense->OnSenseUsed.RemoveDynamic(this, &ThisClass::HandleSenseUsed);
			Sense->OnSenseDenied.RemoveDynamic(this, &ThisClass::HandleSenseDenied);
		}
	}

	BoundCharacter.Reset();
	bHolding = false;
	PendingRipples.Reset();
}

void ULCOSenseWidget::SyncChargesFromCharacter()
{
	const ALCOPlayerCharacter* Character = BoundCharacter.Get();
	HandleSenseChargesChanged(Character ? Character->GetCurrentSenseCharges() : 0, Character ? Character->GetMaxSenseCharges() : 0);
}

void ULCOSenseWidget::KeepVisible(float ExtraTime)
{
	VisibleRemaining = FMath::Max(VisibleRemaining, VisibleDuration + ExtraTime);
}

void ULCOSenseWidget::NotifySenseInputStarted()
{
	KeepVisible();
	RefreshHoldState();
}

void ULCOSenseWidget::NotifySenseInputReleased()
{
	bHolding = false;
	KeepVisible();
}

void ULCOSenseWidget::RefreshHoldState()
{
	const ALCOPlayerCharacter* Character = BoundCharacter.Get();
	bHolding = Character && Character->CanUseSense() && Character->IsSenseHolding();

	if (bHolding)
	{
		KeepVisible();
	}
}

void ULCOSenseWidget::HandleSenseChargesChanged(int32 InCurrentCharges, int32 InMaxCharges)
{
	CurrentCharges = FMath::Max(0, InCurrentCharges);
	MaxCharges = FMath::Max(0, InMaxCharges);

	// 회복 → 약한 파문
	if (LastKnownCharges != INDEX_NONE && CurrentCharges > LastKnownCharges)
	{
		PendingRipples.Emplace(0.f, ChargeRippleStrength);
		KeepVisible();
	}

	LastKnownCharges = CurrentCharges;
}

void ULCOSenseWidget::HandleSenseUsed(bool bSuccess)
{
	bHolding = false;
	SyncChargesFromCharacter();

	// 직감을 쓰면(횟수 소모) 단서가 있든 없든 눈을 완전히 뜨고 OpenHoldTime 동안 유지
	// 파동이 감지할 대상이 있으면 파문 여러 번, 없으면 약한 파문 1번
	EffectRemaining = OpenHoldTime;
	const int32 RippleCount = bSuccess ? UseRippleCount : 1;
	const float RippleStrength = bSuccess ? 1.f : ChargeRippleStrength;
	for (int32 i = 0; i < RippleCount; ++i)
	{
		PendingRipples.Emplace(UseRippleInterval * i, RippleStrength);
	}

	KeepVisible(OpenHoldTime);
}

void ULCOSenseWidget::HandleSenseDenied(bool bNoCharges)
{
	KeepVisible();

	// 횟수 0 / 스태미나 부족 모두 붉은 빛 + 떨림 (서서히 나타나면 떨림이 묻혀서 바로 보이게)
	DeniedElapsed = 0.f;
	VisibleAlpha = FMath::Max(VisibleAlpha, 0.9f);

	BP_OnSenseDenied(bNoCharges);
}

void ULCOSenseWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const ALCOPlayerCharacter* BoundPlayer = BoundCharacter.Get();
	const ULCOSenseComponent* Sense = BoundPlayer ? BoundPlayer->GetSenseComponent() : nullptr;
	const bool bHasPhotoMarkers = Sense && (!Sense->GetRevealedPhotoPoints().IsEmpty() || Sense->HasActiveDetectPings());
	if (bHasPhotoMarkers || bHadPhotoMarkers)
	{
		if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
		{
			Widget->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	bHadPhotoMarkers = bHasPhotoMarkers;

	// 누르는 중이면 진행도 확인 (중간에 쓸 수 없게 되면 해제)
	float HoldProgress = 0.f;
	if (bHolding)
	{
		const ALCOPlayerCharacter* Character = BoundCharacter.Get();
		if (Character && Character->IsSenseHolding() && Character->CanUseSense())
		{
			HoldProgress = Character->GetSenseHoldProgress();
			KeepVisible();
		}
		else
		{
			bHolding = false;
		}
	}

	EffectRemaining = FMath::Max(0.f, EffectRemaining - InDeltaTime);
	VisibleRemaining = FMath::Max(0.f, VisibleRemaining - InDeltaTime);

	// 눈 뜨기: 효과 중 1, 누르는 중 진행도만큼, 아니면 감음
	const float TargetOpen = EffectRemaining > 0.f ? 1.f : (bHolding ? HoldMaxOpen * FMath::Clamp(HoldProgress, 0.f, 1.f) : 0.f);
	if (TargetOpen >= EyeOpen)
	{
		EyeOpen = FMath::FInterpConstantTo(EyeOpen, TargetOpen, InDeltaTime, EyeOpenSpeed);
	}
	else
	{
		// 감을 때는 진행도(Close)를 일정하게 올리고 눈 뜬 정도는 ease-out 곡선으로 → 처음엔 빨리, 끝엔 천천히 스르르
		CloseProgress = FMath::Min(1.f, CloseProgress + InDeltaTime / FMath::Max(EyeCloseTime, 0.05f));
		const float Eased = 1.f - FMath::Square(1.f - CloseProgress);
		EyeOpen = FMath::Max(TargetOpen, FMath::Lerp(CloseStartOpen, TargetOpen, Eased));
	}

	// 감기 시작점 기억 (다시 뜨거나 아직 안 감기 시작했으면 초기화)
	if (TargetOpen >= EyeOpen - KINDA_SMALL_NUMBER)
	{
		CloseStartOpen = EyeOpen;
		CloseProgress = 0.f;
	}

	// 나타나기 / 사라지기 (눈이 다 감긴 뒤에 사라짐)
	const bool bShouldShow = VisibleRemaining > 0.f || EyeOpen > 0.01f || PendingRipples.Num() > 0;
	VisibleAlpha = FMath::FInterpConstantTo(VisibleAlpha, bShouldShow ? 1.f : 0.f, InDeltaTime, FadeSpeed);

	// 예약된 파문 시작
	for (int32 i = PendingRipples.Num() - 1; i >= 0; --i)
	{
		PendingRipples[i].Key -= InDeltaTime;
		if (PendingRipples[i].Key <= 0.f)
		{
			if (SenseIcon)
			{
				SenseIcon->AddRipple(PendingRipples[i].Value);
			}
			PendingRipples.RemoveAt(i);
		}
	}

	// 횟수 0 깜빡임 (0 → 1 → 0 반복)
	float DeniedFlash = 0.f;
	FVector2D ShakeOffset = FVector2D::ZeroVector;
	if (DeniedElapsed >= 0.f)
	{
		DeniedElapsed += InDeltaTime;
		const float Duration = FMath::Max(DeniedFlashDuration, KINDA_SMALL_NUMBER);
		if (DeniedElapsed >= Duration)
		{
			DeniedElapsed = -1.f;
		}
		else
		{
			const float T = DeniedElapsed / Duration;
			DeniedFlash = 0.5f - 0.5f * FMath::Cos(2.f * PI * DeniedFlashCount * T);

			// 좌우로 짧게 떨림 (점점 약해짐)
			ShakeOffset.X = FMath::Sin(2.f * PI * DeniedShakeFrequency * DeniedElapsed) * DeniedShakeAmplitude * (1.f - T);
		}
	}

	if (SenseIcon)
	{
		SenseIcon->SetEyeState(EyeOpen, VisibleAlpha);
		SenseIcon->SetCharges(CurrentCharges, MaxCharges, DeniedFlash);
		SenseIcon->SetRenderTranslation(ShakeOffset);
	}
}

// ======================================================================
// 직감 아이콘 그리기
// ======================================================================

int32 ULCOSenseWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const ALCOPlayerCharacter* Character = BoundCharacter.Get();
	const ULCOSenseComponent* Sense = Character ? Character->GetSenseComponent() : nullptr;
	const APlayerController* PC = GetOwningPlayer();
	if (!PC || !Sense || (Sense->GetRevealedPhotoPoints().IsEmpty() && !Sense->HasActiveDetectPings())) return BaseLayer;

	const FGeometry Viewport = UWidgetLayoutLibrary::GetViewportWidgetGeometry(this);
	const int32 GlowLayer = BaseLayer + 1;
	const int32 MarkerLayer = BaseLayer + 2;
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;

	// 사진 마커: 뷰파인더 모서리 + 번지는 글로우 + 숨쉬기 + 나타날 때 조여드는 연출
	constexpr float PulsePeriod = 1.2f;		// 숨쉬기 주기 (초)
	constexpr float PulseAmount = 0.12f;	// 숨쉬기 최대 확대 비율
	constexpr float SnapDuration = 0.25f;	// 나타날 때 조여드는 시간 (초)
	constexpr float SnapStartScale = 1.6f;	// 나타날 때 시작 배율
	const FVector2f HalfExtent(26.f, 18.f);
	const FVector2f LegLength(12.f, 10.f);

	for (const TPair<TWeakObjectPtr<ULCOCameraCapturePointComponent>, double>& Entry : Sense->GetRevealedPhotoPoints())
	{
		const ULCOCameraCapturePointComponent* Point = Entry.Key.Get();
		const AActor* Target = Point ? Point->GetOwner() : nullptr;
		if (!Target || !Point->CanCapture()) continue;
		const float Opacity = Sense->GetRevealOpacity(Entry.Value);
		if (Opacity <= 0.f) continue;
		const FLinearColor Line(1.f, 0.20f, 0.24f, Opacity);
		const FLinearColor Glow(1.f, 0.20f, 0.24f, Opacity * 0.3f);

		FVector2D ViewportPosition;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Target->GetActorLocation(), ViewportPosition, false)) continue;
		const FVector2f Center(AllottedGeometry.AbsoluteToLocal(Viewport.LocalToAbsolute(ViewportPosition)));

		// 공개된 시각 = 유지 종료 시각 - 공개 유지 시간
		const float SinceReveal = static_cast<float>(Now - (Entry.Value - Sense->GetSenseRevealDuration()));
		const float SnapAlpha = FMath::Clamp(SinceReveal / SnapDuration, 0.f, 1.f);
		const float SnapScale = FMath::Lerp(SnapStartScale, 1.f, 1.f - FMath::Square(1.f - SnapAlpha));
		const float Pulse = 1.f + PulseAmount * (0.5f - 0.5f * FMath::Cos(2.f * PI * static_cast<float>(Now) / PulsePeriod));
		const float Scale = SnapScale * Pulse;

		for (const FVector2f CornerSign : { FVector2f(-1.f, -1.f), FVector2f(1.f, -1.f),
			FVector2f(-1.f, 1.f), FVector2f(1.f, 1.f) })
		{
			const FVector2f Corner = Center + CornerSign * HalfExtent * Scale;
			const TArray<FVector2f> Points{ Corner - FVector2f(LegLength.X * CornerSign.X, 0.f), Corner,
				Corner - FVector2f(0.f, LegLength.Y * CornerSign.Y) };
			FSlateDrawElement::MakeLines(OutDrawElements, GlowLayer, AllottedGeometry.ToPaintGeometry(),
				Points, ESlateDrawEffect::None, Glow, true, 8.f);
			FSlateDrawElement::MakeLines(OutDrawElements, MarkerLayer, AllottedGeometry.ToPaintGeometry(),
				Points, ESlateDrawEffect::None, Line, true, 3.f);
		}
	}

	// 감지 파문: 대상이 감지된 순간 그 위치에서 작은 원이 퍼지며 사라짐 (외곽선 색, 벽 너머로도 보임)
	constexpr int32 RingSegments = 40;
	constexpr float RingStartRadius = 20.f;
	constexpr float RingEndRadius = 130.f;
	const float PingDuration = Sense->GetDetectPingDuration();
	for (const ULCOSenseComponent::FSenseDetectPing& Ping : Sense->GetDetectPings())
	{
		const float T = static_cast<float>((Now - Ping.StartTime) / PingDuration);
		if (T < 0.f || T >= 1.f) continue;

		FVector2D ViewportPosition;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Ping.Location, ViewportPosition, false)) continue;
		const FVector2f Center(AllottedGeometry.AbsoluteToLocal(Viewport.LocalToAbsolute(ViewportPosition)));

		const float Eased = 1.f - FMath::Square(1.f - T);
		const float Radius = FMath::Lerp(RingStartRadius, RingEndRadius, Eased);
		const float Alpha = 0.9f * FMath::Pow(1.f - T, 1.5f);
		FLinearColor RingColor = ULCOSenseComponent::GetSenseKindColor(Ping.Kind);
		FLinearColor RingGlow = RingColor;
		RingColor.A = Alpha;
		RingGlow.A = Alpha * 0.3f;

		TArray<FVector2f> Ring;
		Ring.Reserve(RingSegments + 1);
		for (int32 i = 0; i <= RingSegments; ++i)
		{
			const float Angle = 2.f * PI * static_cast<float>(i) / static_cast<float>(RingSegments);
			Ring.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, GlowLayer, AllottedGeometry.ToPaintGeometry(),
			Ring, ESlateDrawEffect::None, RingGlow, true, 7.f);
		FSlateDrawElement::MakeLines(OutDrawElements, MarkerLayer, AllottedGeometry.ToPaintGeometry(),
			Ring, ESlateDrawEffect::None, RingColor, true, 2.5f);
	}
	return MarkerLayer;
}

void ULCOSenseIcon::SetEyeState(float InOpen, float InAlpha)
{
	Open = FMath::Clamp(InOpen, 0.f, 1.f);
	Alpha = FMath::Clamp(InAlpha, 0.f, 1.f);
}

void ULCOSenseIcon::SetCharges(int32 InCurrent, int32 InMax, float InDeniedFlash)
{
	Current = InCurrent;
	Max = InMax;
	DeniedFlash = FMath::Clamp(InDeniedFlash, 0.f, 1.f);
}

void ULCOSenseIcon::AddRipple(float Strength)
{
	Ripples.Emplace(0.f, FMath::Clamp(Strength, 0.f, 1.f));
}

void ULCOSenseIcon::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	for (int32 i = Ripples.Num() - 1; i >= 0; --i)
	{
		Ripples[i].Key += InDeltaTime;
		if (Ripples[i].Key >= RippleDuration)
		{
			Ripples.RemoveAt(i);
		}
	}
}

void ULCOSenseIcon::DrawCircle(FPaintContext& Context, const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness) const
{
	if (Radius <= 0.f || Color.A <= 0.f || Thickness <= 0.f || !FSlateApplication::IsInitialized())
	{
		return;
	}

	// 선(DrawLines)으로 원을 그리면 시작 / 끝이 만나는 곳에 틈이나 겹친 자국이 생겨서
	// 닫힌 띠를 삼각형으로 직접 채움 (안쪽 / 바깥쪽 1px은 투명해지게 해서 가장자리를 부드럽게)
	const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (!Brush || !Renderer)
	{
		return;
	}

	constexpr float Feather = 1.f;
	const float Half = Thickness * 0.5f;
	const float Radii[4] = {
		FMath::Max(0.f, Radius - Half - Feather),
		FMath::Max(0.f, Radius - Half),
		Radius + Half,
		Radius + Half + Feather };

	FLinearColor Tinted = Color;
	Tinted.A *= Context.WidgetStyle.GetColorAndOpacityTint().A;
	const FColor Solid = Tinted.ToFColor(true);
	FColor Clear = Solid;
	Clear.A = 0;
	const FColor RingColors[4] = { Clear, Solid, Solid, Clear };

	const FSlateResourceHandle Handle = Renderer->GetResourceHandle(*Brush);
	const FSlateRenderTransform& Transform = Context.AllottedGeometry.GetAccumulatedRenderTransform();

	const int32 NumSegments = FMath::Clamp(FMath::CeilToInt((Radius + Half) * 0.8f), 16, 128);

	TArray<FSlateVertex> Verts;
	TArray<SlateIndex> Indices;
	Verts.Reserve(NumSegments * 4);
	Indices.Reserve(NumSegments * 18);

	for (int32 s = 0; s < NumSegments; ++s)
	{
		const float Angle = 2.f * PI * s / NumSegments;
		const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
		for (int32 r = 0; r < 4; ++r)
		{
			const FVector2D P = Center + Dir * Radii[r];
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(P.X, P.Y), FVector2f(0.f, 0.f), RingColors[r]));
		}
	}

	// 마지막 조각은 첫 번째 꼭짓점으로 다시 이어서 닫음 (이음매 없음)
	for (int32 s = 0; s < NumSegments; ++s)
	{
		const SlateIndex A = static_cast<SlateIndex>(s * 4);
		const SlateIndex B = static_cast<SlateIndex>(((s + 1) % NumSegments) * 4);
		for (int32 r = 0; r < 3; ++r)
		{
			Indices.Add(A + r);
			Indices.Add(B + r);
			Indices.Add(A + r + 1);
			Indices.Add(A + r + 1);
			Indices.Add(B + r);
			Indices.Add(B + r + 1);
		}
	}

	++Context.MaxLayer;
	FSlateDrawElement::MakeCustomVerts(Context.OutDrawElements, Context.MaxLayer, Handle, Verts, Indices, nullptr, 0, 0);
}

void ULCOSenseIcon::DrawDisk(FPaintContext& Context, const FVector2D& Center, float Radius, const FLinearColor& Color) const
{
	// 반지름 절반 위치에 반지름 두께의 원 = 채운 원
	DrawCircle(Context, Center, Radius * 0.5f, Color, Radius);
}

int32 ULCOSenseIcon::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (Alpha <= 0.f)
	{
		return MaxLayer;
	}

	FPaintContext Context(AllottedGeometry, MyCullingRect, OutDrawElements, MaxLayer, InWidgetStyle, bParentEnabled);

	// 쓸 수 없을 때 눈 / 눈동자를 붉게
	const float Tint = DeniedFlash * DeniedEyeTint;
	const FLinearColor EyeCol = FMath::Lerp(EyeColor, DeniedColor, Tint);
	const FLinearColor IrisCol = FMath::Lerp(IrisColor, DeniedColor, Tint);

	auto WithAlpha = [this](FLinearColor Color, float Extra = 1.f)
	{
		Color.A *= Alpha * Extra;
		return Color;
	};

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float Short = FMath::Min(Size.X, Size.Y);
	const FVector2D EyeCenter(Size.X * 0.5f, Size.Y * 0.42f);
	const float HalfW = Short * EyeHalfWidthRatio;
	const float HalfH = HalfW * 0.55f;

	// 1. 파문 (눈 뒤에서 퍼짐)
	for (const TPair<float, float>& Ripple : Ripples)
	{
		const float T = FMath::Clamp(Ripple.Key / RippleDuration, 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - T);
		const float Radius = HalfW * FMath::Lerp(1.3f, RippleMaxScale, Ease);
		const float Fade = FMath::Pow(1.f - T, 0.6f) * Ripple.Value;
		// 굵은 바깥 링 + 살짝 안쪽 잔상 링
		DrawCircle(Context, EyeCenter, Radius, WithAlpha(RippleColor, Fade), FMath::Lerp(LineThickness * 1.8f, LineThickness * 0.8f, T));
		DrawCircle(Context, EyeCenter, Radius * 0.88f, WithAlpha(RippleColor, Fade * 0.45f), LineThickness * 0.7f);
	}

	// 1-2. 뜬 눈 둘레 톱니 원 (눈을 뜬 만큼 나타나고 살짝 커짐)
	if (Open > 0.01f)
	{
		const int32 NumTeeth = FMath::Max(8, BurstTeeth);
		const float BaseRadius = HalfW * FMath::Lerp(1.15f, 1.35f, Open);
		const float ToothDepth = HalfW * 0.09f;
		TArray<FVector2D> Burst;
		Burst.Reserve(NumTeeth * 2 + 2);
		for (int32 i = 0; i <= NumTeeth * 2; ++i)
		{
			const float Angle = PI * i / NumTeeth;
			const float Radius = BaseRadius + ((i % 2 == 0) ? ToothDepth : -ToothDepth);
			Burst.Add(EyeCenter + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		// 이음매가 보이지 않게 첫 변 방향으로 1.5px만 더 그림
		if (Burst.Num() >= 2)
		{
			const FVector2D FirstEdge = Burst[1] - Burst[0];
			Burst.Add(Burst[0] + FirstEdge.GetSafeNormal() * FMath::Min(1.5f, FirstEdge.Size()));
		}
		UWidgetBlueprintLibrary::DrawLines(Context, Burst, WithAlpha(EyeCol, Open), true, LineThickness * 0.75f);
	}

	// 2. 눈꺼풀 (감긴 눈 = 아래로 살짝 휜 선 하나, 뜬 눈 = 아몬드 모양)
	const int32 NumSegments = 24;
	TArray<FVector2D> Upper;
	TArray<FVector2D> Lower;
	Upper.Reserve(NumSegments + 1);
	Lower.Reserve(NumSegments + 1);
	for (int32 i = 0; i <= NumSegments; ++i)
	{
		const float X = -1.f + 2.f * i / NumSegments;
		const float Curve = 1.f - X * X;
		const float ClosedY = HalfH * 0.35f * Curve;
		Upper.Add(EyeCenter + FVector2D(X * HalfW, FMath::Lerp(ClosedY, -HalfH * Curve, Open)));
		Lower.Add(EyeCenter + FVector2D(X * HalfW, FMath::Lerp(ClosedY, HalfH * 0.85f * Curve, Open)));
	}

	UWidgetBlueprintLibrary::DrawLines(Context, Upper, WithAlpha(EyeCol), true, LineThickness);
	if (Open > 0.02f)
	{
		UWidgetBlueprintLibrary::DrawLines(Context, Lower, WithAlpha(EyeCol), true, LineThickness);
	}

	// 감긴 눈 속눈썹 (뜨면 사라짐)
	const float LashAlpha = 1.f - FMath::Clamp(Open / 0.3f, 0.f, 1.f);
	if (LashAlpha > 0.f)
	{
		const float LashX[3] = { -0.5f, 0.f, 0.5f };
		for (const float X : LashX)
		{
			const float Curve = 1.f - X * X;
			const FVector2D Base = EyeCenter + FVector2D(X * HalfW, HalfH * 0.35f * Curve);
			const FVector2D Dir = FVector2D(X * 0.5f, 1.f).GetSafeNormal();
			TArray<FVector2D> Lash = { Base, Base + Dir * HalfH * 0.4f };
			UWidgetBlueprintLibrary::DrawLines(Context, Lash, WithAlpha(EyeCol, LashAlpha), true, LineThickness * 0.75f);
		}
	}

	// 3. 눈동자 (뜬 만큼 커짐)
	if (Open > 0.05f)
	{
		const float IrisRadius = HalfH * 0.62f * Open;
		DrawCircle(Context, EyeCenter, IrisRadius, WithAlpha(IrisCol), LineThickness);
		DrawDisk(Context, EyeCenter, IrisRadius * 0.45f, WithAlpha(IrisCol));
	}

	// 4. 횟수 점 (눈 아래)
	if (Max > 0)
	{
		const float DotRadius = FMath::Max(2.f, Short * 0.03f);
		const float Spacing = DotRadius * 3.6f;
		const float StartX = Size.X * 0.5f - Spacing * (Max - 1) * 0.5f;
		const float DotY = EyeCenter.Y + HalfW * 1.75f;
		const FLinearColor Base = FMath::Lerp(DotColor, DeniedColor, DeniedFlash);

		for (int32 i = 0; i < Max; ++i)
		{
			const FVector2D DotCenter(StartX + Spacing * i, DotY);
			if (i < Current)
			{
				DrawDisk(Context, DotCenter, DotRadius, WithAlpha(Base));
			}
			else
			{
				DrawCircle(Context, DotCenter, DotRadius - 0.5f, WithAlpha(Base, FMath::Lerp(0.5f, 1.f, DeniedFlash)), 1.f);
			}
		}
	}

	return FMath::Max(MaxLayer, Context.MaxLayer);
}
