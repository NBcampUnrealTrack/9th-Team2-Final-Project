#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "LCOMainMenuWidget.generated.h"

struct FStreamableHandle;
class IInputProcessor;
class ULCOTeamIntroWidget;
class ULCOEndingRouteWidget;
class UAudioComponent;
class UButton;
class UImage;
class UPanelWidget;
class USoundBase;
class UTextBlock;
class UWidget;
class UWidgetAnimation;
enum class ELCOGameStartMode : uint8;

/**
 * 메인 메뉴 위젯 베이스 (로직 담당)
 * - 디자인은 WBP_MainMenu(부모 클래스 = 이 클래스)에서 진행
 * - WBP 안의 위젯 이름이 아래 BindWidget 변수명과 정확히 같아야 자동 연결됨
 * - 상태 2개: 타이틀(TitleContent, 아무 입력 대기) → 메뉴(MenuContent)
 *   이번 실행에서 타이틀을 이미 지났으면(게임 → 메인 메뉴 복귀) 바로 메뉴 상태
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 설정 패널 열기/닫기 (BP에서도 호출 가능)
	UFUNCTION(BlueprintCallable, Category = "LCO|MainMenu")
	void OpenSettings();

	UFUNCTION(BlueprintCallable, Category = "LCO|MainMenu")
	void CloseSettings();

	// 이어하기 가능 여부 (세이브 슬롯 존재 여부)
	UFUNCTION(BlueprintPure, Category = "LCO|MainMenu")
	bool CanContinue() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 설정창이 SettingsHost 안에 있을 때 설정창에서 처리되지 않은 Esc가 여기까지 올라옴 → 설정창 닫기
	// (키 설정 줄이 키 입력 대기 중이면 KeySelector가 Esc를 먼저 받으므로 여기로 오지 않음)
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 타이틀 상태: 마우스 클릭도 "아무 입력"
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 코드 연출 (깜빡임 / 타이틀→메뉴 / 배경 확대). 위젯이 보이는 동안만 불림, 할 일이 없으면 바로 끝
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ---------- BP 연출용 이벤트 (선택 구현) ----------

	// 레벨 이동 직전 호출 (페이드아웃 애니메이션 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|MainMenu")
	void BP_OnStartTransition();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|MainMenu")
	void BP_OnSettingsOpened();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|MainMenu")
	void BP_OnSettingsClosed();

	// ---------- 설정값 (WBP 클래스 디폴트에서 지정) ----------
	
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu")
	TSoftObjectPtr<UWorld> GameLevel;
	
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu")
	TSoftObjectPtr<UWorld> NewGameLevel;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|TeamIntro")
	TSubclassOf<ULCOTeamIntroWidget> TeamIntroWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|TeamIntro")
	bool bPlayTeamIntroInEditor = true;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|BGM")
	TSoftObjectPtr<USoundBase> MenuBGM = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/BGM/BGM_MainMenu_SafeSpace_Loop.BGM_MainMenu_SafeSpace_Loop")));

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|BGM", meta = (ClampMin = "0.0"))
	float MenuBGMVolume = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|BGM", meta = (ClampMin = "0.0", Units = "s"))
	float MenuBGMFadeInSeconds = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|BGM", meta = (ClampMin = "0.0", Units = "s"))
	float MenuBGMFadeOutSeconds = 1.0f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MenuBGMComponent;
	
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu")
	FString SaveSlotName = TEXT("LCO_Save_0");

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu")
	TSubclassOf<UUserWidget> SettingsWidgetClass;

	// 타이틀에서 아무 입력을 받았을 때 소리 (비우면 없음, SCue_UI_Select 권장)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title")
	TObjectPtr<USoundBase> TitleConfirmSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title|Sound", meta = (ClampMin = "0.0"))
	float TitleConfirmVolume = 0.5f;

	// 새 게임 / 이어하기 전환음. 비워 두면 TitleConfirmSound를 사용한다.
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Start|Sound")
	TObjectPtr<USoundBase> StartGameConfirmSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Start|Sound", meta = (ClampMin = "0.0"))
	float StartGameConfirmVolume = 0.5f;

	// 클릭음을 들을 최소 시간. UI 전환은 즉시 시작하고 맵 열기만 이 시간만큼 늦춘다.
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Start|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float StartGameTravelDelay = 0.15f;

	// ---------- 타이틀 연출 값 (같은 이름의 UMG 애니메이션이 없을 때 C++이 이 값으로 처리) ----------
	// 타이틀과 메뉴는 같은 배경 (덮개·블러 변화 없음)

	// "아무 키나 누르세요" 깜빡임: 한 주기(초), 최대 / 최소 불투명도 (사인 곡선)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0.1"))
	float PressAnyKeyPulsePeriod = 2.8f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0", ClampMax = "1"))
	float PressAnyKeyMaxOpacity = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0", ClampMax = "1"))
	float PressAnyKeyMinOpacity = 0.2f;

	// 아무 키 → 타이틀 페이드아웃 시간, 이어서 메뉴 페이드인 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0.01"))
	float TitleOutDuration = 0.4f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0.01"))
	float MenuInDuration = 0.4f;

	// 배경 확대: 한 방향 시간(초)과 최대 배율 (왕복 반복, 타이틀·메뉴 모두)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "0.1"))
	float BackgroundZoomDuration = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MainMenu|Title", meta = (ClampMin = "1"))
	float BackgroundZoomScale = 1.05f;

	// ---------- 바인딩 위젯 (WBP에서 같은 이름으로 생성) ----------

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_NewGame;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Continue;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Settings;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Quit;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_Start;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_Continue;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_Settings;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_Quit;

	// 메인 버튼들을 감싸는 패널 (설정 열 때 숨김) - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> MenuPanel;

	// 설정 패널 - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SettingsPanel;

	// 설정 패널 안의 뒤로가기 버튼 - 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_SettingsBack;

	// SettingsWidgetClass로 만든 설정창을 붙일 패널 (Overlay / CanvasPanel, 화면 전체 크기 권장)
	// 있으면 설정창이 메인 메뉴의 자식이 되어 Esc가 NativeOnKeyDown으로 전달됨. 없으면 기존처럼 뷰포트에 표시
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SettingsHost;

	// ---------- 타이틀 / 메뉴 상태 (전부 선택사항) ----------

	// 타이틀 묶음 (로고 + 아무 키나 누르세요 + 저작권)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> TitleContent;

	// 메뉴 묶음 (MenuButtons + 키 안내). 기존 WBP의 MenuContent
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> MenuContent;

	// 분리 로고. 이미지가 비어 있으면 숨김 (분리 로고 PNG가 오면 지정)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Logo;

	// 배경 이미지 (확대 연출 대상). 기존 Image_67
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Background;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_PressAnyKey;

	// 키 안내 라벨 ([Enter] 선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Select;

	// ---------- 애니메이션 (WBP에서 같은 이름으로 만들면 연결, 없으면 즉시 전환) ----------

	// 타이틀 0.4초 페이드아웃
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_TitleOut;

	// 메뉴 0.4초 페이드인
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_MenuIn;

	// "아무 키나 누르세요" 깜빡임 (0.8초 0.35→0.85, 왕복 반복으로 재생)
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_PressAnyKeyPulse;

	// 배경 확대 (30초 1.0→1.05, 왕복 반복으로 재생, 메뉴 상태에서도 계속)
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_BackgroundZoom;

private:
	bool ShowPendingEndingPresentation();
	void CloseEndingPresentation();

	UPROPERTY(Transient)
	TObjectPtr<ULCOEndingRouteWidget> EndingRouteWidget;
	friend class FLCOMainMenuInputProcessor;
	void UnregisterTitleInput();
	TSharedPtr<IInputProcessor> TitleInputProcessor;

	UFUNCTION()
	void OnTeamIntroFinished();
	bool ShowFirstLanguageSelection();
	void RemoveFirstLanguageSelection();
	void FinishStartupMenu();
	TSharedPtr<SWidget> FirstLanguageOverlay;
	TSharedPtr<SWidget> FirstLanguageFocus;

	UPROPERTY(Transient)
	TObjectPtr<ULCOTeamIntroWidget> TeamIntroWidget;

	bool bTeamIntroActive = false;
	bool bRestoreMenuInputAfterIntro = false;
	double NextTitleInputRejectionLogTime = 0.0;
	void LogTitleInputRejected(const TCHAR* Reason);
	TSharedPtr<FStreamableHandle> MenuBGMLoadHandle;
	double TitleInputBlockedUntil = 0.0;
	double MenuBGMNotBefore = 0.0;
	bool bMenuBGMPending = false;

	UFUNCTION()
	void HandleNewGameClicked();

	UFUNCTION()
	void HandleContinueClicked();
	bool ContinueFromSlot(int32 SlotIndex);
	UPROPERTY(Transient)
	TObjectPtr<class ULCOSaveSlotsWidget> SaveSlotsWidget;

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleSettingsBackClicked();

	// 설정창(ULCOSettingsWidget)이 닫혔을 때 → BP_OnSettingsClosed + Btn_Settings 포커스
	UFUNCTION()
	void HandleSettingsWidgetClosed();

	// SettingsWidgetClass로 만든 설정창이 화면(뷰포트 또는 SettingsHost)에 있는지
	bool IsSettingsWidgetOpen() const;

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void RefreshLocalizedText();

	// 시작 모드 저장 후 게임 레벨로 이동
	void StartGameWithMode(ELCOGameStartMode InStartMode);
	void PlayPersistentStartGameSound();
	void StartMenuBGM();
	void FadeOutMenuBGM();

	// ---------- 타이틀 → 메뉴 ----------

	void EnterTitleState();
	void EnterMenuState();

	// 아무 입력 → 타이틀 페이드아웃 시작
	void BeginTitleToMenu();

	UFUNCTION()
	void HandleTitleOutFinished();

	UFUNCTION()
	void HandleMenuInFinished();

	// 레벨 BP의 SetInputModeUIOnly가 포커스를 위젯 자체로 옮긴 뒤에 다시 잡도록 다음 프레임에 포커스
	// 타이틀 = 위젯 자체(아무 키 받기) / 메뉴 = Btn_NewGame
	void ApplyStateFocusNextTick();
	void ApplyStateFocus();

	bool bInTitle = false;
	bool bTitleTransitioning = false;
	FTSTicker::FDelegateHandle FocusTickerHandle;

	// ---------- 코드 연출 상태 ----------
	enum class ETitleFxPhase : uint8 { None, TitleOut, MenuIn };

	ETitleFxPhase TitleFxPhase = ETitleFxPhase::None;
	float TitleFxTime = 0.f;

	bool bCodePulse = false;	// Anim_PressAnyKeyPulse가 없을 때 C++ 깜빡임
	float PulseTime = 0.f;

	bool bCodeZoom = false;		// Anim_BackgroundZoom이 없을 때 C++ 확대
	float ZoomTime = 0.f;

	UPROPERTY()
	TObjectPtr<UUserWidget> SettingsWidget;

	// 레벨 이동 중 중복 클릭 방지
	bool bIsTransitioning = false;
	FTimerHandle StartGameTravelTimer;
};
