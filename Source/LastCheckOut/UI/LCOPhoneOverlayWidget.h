#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOPhoneOverlayWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UTextBlock;
class UWidget;
struct FKey;

// 전화 튜토리얼 카드에 들어가는 흰 선 픽토그램 종류 (텍스처 없이 코드로 그림)
enum class ELCOTutorialPicto : uint8
{
	None,
	Handset,		// 헤더 "선배와 통화 중" (깜빡이는 점 + 수화기)
	Next,			// 스텝 사이 화살표
	PageDots,		// 푸터 페이지 점
	HoldRing,		// 푸터 F 홀드 원형 게이지
	CameraWheel,	// Q 휠에서 카메라 선택
	CameraAim,		// 초점선 맞물림
	CameraShot,		// 촬영 → 폴라로이드
	SenseHold,		// Tab 홀드: 게이지가 차는 동안 눈이 서서히 뜨임
	SenseActive,	// 뜬 눈 + 파형
	SenseCharges,	// 사용 횟수 회복 + 스태미나
	NotebookOpen,	// 닫힌 수첩
	NotebookRecord,	// 펼친 수첩 + 탭
	NotebookCombine,	// 두 카드를 실로 연결
	FlashlightBeam,
	UVTrace,
	SavePhone,
	MoveWalk,		// 위에서 본 사람 + 사방으로 움직이는 화살표
	MoveSprint,		// 앞으로 달리는 화살표 + 속도선 + 줄어드는 스태미나
	MoveLook,		// 위에서 본 사람 + 좌우로 훑는 시야 부채꼴
	MoveCrouch		// 아래로 내려가는 꺾쇠 + 바닥의 작은 물건
};

/**
 * 전화 튜토리얼용 픽토그램 위젯
 * - 120 x 120 단위 좌표(시안 SVG와 동일)로 그린 뒤 위젯 크기에 맞춰 확대
 * - 원형 칸(Tile) 픽토그램은 168 단위 원 안에 120 단위 그림을 가운데 배치
 */
UCLASS()
class LASTCHECKOUT_API ULCOTutorialPictogram : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetPicto(ELCOTutorialPicto InPicto) { Picto = InPicto; }
	void SetProgress(float InProgress) { Progress = FMath::Clamp(InProgress, 0.f, 1.f); }
	void SetPageInfo(int32 InIndex, int32 InCount) { PageIndex = InIndex; PageCount = InCount; }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	ELCOTutorialPicto Picto = ELCOTutorialPicto::None;
	float Time = 0.f;
	float Progress = 0.f;
	int32 PageIndex = 0;
	int32 PageCount = 0;
};

// Asset-free viewport layer: below dialogue for fades, above it for tutorial cards.
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOPhoneOverlayWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 보고 전화 페이드용 검은 화면
	void ConfigureFade();
	void BeginFadeToBlack(float Duration);
	void ShowSaveSuccess(bool bKeepBlackAfterNotice);
	static constexpr float SaveSuccessDuration = 1.65f;

	// 튜토리얼 카드: Camera / Sense / Notebook
	// bPhoneCall: 선배 통화 중 카드면 헤더에 "선배와 통화 중" 표시 (단독 팝업이면 false)
	void ConfigureTutorial(FName TutorialId, bool bPhoneCall = true);
	void BeginTutorialFadeOut();
	bool IsTutorialInputReady() const { return TutorialFadeState == ETutorialFadeState::Ready; }
	bool IsTutorialFadeOutFinished() const { return TutorialFadeState == ETutorialFadeState::Finished; }

	UPROPERTY(Config, EditAnywhere, Category = "LCO|Tutorial", meta = (ClampMin = "0", Units = "s"))
	float TutorialFadeInSeconds = 0.4f;
	UPROPERTY(Config, EditAnywhere, Category = "LCO|Tutorial", meta = (ClampMin = "0", Units = "s"))
	float TutorialFadeOutSeconds = 0.25f;

	// 단독 팝업용: 카드가 직접 F 홀드 입력을 받아 닫힘 (게임 일시정지 + UI 입력 모드는 LCOTutorialSubsystem이 처리)
	// bWaitRelease: 열릴 때 F를 누르고 있었으면 한 번 뗀 뒤부터 홀드 인정
	void BeginStandaloneHold(float InHoldSeconds, bool bWaitRelease, FSimpleDelegate InOnHoldComplete, bool bFinishOnRelease = false);

	// F 홀드 진행도 (0~1)
	void SetHoldProgress(float Progress);

	void SetFadeOpacity(float Opacity);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
private:
	enum class ETutorialFadeState : uint8 { Inactive, FadingIn, Ready, FadingOut, Finished };
	ETutorialFadeState TutorialFadeState = ETutorialFadeState::Inactive;
	float TutorialFadeElapsed = 0.f;
	float BackdropFadeDuration = 0.f;
	float BackdropFadeElapsed = 0.f;
	float SaveSuccessElapsed = 0.f;
	bool bKeepBlackAfterSaveNotice = false;
	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> SaveBadge;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SaveCheck;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SaveLabel;
	float TutorialFadeOutStartOpacity = 1.f;
	void UpdateTutorialFade(float DeltaTime);

	FText ResolveUIText(const TCHAR* Key, const FText& Fallback) const;
	FText ResolveKeyText(FName MappingName, const FKey& DefaultKey) const;

	UTextBlock* MakeText(const FText& Text, const UObject* FontObject, float Size, float Alpha);
	UWidget* MakeKeyCap(const FText& Label);
	UWidget* MakeDivider();
	UWidget* MakeStep(int32 Number, ELCOTutorialPicto Picto, const TArray<UWidget*>& KeyRow, const FText& Caption, const FText& Sub);

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Background;

	UPROPERTY(Transient)
	TObjectPtr<ULCOTutorialPictogram> HoldRing;

	UPROPERTY(Transient)
	TObjectPtr<UObject> FontTitle;

	UPROPERTY(Transient)
	TObjectPtr<UObject> FontBody;

	UPROPERTY(Transient)
	TObjectPtr<UObject> FontPen;

	// 단독 팝업 F 홀드 상태
	bool bStandalone = false;
	bool bStandaloneWaitRelease = false;
	bool bStandaloneHolding = false;
	bool bStandaloneDone = false;
	bool bStandaloneFinishOnRelease = false;
	float StandaloneHoldSeconds = 0.7f;
	float StandaloneHeldSeconds = 0.f;
	FSimpleDelegate OnStandaloneHoldComplete;
};
