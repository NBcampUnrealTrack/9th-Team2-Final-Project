#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "LCOCameraUIWidget.generated.h"

class UImage;
class UTextBlock;
class UWidget;
class UCanvasPanel;
class USizeBox;
class USoundBase;
class UAudioComponent;

// 촬영 순간 화면 연출
UENUM(BlueprintType)
enum class ELCOCameraFlashStyle : uint8
{
	Flash         UMETA(DisplayName = "플래시 (하얗게 번쩍)"),
	Blackout      UMETA(DisplayName = "블랙아웃 (셔터 닫힘)"),
	ShutterFlash  UMETA(DisplayName = "셔터 + 플래시 (짧게 검게 닫힌 뒤 번쩍)"),
};

/**
 * 카메라 촬영 UI 베이스 (뷰파인더 + 촬영 연출 + 실패 문구)
 * - 디자인은 WBP_CameraUI(부모 클래스 = 이 클래스)에서 진행
 * - 생성/바인딩은 LCOCameraUISubsystem이 자동으로 처리 (DefaultGame.ini에 클래스 경로 지정)
 * - 촬영 성공 결과는 "수첩에 기록됨" 사진 알림(LCONotificationSubsystem)으로 표시 (사진 팝업 없음)
 * - 촬영 모드(Q 휠에서 카메라를 든 상태)일 때 CameraModePanel(뷰파인더) 표시
 * - 촬영 모드 중 인벤토리 / 수첩 / 대화 / 상자 / 일시정지 등 UI가 열리면 카메라를 자동으로 내림
 * - 촬영 모드 중에는 이미 찍은 곳을 조준하면 Txt_AimState("이미 찍은 곳")를 표시
 *
 * [뷰파인더 연출 - 2026-11-25 시안]
 *   찍을 수 있는 단서를 조준하면(LCOCameraCaptureComponent::GetAimState == Capturable)
 *   스플릿 초점선(Img_FocusTop / Img_FocusBottom)이 맞물리고, 꺾쇠(Img_Corner_*)가 밝아지며 살짝 좁혀지고,
 *   오른쪽 노출계 바늘(Img_Needle)이 가운데로 옴
 *   촬영 후 왼쪽 아래 "필름 감는 중" 원형 눈금 게이지(FilmWindPanel / Canvas_WindTicks, 눈금은 C++에서 생성)
 *   촬영 순간 플래시 / 블랙아웃 / 셔터+플래시 (Img_Flash 흰색, Img_Shutter 검은색 전체 화면)
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOCameraUIWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCOCameraUIWidget(const FObjectInitializer& ObjectInitializer);

	// ---------- 실패 문구 ----------

	// 촬영 실패 시 호출. FailMessageKeys에서 UI.csv 키를 찾아 표시 (키가 None이면 표시 안 함)
	UFUNCTION(BlueprintCallable, Category = "LCO|CameraUI")
	void ShowCaptureFailed(ELCOCameraCaptureResult Result);

	// 임의 문구 표시 (MessageDisplayTime 후 자동으로 사라짐)
	UFUNCTION(BlueprintCallable, Category = "LCO|CameraUI")
	void ShowMessage(const FText& Message);

	UFUNCTION(BlueprintCallable, Category = "LCO|CameraUI")
	void HideMessage();

	// ---------- 촬영 모드 (카메라 들기 / 맨손) ----------

	UFUNCTION(BlueprintCallable, Category = "LCO|CameraUI")
	void SetCameraMode(bool bEquipped);

	UFUNCTION(BlueprintPure, Category = "LCO|CameraUI")
	bool IsCameraMode() const { return bCameraMode; }
	bool IsCaptureFlashPlaying() const { return bFlashPlaying; }

	// 줌 소리 재생 (뷰파인더에 들어갈 때 카메라 UI 서브시스템이 호출)
	void PlayZoomSound();

	// 이미 찍은 곳을 조준 중인지 (촬영 모드가 아니면 false)
	UFUNCTION(BlueprintPure, Category = "LCO|CameraUI")
	bool IsAimingAtCapturedTarget() const { return bAimingAtCapturedTarget; }

	// ---------- 촬영 연출 ----------

	// 셔터 연출 재생. bSuccess면 "필름 감는 중" 게이지 시작 + 사진 밝기에 맞춘 플래시 세기
	UFUNCTION(BlueprintCallable, Category = "LCO|CameraUI")
	void PlayCaptureFlash(bool bSuccess);

	// 지금 초점이 맞물려 있는 정도 (0 = 풀림, 1 = 맞물림)
	UFUNCTION(BlueprintPure, Category = "LCO|CameraUI")
	float GetFocusAlpha() const { return FocusAlpha; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 촬영 모드 중 UI가 열렸는지 감시 → 열리면 카메라 내리기
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ---------- BP 연출용 이벤트 (선택 구현: 페이드 애니메이션 등) ----------

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CameraUI")
	void BP_OnMessageShown(const FText& Message);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CameraUI")
	void BP_OnMessageHidden();

	// 카메라 들기 / 내리기 (뷰파인더 페이드, 셔터 사운드 준비 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CameraUI")
	void BP_OnCameraModeChanged(bool bEquipped);

	// 이미 찍은 곳을 조준하기 시작 / 벗어남 (연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CameraUI")
	void BP_OnAimingAtCapturedTargetChanged(bool bAimingAtCaptured);

	// 찍을 수 있는 단서에 초점이 맞물림 / 풀림 (초점 소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|CameraUI")
	void BP_OnFocusLockChanged(bool bLocked);

	// ---------- 뷰파인더 연출 설정 ----------

	// 초점이 맞물리는 / 풀리는 속도 (초당 0→1)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder", meta = (ClampMin = "0.1"))
	float FocusLockSpeed = 5.f;

	// 초점이 풀렸을 때 스플릿 초점선이 좌우로 어긋나는 거리(px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder")
	float FocusSplitOffset = 10.f;

	// 맞물렸을 때 꺾쇠가 안쪽으로 좁혀지는 거리(px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder")
	float CornerTightenOffset = 10.f;

	// 초점이 풀렸을 때 꺾쇠 / 초점 링 투명도
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnfocusedOpacity = 0.55f;

	// 초점이 풀렸을 때 노출계 바늘이 가운데에서 내려가 있는 거리(px, +면 아래)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder")
	float NeedleRestOffset = 38.f;

	// 초점이 풀렸을 때 바늘 흔들림 크기(px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder")
	float NeedleWobble = 3.f;

	// 뷰파인더 창 비율 (가로 / 세로). 화면이 이보다 넓으면 양옆을 검은 기둥(SizeBox_PillarL / R)으로 가림
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Viewfinder", meta = (ClampMin = "1.0", ClampMax = "3.0"))
	float ViewfinderAspect = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Layout", meta = (ClampMin = "0.0"))
	float LayoutSafePadding = 32.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Layout", meta = (ClampMin = "0.0"))
	float LayoutMinGap = 16.f;

	// ---------- 필름 감는 중 게이지 ----------

	// Responsive groups use Canvas_CameraHUD inside a SafeZone; spacing is recomputed on resize.
	// External HUD notifications are temporarily anchored to the safe left column while equipped.
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Notification")
	bool bMoveNotificationsWithViewfinder = true;

	// 알림 목록을 찾을 HUD 위젯 / 패널 이름 (LCONotificationSubsystem 설정과 같게)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Notification")
	FName NotificationHudName = TEXT("WBP_HUD");

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Notification")
	FName NotificationContainerName = TEXT("VerticalBox_PhotoNotifications");

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind", meta = (ClampMin = "4", ClampMax = "48"))
	int32 WindTickCount = 12;

	// 눈금이 놓이는 원 반지름(px). Canvas_WindTicks 크기는 (반지름 + 눈금 길이) x 2 권장
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind")
	float WindTickRadius = 17.f;

	// 눈금 1개 크기 (가로 x 세로 px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind")
	FVector2D WindTickSize = FVector2D(2.f, 7.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind")
	FLinearColor WindTickColor = FLinearColor::White;

	// 아직 안 감긴 눈금 투명도
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindTickDimOpacity = 0.2f;

	// 게이지 회전 속도(도/초)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind")
	float WindRotateSpeed = 120.f;

	// "필름 감는 중" 문구 UI.csv 키
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|FilmWind")
	FName FilmWindTextKey = TEXT("CAMERA_FILM_WINDING");

	// ---------- 촬영 순간 연출 ----------

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash")
	ELCOCameraFlashStyle FlashStyle = ELCOCameraFlashStyle::ShutterFlash;

	// 플래시 최대 불투명도 (사진이 밝은 곳)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlashOpacity = 0.9f;

	// 플래시 최대 불투명도 (사진 평균 밝기가 DarkLuminanceThreshold보다 어두운 곳)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlashDarkOpacity = 0.7f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DarkLuminanceThreshold = 0.2f;

	// 플래시 / 블랙아웃이 빠지는 시간(초)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash", meta = (ClampMin = "0.05"))
	float FlashFadeTime = 0.45f;

	// 셔터가 검게 닫혀 있는 시간(초) (블랙아웃 / 셔터+플래시)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash", meta = (ClampMin = "0.0"))
	float ShutterCloseTime = 0.06f;

	// 대상 없음 / 이미 찍은 곳에서 셔터를 눌러도 연출할지 (필름 감는 중 게이지는 성공 때만)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Flash")
	bool bFlashOnFailedShot = true;

	// ---------- 소리 (비워 두면 재생 안 함, 일시정지 중에도 들리는 UI 소리) ----------

	// 셔터 소리 (촬영 순간 연출과 같이 재생. bFlashOnFailedShot이면 실패 샷에도)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound")
	TObjectPtr<USoundBase> ShutterSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float ShutterVolume = 1.f;

	// 필름 감는 소리 (촬영 성공 시 게이지와 함께 시작, 게이지가 끝나면 페이드아웃)
	// 짧은 소리면 사운드 에셋에서 Looping 체크, 쿨타임 길이에 맞춘 소리면 그대로
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound")
	TObjectPtr<USoundBase> FilmWindSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FilmWindVolume = 1.f;

	// 필름 감기가 끝날 때 소리 페이드아웃 시간(초)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FilmWindFadeOutTime = 0.2f;

	// 줌 소리 (뷰파인더에 들어갈 때, UI 소리). 기본: SFX_Camera_Zoom. 비워 두면 재생 안 함
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound")
	TSoftObjectPtr<USoundBase> ZoomSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float ZoomVolume = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound")
	TSoftObjectPtr<USoundBase> FocusLockSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FocusLockVolume = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.01"))
	float FocusLockPitch = 1.1f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FocusLockPlayTime = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FocusLockFadeOutTime = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FocusUnlockFadeOutTime = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI|Sound", meta = (ClampMin = "0.0"))
	float FocusLockRetriggerCooldown = 0.35f;

	// ---------- 설정값 (WBP 클래스 디폴트에서 조절) ----------

	// 실패 문구 표시 시간(초)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI", meta = (ClampMin = "0.1"))
	float MessageDisplayTime = 2.f;

	// true면 촬영 실패 문구를 카메라 UI 대신 주인공 독백 UI(LCOMonologueSubsystem)로 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Camera")
	bool bUseMonologueForMessages = true;

	// 실패 사유 → UI.csv 키. 값을 None으로 두면 그 사유는 문구 없이 무시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI")
	TMap<ELCOCameraCaptureResult, FName> FailMessageKeys;

	// 조준 확인 간격(초). 라인 트레이스 1번이라 가볍지만 매 프레임은 필요 없음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI", meta = (ClampMin = "0.0"))
	float AimCheckInterval = 0.1f;

	// 이미 찍은 곳을 조준할 때 Txt_AimState에 표시할 UI.csv 키 (None이면 표시 안 함)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|CameraUI")
	FName AlreadyCapturedTextKey = TEXT("CAMERA_AIM_ALREADY_CAPTURED");

	// ---------- 바인딩 위젯 (WBP에서 같은 이름으로 생성) ----------

	// 실패 문구 텍스트
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_CaptureMessage;

	// 실패 문구 배경 패널 - 없으면 Txt_CaptureMessage만 보이기/숨기기
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> MessagePanel;

	// 촬영 모드 뷰파인더 (프레임 테두리, 조준점 등) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CameraModePanel;

	// Put this canvas inside a SafeZone. Each layout group must be a direct canvas child.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Canvas_CameraHUD;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ViewfinderFrame;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ZoomGaugePanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyHintsPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CaptionPanel;

	// "이미 찍은 곳" 문구 (이미 찍은 촬영 지점을 조준할 때만 표시) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_AimState;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_HintClose;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

	// [뷰파인더] 스플릿 초점선 위 / 아래 반쪽 (풀리면 좌우로 어긋남)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_FocusTop;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_FocusBottom;

	// [뷰파인더] 초점 원 + 마이크로프리즘 링 (맞물리면 밝아짐)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusRing;

	// [뷰파인더] 모서리 꺾쇠
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Corner_TL;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Corner_TR;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Corner_BR;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Corner_BL;

	// [뷰파인더] 오른쪽 노출계 바늘 (맞물리면 가운데)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Needle;

	// [뷰파인더] 양옆 검은 기둥 (폭은 C++이 ViewfinderAspect로 계산)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USizeBox> SizeBox_PillarL;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USizeBox> SizeBox_PillarR;

	// [필름 감는 중] 게이지 전체 (왼쪽 아래, 루트 캔버스 자식)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FilmWindPanel;

	// [필름 감는 중] 눈금이 생성될 캔버스 (비워 두면 C++이 WindTickCount개 눈금을 원형으로 만듦, 이 캔버스가 회전)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Canvas_WindTicks;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_FilmWind;

	// [촬영 순간] 전체 화면 흰색 / 검은색
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Flash;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Shutter;

private:
	void RefreshKeyHints();

	// 닫기 힌트 옆에 줌 힌트 (키보드: 휠 / 패드: 십자키 ↑↓) - C++에서 생성
	void BuildZoomHint();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Keycap_Zoom;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_HintZoom;

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	void SetMessagePanelVisible(bool bVisible);
	FText GetUIText(FName Key) const;

	ULCOCameraCaptureComponent* GetCaptureComponent() const;
	void UpdateAimState(float DeltaTime);
	void ApplyAimState(bool bAimingAtCaptured, bool bForce);
	void ResetAimDisplay();

	void BuildWindTicks();
	void UpdateFocusVisual(float DeltaTime);
	void UpdateFilmWind(float DeltaTime);
	void UpdateFlash(float DeltaTime);
	void SetWidgetOpacity(UWidget* Widget, float Opacity) const;
	void UpdateViewfinderLayout(const FVector2D& ViewSize);
	void RestoreNotificationLayout();

	float PillarWidth = 0.f;

	// 필름 감는 소리 (재생 중인 것)
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FilmWindAudio;

	void StartFilmWindSound();
	void StopFilmWindSound(float FadeTime);

	void StartFocusLockSound();
	void StopFocusLockSound(float FadeTime);
	void FadeOutFocusLockSound();

	TWeakObjectPtr<UAudioComponent> FocusLockAudio;
	FTimerHandle FocusLockFadeOutTimerHandle;
	double LastFocusLockStartTime = -1.0;
	bool bFocusLockFadingOut = false;

	// Original external HUD placement, restored when leaving camera mode or removing the UI.
	TOptional<FAnchorData> NotificationOriginalLayout;
	bool bNotificationOriginalAutoSize = false;
	FVector2D NotificationOriginalScale = FVector2D(1.f, 1.f);
	FVector2D NotificationOriginalPivot = FVector2D::ZeroVector;

	// HUD 알림 목록 (찾을 때까지 1초마다 다시 시도)
	TWeakObjectPtr<UWidget> NotificationContainer;
	float NotificationSearchCooldown = 0.f;

	FTimerHandle MessageTimerHandle;

	bool bCameraMode = false;
	bool bAimingAtCapturedTarget = false;
	float AimCheckElapsed = 0.f;

	// 뷰파인더
	ELCOCameraAimState CurrentAimState = ELCOCameraAimState::None;
	float FocusAlpha = 0.f;
	float NeedleTime = 0.f;
	bool bFocusLocked = false;

	// 필름 감는 중
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> WindTicks;
	bool bWinding = false;
	float WindAngle = 0.f;
	float WindPanelOpacity = 0.f;

	// 촬영 순간
	bool bFlashPlaying = false;
	bool bFlashUsesWhite = true;
	bool bFlashUsesShutter = false;
	float FlashTime = 0.f;
	float FlashPeak = 0.9f;
};
