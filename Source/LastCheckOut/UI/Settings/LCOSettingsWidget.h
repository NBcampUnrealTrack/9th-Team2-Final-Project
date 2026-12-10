#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "UI/Settings/LCOSettingsRowHighlight.h"
#include "LCOSettingsWidget.generated.h"

class IInputProcessor;
class UButton;
class UTextBlock;
class UWidgetSwitcher;

// 설정창이 닫혔을 때 (돌아가기 버튼 / 외부에서 CloseSettings 호출 모두)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOSettingsClosed);

// 설정창 본체 (제목 / 언어 / 탭 버튼 글자 / 뒤로 가기)
UCLASS()
class LASTCHECKOUT_API ULCOSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 설정창 닫기 (돌아가기 버튼과 같은 처리). 화면에서 내리고 OnSettingsClosed 알림
	// 일시정지 메뉴의 O / Esc, 메인 메뉴의 Esc도 이 함수를 호출 → 닫기 경로는 하나
	UFUNCTION(BlueprintCallable, Category = "LCO|Settings")
	void CloseSettings();

	// 화면(뷰포트 또는 부모 패널)에 붙어 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|Settings")
	bool IsSettingsOpen() const;

	// 설정창이 닫힌 뒤 호출 (연 쪽에서 포커스 복원 / 메뉴 버튼 다시 표시 등)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Settings")
	FOnLCOSettingsClosed OnSettingsClosed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Tab 키 소비 (Slate 기본 Tab 포커스 이동 막기. 탭 이동은 방향키·WASD로)
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 방향키·WASD로 탭 버튼에 포커스가 오면 바로 그 탭으로 전환 + 언어 줄 강조
	virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

	// 언어 줄 마우스 강조 (마우스가 움직일 때만)
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// 탭 버튼 이름 (SettingsSwitcher 페이지 순서와 같게). 버튼 OnClicked → BP SelectTab
	UPROPERTY(EditAnywhere, Category = "LCO|Settings|Keyboard")
	TArray<FName> TabButtonNames = { TEXT("GameplayButton"), TEXT("GraphicsButton"), TEXT("AudioButton"), TEXT("ControlsButton") };

	UPROPERTY(EditAnywhere, Category = "LCO|Settings|Keyboard")
	FName TabSwitcherName = TEXT("SettingsSwitcher");

	// 게임 플레이 탭에서만 보이는 언어 줄 (보이면 탭 버튼 ↓의 첫 줄)
	UPROPERTY(EditAnywhere, Category = "LCO|Settings|Keyboard")
	FName LanguageSectionName = TEXT("LanguageSection");

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UComboBoxString> LanguageComboBox;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SettingsTitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> LanguageText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> GameplayText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> GraphicsText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AudioText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ControlsText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> BackButtonText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BackButton;

	// 설정창이 열릴 때 키보드 / 패드 포커스를 줄 위젯 이름 (없으면 BackButton)
	UPROPERTY(EditAnywhere, Category = "LCO|Settings")
	FName InitialFocusWidgetName = TEXT("GameplayTabButton");

private:
	UFUNCTION()
	void HandleLanguageSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void InitializeLanguageOptions();
	void SelectCurrentLanguage();
	void RefreshLocalizedTexts();
	UFUNCTION()
	void HandleKeyMappingChanged(FName MappingName, FName SwappedMappingName);
	TSharedPtr<IInputProcessor> DropdownInputProcessor;
	void ApplyInitialFocus();

	// 탭 버튼 ↓(S) → 지금 탭의 첫 줄
	UFUNCTION()
	UWidget* HandleNavigateTabDown(EUINavigation InNavigation);

	// 패널(SettingsSwitcher) 안 ↑↓ = 항상 줄 순서 (조작 칸이 오른쪽 열에 있고 크기가 달라 위치 기반 이동이 줄을 건너뛰거나 탭 줄에 닿지 않음)
	//  ↑: 바로 위 줄 → 없으면 (게임 플레이 탭) 언어 줄 → 지금 탭 버튼
	//  ↓: 바로 아래 줄(하단 버튼 포함) → 없으면 제자리
	UFUNCTION()
	UWidget* HandleNavigatePanelBoundary(EUINavigation InNavigation);

	// 언어 줄 ↑ → 지금 탭 버튼
	UFUNCTION()
	UWidget* HandleNavigateLanguageUp(EUINavigation InNavigation);

	void SetupBoundaryNavigation();
	UButton* GetActiveTabButton() const;

	// 언어 줄 강조 (패널 안 줄은 각 패널이 강조)
	FLCOSettingsRowHighlight RowHighlight;

	void SetupTabNavigation();
	UButton* GetTabButton(int32 Index) const;
	UWidgetSwitcher* GetTabSwitcher() const;

	// 위젯 트리 순서(위 → 아래)로 처음 나오는 조작 가능한 위젯 (안쪽 UserWidget까지 찾음)
	static UWidget* FindFirstFocusableWidget(UWidget* Root);
};
