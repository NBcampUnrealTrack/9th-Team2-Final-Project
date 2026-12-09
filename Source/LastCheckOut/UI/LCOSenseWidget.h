#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOSenseWidget.generated.h"

class ALCOPlayerCharacter;
class ULCOSenseIcon;

/**
 * 직감 HUD (WBP_SenseHUD의 부모)
 * 평소에는 숨어 있다가 직감 관련 일이 있을 때만 왼쪽 아래 눈 아이콘이 잠깐 나타남
 *   - Tab 꾹 누르는 동안 : 감긴 눈이 진행도만큼 천천히 뜸
 *   - 사용 (횟수 소모)  : 눈을 완전히 뜨고 OpenHoldTime(1.25초) 동안 뜨고 있다가 EyeCloseTime(1초)에 걸쳐 감김
 *                         주변에 단서가 있으면 파문 3번 (0.3초 간격), 없으면 약한 파문 1번
 *   - 횟수 회복         : 약한 파문 1번
 *   - 쓸 수 없는데 누름  : (횟수 0 / 스태미나 부족) 아이콘이 붉게 물들며 좌우로 살짝 떨림
 * 디자이너 위젯 이름
 *   SenseIcon (선택) : LCOSenseIcon - 눈 / 파문 / 점을 그리는 칸. 위치와 크기는 디자이너에서 조절
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOSenseWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void BindToCharacter(ALCOPlayerCharacter* Character);
	void UnbindFromCharacter();

	// LCOSenseUISubsystem에서 Tab 입력 시 호출
	void NotifySenseInputStarted();
	void NotifySenseInputReleased();
	void RefreshHoldState();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	// Tab을 눌렀지만 쓸 수 없을 때 (bNoCharges = true: 횟수 0, false: 스태미나 부족). BP 추가 연출용 (사운드 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Sense")
	void BP_OnSenseDenied(bool bNoCharges);

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<ULCOSenseIcon> SenseIcon;

	// 마지막 변화 후 아이콘이 보이는 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0"))
	float VisibleDuration = 2.5f;

	// 나타나기 / 사라지기 속도 (초당 불투명도 변화)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.1"))
	float FadeSpeed = 4.f;

	// 사용 성공 후 눈을 완전히 뜨고 있는 시간 (그 뒤 천천히 감김)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0"))
	float OpenHoldTime = 1.25f;

	// 누르는 동안 눈이 뜨이는 최대 정도 (사용 성공 시 1까지)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HoldMaxOpen = 0.6f;

	// 눈 뜨는 속도 (초당 변화량, 6이면 약 0.17초에 완전히 뜸)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.1"))
	float EyeOpenSpeed = 6.f;

	// 완전히 뜬 눈이 다 감길 때까지 걸리는 시간(초). 끝으로 갈수록 느려지며 스르르 감김
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.05"))
	float EyeCloseTime = 1.f;

	// 사용 성공 파문 수 / 간격
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "1"))
	int32 UseRippleCount = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0"))
	float UseRippleInterval = 0.3f;

	// 횟수 회복 파문 세기 (사용 파문 = 1)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChargeRippleStrength = 0.55f;

	// 쓸 수 없을 때 붉은 빛 + 떨림 시간 / 붉어지는 횟수
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "0.05"))
	float DeniedFlashDuration = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "1"))
	int32 DeniedFlashCount = 1;

	// 떨림 세기(픽셀) / 빠르기(초당 왕복 횟수). 시간이 지날수록 약해짐
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "0.0"))
	float DeniedShakeAmplitude = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Sense|Denied", meta = (ClampMin = "1.0"))
	float DeniedShakeFrequency = 14.f;

private:
	UFUNCTION()
	void HandleSenseChargesChanged(int32 CurrentCharges, int32 MaxCharges);

	UFUNCTION()
	void HandleSenseUsed(bool bSuccess);

	UFUNCTION()
	void HandleSenseDenied(bool bNoCharges);

	// 아이콘을 보이고 VisibleDuration 동안 유지
	void KeepVisible(float ExtraTime = 0.f);
	void SyncChargesFromCharacter();

	TWeakObjectPtr<ALCOPlayerCharacter> BoundCharacter;

	float VisibleRemaining = 0.f;
	float VisibleAlpha = 0.f;
	float EyeOpen = 0.f;
	float CloseStartOpen = 0.f;
	float CloseProgress = 0.f;
	float EffectRemaining = 0.f;
	float DeniedElapsed = -1.f;
	bool bHolding = false;
	bool bHadPhotoMarkers = false;

	int32 CurrentCharges = 0;
	int32 MaxCharges = 0;
	int32 LastKnownCharges = INDEX_NONE;

	// 예약된 파문 (남은 시작 시간, 세기)
	TArray<TPair<float, float>> PendingRipples;
};

/**
 * 직감 아이콘 그리기 (텍스처 없이 선으로)
 * 감긴 눈 ↔ 뜬 눈, 퍼지는 파문, 아래 횟수 점
 * 위젯 크기 기준으로 그림 (가운데 = 눈 중심, 아래쪽 = 점)
 */
UCLASS()
class LASTCHECKOUT_API ULCOSenseIcon : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetEyeState(float InOpen, float InAlpha);
	void SetCharges(int32 InCurrent, int32 InMax, float InDeniedFlash);
	void AddRipple(float Strength);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon")
	FLinearColor EyeColor = FLinearColor(0.92f, 0.88f, 0.8f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon")
	FLinearColor IrisColor = FLinearColor(0.95f, 0.78f, 0.45f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon")
	FLinearColor RippleColor = FLinearColor(1.f, 0.88f, 0.62f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon")
	FLinearColor DotColor = FLinearColor(0.92f, 0.88f, 0.8f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon")
	FLinearColor DeniedColor = FLinearColor(1.f, 0.12f, 0.08f, 1.f);

	// 쓸 수 없을 때 눈이 붉게 물드는 최대 정도 (1 = DeniedColor 그대로)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DeniedEyeTint = 0.75f;

	// 눈 가로 반폭 (위젯 짧은 변 대비 비율)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float EyeHalfWidthRatio = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "0.5"))
	float LineThickness = 2.f;

	// 파문 하나가 퍼지는 시간 / 최대 크기 (눈 반폭 배율)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "0.1"))
	float RippleDuration = 1.5f;

	// 뜬 눈 둘레 톱니 수
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "8"))
	int32 BurstTeeth = 24;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Sense|Icon", meta = (ClampMin = "1.0"))
	float RippleMaxScale = 3.f;

private:
	void DrawCircle(FPaintContext& Context, const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness) const;
	void DrawDisk(FPaintContext& Context, const FVector2D& Center, float Radius, const FLinearColor& Color) const;

	float Open = 0.f;
	float Alpha = 0.f;
	int32 Current = 0;
	int32 Max = 0;
	float DeniedFlash = 0.f;

	// 파문 (경과 시간, 세기)
	TArray<TPair<float, float>> Ripples;
};
