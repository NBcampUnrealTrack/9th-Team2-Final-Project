#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOTeamIntroWidget.generated.h"

class IInputProcessor;
class UImage;
class USoundBase;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLCOTeamIntroFinished);

UCLASS(Abstract)
class LASTCHECKOUT_API ULCOTeamIntroWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Real-time deadline lets the menu avoid overlapping a skipped one-shot sound.
	double GetLogoSoundEndTime() const { return LogoSoundEndTime; }

	// Menu input and focus resume when the intro ends, before the reveal completes.
	bool HasFinishedIntro() const { return bFinished; }
	void RequestSkip(FName InputSource);

	UPROPERTY(BlueprintAssignable, Category = "LCO|TeamIntro")
	FLCOTeamIntroFinished OnIntroFinished;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharacterEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Img_Background;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Img_Logo;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_TeamName;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Img_FadeBlack;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro")
	TObjectPtr<USoundBase> LogoSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float LogoSoundVolume = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float InitialWhiteHold = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float StartDelayAfterLoading = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float LogoPopDuration = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float NameDelay = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float NameFadeDuration = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float HoldDuration = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float FadeOutDuration = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float SkipFadeOutDuration = 0.4f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|TeamIntro", meta = (ClampMin = "0.0"))
	float RevealDuration = 0.7f;

private:
	static constexpr float MaxStepDelta = 0.1f; // 0.1s cap: ignores long hitches but keeps real-time pace at low FPS

	void BeginFadeOut(float Duration);
	void UpdateFadeOut(float DeltaTime);
	void UnregisterSkipInput();
	void FinishIntro();
	void UpdateReveal(float DeltaTime);

	TSharedPtr<IInputProcessor> SkipInputProcessor;
	bool bSkipRequested = false;
	double FadeStartRealTime = 0.0;
	bool bTimelineStarted = false;
	double LoadingClearTime = -1.0;
	int32 StableFramesAfterLoading = 0;
	float ElapsedTime = 0.f;
	double LogoSoundEndTime = 0.0;
	float FadeElapsedTime = 0.f;
	float ActiveFadeDuration = 0.f;
	float RevealElapsedTime = 0.f;
	bool bRevealing = false;
	bool bLogoSoundPlayed = false;
	bool bFadingOut = false;
	bool bFinished = false;
};
