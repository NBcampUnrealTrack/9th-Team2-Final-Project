#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOStaminaBarWidget.generated.h"

class ALCOPlayerCharacter;

UCLASS()
class LASTCHECKOUT_API ULCOStaminaBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetStaminaSource(ALCOPlayerCharacter* InCharacter);
	void SetStaminaPercent(float Percent);

	static bool IsDebugEnabled();
	void LogDebugState(const TCHAR* CreationStatus) const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float BarWidth = 480.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float BarHeight = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float BottomMargin = 28.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor BackdropColor = FLinearColor(0.f, 0.f, 0.f, 0.55f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FVector2D BackdropPadding = FVector2D(48.f, 10.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float BackdropCornerRadius = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float BackdropEdgeFade = 170.f;

	// 배경 그림자를 몇 겹으로 그릴지 (많을수록 위아래가 부드럽게 사라짐)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "1", ClampMax = "24"))
	int32 BackdropSoftLayers = 14;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor TrackColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor FillColor = FLinearColor(0.95f, 0.93f, 0.88f, 0.85f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor TrailColor = FLinearColor(0.95f, 0.93f, 0.88f, 0.30f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor LowStaminaColor = FLinearColor(0.86f, 0.58f, 0.34f, 0.9f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor ExhaustedColor = FLinearColor(0.70f, 0.26f, 0.22f, 0.9f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float ExhaustedTrackAlpha = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float TrailHoldSeconds = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float TrailCatchupSpeed = 1.2f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float FadeInSeconds = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float FullHoldSeconds = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float FullFadeOutSeconds = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float SuppressedFadeOutSeconds = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float LowStaminaThreshold = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float ColorBlendSeconds = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float PulseMinAlpha = 0.65f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float PulseMaxAlpha = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float PulseFrequencyHz = 1.4f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float EdgeFeatherWidth = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float EdgeAlphaMultiplier = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float RegenBuffBrightnessBoost = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float RegenBuffBlendSeconds = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar")
	FLinearColor RegenBuffColor = FLinearColor(0.28f, 0.85f, 0.40f, 0.95f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|StaminaBar", meta = (ClampMin = "0.0"))
	float FillInterpSpeed = 12.f;

private:
	bool IsBellboyChaseActive() const;
	bool IsSuppressed(FString* OutReasons = nullptr) const;
	void StartVisibilityFade(bool bVisible, float Duration);

	TWeakObjectPtr<ALCOPlayerCharacter> StaminaCharacter;
	float TargetPercent = 1.f;
	float PreviousTargetPercent = 1.f;
	float DisplayPercent = 1.f;
	float TrailPercent = 1.f;
	float TrailHoldRemaining = 0.f;
	float FullElapsed = 0.f;
	float VisibilityAlpha = 0.f;
	float FadeStartAlpha = 0.f;
	float FadeElapsed = 0.f;
	float FadeDuration = 0.f;
	float LowColorAlpha = 0.f;
	float ExhaustedColorAlpha = 0.f;
	float RegenBuffAlpha = 0.f;
	float PulsePhase = 0.f;
	bool bWantsVisible = false;
	bool bWasSuppressed = true;
	uint64 TickCount = 0;
	mutable uint64 PaintCount = 0;
};
