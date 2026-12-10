#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOPauseMenuWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * 일시정지 메뉴 위젯 베이스 (계속하기 / 설정 / 메인메뉴로 / 게임 종료)
 * - 디자인은 WBP_PauseMenu(부모 클래스 = 이 클래스)에서 진행
 * - 게임 맵에서 위젯을 한 번 생성만 해두면,
 *   Automatically binds to LCOPlayerController::OnOptionsRequested (ESC / editor O).
 * - 커서/입력 처리는 LCOPlayerController::SetUIMode()에 맡김
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 화면에 띄우고 게임 일시정지 + UI 모드
	UFUNCTION(BlueprintCallable, Category = "LCO|PauseMenu")
	void OpenPauseMenu();

	// 화면에서 내리고 일시정지 해제 + 게임 모드
	UFUNCTION(BlueprintCallable, Category = "LCO|PauseMenu")
	void ClosePauseMenu();

	// 열려 있으면 닫고, 닫혀 있으면 엶
	UFUNCTION(BlueprintCallable, Category = "LCO|PauseMenu")
	void TogglePauseMenu();

	void UnbindFromOptionsInput();
	bool HandleCloseInput();

	UFUNCTION(BlueprintPure, Category = "LCO|PauseMenu")
	bool IsPauseMenuOpen() const { return IsInViewport(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 메인메뉴로 버튼을 눌렀을 때 열 레벨 (WBP 클래스 디폴트에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|PauseMenu")
	TSoftObjectPtr<UWorld> MainMenuLevel;

	// 설정 버튼으로 띄울 설정 위젯 (팀장님 설정 위젯 완성 후 WBP 클래스 디폴트에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|PauseMenu")
	TSubclassOf<UUserWidget> SettingsWidgetClass;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Resume;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Settings;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_MainMenu;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Quit;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Resume;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Settings;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_MainMenu;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Quit;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

	// 설정창이 열려 있는 동안 숨길 내용 (메뉴 버튼 묶음 / 키 안내. 메인 메뉴 MenuContent와 같은 방식)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> MenuContent;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyHints;

private:
	// LCOPlayerController::OnOptionsRequested (ESC / editor O).
	UFUNCTION()
	void HandleOptionsRequested();

	UFUNCTION()
	void HandleResumeClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleMainMenuClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	// 설정창(ULCOSettingsWidget)이 닫혔을 때 → Btn_Settings에 포커스 (돌아가기 / O / Esc 공통)
	UFUNCTION()
	void HandleSettingsClosed();

	// 설정창이 떠 있으면 설정창의 닫기 처리를 호출 (닫았으면 true)
	bool CloseSettingsWidget();

	// 설정창을 여는 동안 일시정지 메뉴 내용 숨김(Collapsed) / 다시 표시 (원래 보이기 값으로)
	void HideMenuContentForSettings();
	void RestoreMenuContent();
	bool bMenuContentHidden = false;
	ESlateVisibility SavedMenuContentVisibility = ESlateVisibility::SelfHitTestInvisible;
	ESlateVisibility SavedKeyHintsVisibility = ESlateVisibility::SelfHitTestInvisible;

	// UI 모드 전환 (LCOPlayerController면 SetUIMode 사용, 아니면 직접 처리)
	void SetPlayerUIMode(bool bEnable);

	// 일시정지 메뉴를 열기 전에 수첩 / 인벤토리 / 수납장 닫기
	void CloseOtherMenus();

	// Esc(IA_Options)용: 인벤토리 / 수첩 / 수납장 / 휴대폰 메뉴 중 열린 창이 있으면 그 창만 닫고 true
	// 휴대폰 보고 대기 중이면 닫지 않고 true (Esc 무시). 대화창은 대상 아님 (일시정지로 대화가 취소되는 기존 동작 유지)
	bool CloseOpenGameWindows();
	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void RefreshLocalizedTexts();

	// 생성한 설정 위젯 (중복 생성 방지용)
	UPROPERTY()
	TObjectPtr<UUserWidget> SettingsWidget;

	// 레벨 이동 중 중복 클릭 방지
	bool bIsTransitioning = false;
};
