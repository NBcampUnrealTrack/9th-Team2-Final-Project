#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "LCOSettingsWidget.generated.h"

class UButton;
class UTextBlock;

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
	void ApplyInitialFocus();
};
