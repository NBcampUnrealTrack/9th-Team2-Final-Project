#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOLocationCaptionWidget.generated.h"

class UTextBlock;
class USoundBase;
class UAudioComponent;

// 자막 한 줄 (UI.csv 키)
USTRUCT(BlueprintType)
struct FLCOLocationCaptionLine
{
	GENERATED_BODY()

	// UI.csv 키
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Caption")
	FName TextKey;

	// 켜면 이 줄 뒤에 " - HH:MM:SS" 시계가 붙고 1초마다 올라감
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Caption")
	bool bShowClock = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOLocationCaptionFinished);

// 위치 자막 (장소 / 시간 / 인물을 한 줄씩 타이핑 → 유지 → 사라짐)
// - WBP에서 부모 클래스로 지정하고 Txt_Line1 ~ Txt_Line5 텍스트 블록을 배치 (줄마다 스타일 자유)
// - 줄 순서대로 Txt_Line1, Txt_Line2 ... 에 표시
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOLocationCaptionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 자막 시작. ClockStartSeconds = 시계 시작 시각 (하루 기준 초, 예: 15:20:00 = 55200)
	UFUNCTION(BlueprintCallable, Category = "LCO|Caption")
	void StartCaption(const TArray<FLCOLocationCaptionLine>& InLines, int32 InClockStartSeconds);

	// Keep the typed caption visible until the caller explicitly dismisses it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Caption")
	bool bHoldUntilDismissed = false;

	// Complete remaining text, then fade out and notify OnCaptionFinished once.
	UFUNCTION(BlueprintCallable, Category = "LCO|Caption", meta = (ClampMin = "0.0", Units = "s"))
	void DismissCaption(float FadeSeconds);

	// 사라짐까지 끝났을 때
	UPROPERTY(BlueprintAssignable, Category = "LCO|Caption")
	FOnLCOLocationCaptionFinished OnCaptionFinished;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditAnywhere, Category = "LCO|Caption")
	bool bApplyLetterboxSafeArea = true;

	// 카메라를 들면(뷰파인더) 자막을 숨김 (카메라를 내리면 다시 보임, 타이핑 / 시계는 계속 진행)
	UPROPERTY(EditAnywhere, Category = "LCO|Caption")
	bool bHideWhileCameraEquipped = true;

	// 카메라를 들고 내릴 때 숨김 / 보임 속도 (초당)
	UPROPERTY(EditAnywhere, Category = "LCO|Caption", meta = (ClampMin = "0.1"))
	float CameraHideSpeed = 8.f;

	// 글자 하나가 나타나는 간격
	UPROPERTY(EditAnywhere, Category = "LCO|Caption", meta = (ClampMin = "0.01", Units = "s"))
	float CharInterval = 0.05f;

	// 한 줄이 끝나고 다음 줄까지 간격
	UPROPERTY(EditAnywhere, Category = "LCO|Caption", meta = (ClampMin = "0.0", Units = "s"))
	float LineInterval = 0.4f;

	// 다 나온 뒤 유지 시간
	UPROPERTY(EditAnywhere, Category = "LCO|Caption", meta = (ClampMin = "0.0", Units = "s"))
	float HoldTime = 2.5f;

	// 사라지는 시간
	UPROPERTY(EditAnywhere, Category = "LCO|Caption", meta = (ClampMin = "0.01", Units = "s"))
	float FadeOutTime = 1.f;

	// 글자가 나올 때 타자 소리 (비우면 소리 없음, 공백 제외)
	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound")
	TObjectPtr<USoundBase> TypingSound;

	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound", meta = (ClampMin = "0.0"))
	float TypingVolume = 1.f;

	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound", meta = (ClampMin = "0.1"))
	float TypingPitchMin = 0.95f;

	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound", meta = (ClampMin = "0.1"))
	float TypingPitchMax = 1.05f;

	// 이 간격보다 빨리 재생하지 않음 (소리 겹침 방지)
	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float TypingSoundInterval = 0.05f;

	// 시계가 돌기 시작하면 재생, 캡션이 사라질 때 같이 페이드아웃 (초침 소리 그대로 사용, 짧으면 Looping 체크)
	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound")
	TObjectPtr<USoundBase> ClockSound;

	UPROPERTY(EditAnywhere, Category = "LCO|Caption|Sound", meta = (ClampMin = "0.0"))
	float ClockVolume = 1.f;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Line1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Line2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Line3;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Line4;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Line5;

private:
	void UpdateLetterboxSafeArea(const FGeometry& MyGeometry);
	FMargin AppliedLetterboxPadding = FMargin(0.f);
	bool bHasAppliedLetterboxPadding = false;

	UTextBlock* GetLineText(int32 Index) const;
	FString GetFullLineString(int32 Index) const;
	FString GetClockString() const;

	void TypeNextChar();
	void ResumeTyping();
	void TickClock();
	void StartClock();
	void CompleteTyping();
	void FinishCaption();
	void BeginFadeOut();
	void ClearTimers();
	void PlayTypingSound(TCHAR Character);
	void StopClockSound();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ClockAudio;

	double LastTypingSoundTime = -1.0;

	// 카메라 숨김 정도 (1 = 보임, 0 = 숨김). 페이드아웃(RenderOpacity)과 따로 위젯 색 알파로 곱해짐
	float CameraVisibleAlpha = 1.f;

	// 줄별 문장 (시계 줄은 시계 제외한 앞부분)
	TArray<FString> LineStrings;
	int32 ClockLineIndex = INDEX_NONE;
	int32 ClockSeconds = 0;
	bool bClockRunning = false;

	int32 CurrentLine = 0;
	int32 CurrentChar = 0;

	bool bFadingOut = false;
	bool bCaptionFinished = true;
	float ActiveFadeOutTime = 0.f;
	float FadeAlpha = 1.f;

	FTimerHandle TypeTimerHandle;
	FTimerHandle ClockTimerHandle;
	FTimerHandle HoldTimerHandle;
};
