#include "LCOMainMenuWidget.h"

#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LastCheckOut/Core/LCOGameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Save/LCOSaveManager.h"
#include "UI/Settings/LCOSettingsWidget.h"
#include "UI/LCOUIDebug.h"

void ULCOMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 버튼 클릭 바인딩 (NativeOnInitialized는 위젯 생성 시 1회만 호출 → 중복 바인딩 없음)
	if (Btn_NewGame)      Btn_NewGame->OnClicked.AddDynamic(this, &ThisClass::HandleNewGameClicked);
	if (Btn_Continue)     Btn_Continue->OnClicked.AddDynamic(this, &ThisClass::HandleContinueClicked);
	if (Btn_Settings)     Btn_Settings->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsClicked);
	if (Btn_Quit)         Btn_Quit->OnClicked.AddDynamic(this, &ThisClass::HandleQuitClicked);
	if (Btn_SettingsBack) Btn_SettingsBack->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsBackClicked);
}

void ULCOMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bIsTransitioning = false;

	BindLocalizationEvents();
	RefreshLocalizedText();

	// 세이브가 없으면 이어하기 비활성화
	if (Btn_Continue)
	{
		Btn_Continue->SetIsEnabled(CanContinue());
	}

	// 처음엔 설정 패널 닫힌 상태
	CloseSettings();

	// 키보드/패드 포커스를 새 게임 버튼에
	if (Btn_NewGame)
	{
		Btn_NewGame->SetKeyboardFocus();
	}
}

void ULCOMainMenuWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
	{
		Settings->OnSettingsClosed.RemoveDynamic(this, &ThisClass::HandleSettingsWidgetClosed);
	}

	if (IsSettingsWidgetOpen())
	{
		SettingsWidget->RemoveFromParent();
	}

	Super::NativeDestruct();
}

FReply ULCOMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	LCO_UI_DEBUG_LOG(TEXT("[MainMenu.KeyDown] Key=%s SettingsOpen=%d"), *InKeyEvent.GetKey().ToString(), IsSettingsWidgetOpen() ? 1 : 0);

	if (InKeyEvent.GetKey() == EKeys::Escape && IsSettingsWidgetOpen())
	{
		CloseSettings();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

bool ULCOMainMenuWidget::IsSettingsWidgetOpen() const
{
	return SettingsWidget && (SettingsWidget->IsInViewport() || SettingsWidget->GetParent() != nullptr);
}

void ULCOMainMenuWidget::HandleSettingsWidgetClosed()
{
	BP_OnSettingsClosed();

	// 설정창을 닫으면 키보드 / 패드 포커스를 설정 버튼에 (BP_OnSettingsClosed에서 버튼을 다시 보이게 한 뒤)
	if (Btn_Settings)
	{
		Btn_Settings->SetKeyboardFocus();
	}
	LCO_UI_DEBUG_FOCUS(TEXT("MainMenu.SettingsClosed"));
}

bool ULCOMainMenuWidget::CanContinue() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOSaveManager* SaveManager = GameInstance
		? GameInstance->GetSubsystem<ULCOSaveManager>()
		: nullptr;

	return SaveManager && SaveManager->HasSaveFile();
}

void ULCOMainMenuWidget::OpenSettings()
{
	if (SettingsWidgetClass)
	{
		if (IsSettingsWidgetOpen())
		{
			return;
		}

		SettingsWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), SettingsWidgetClass);
		if (!SettingsWidget)
		{
			return;
		}

		// 닫힘 알림 (돌아가기 버튼 / Esc 모두 ULCOSettingsWidget::CloseSettings를 거침)
		if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
		{
			Settings->OnSettingsClosed.AddUniqueDynamic(this, &ThisClass::HandleSettingsWidgetClosed);
		}

		// SettingsHost가 있으면 메인 메뉴 안에 붙임 → 설정창의 키 입력이 NativeOnKeyDown까지 올라옴
		if (SettingsHost)
		{
			UPanelSlot* HostSlot = SettingsHost->AddChild(SettingsWidget);
			if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(HostSlot))
			{
				OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
				OverlaySlot->SetVerticalAlignment(VAlign_Fill);
			}
			else if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(HostSlot))
			{
				CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				CanvasSlot->SetOffsets(FMargin(0.f));
			}
		}
		else
		{
			SettingsWidget->AddToViewport(10);
		}

		BP_OnSettingsOpened();
		return;
	}

	if (!SettingsPanel)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] OpenSettings: SettingsWidgetClass is not set"));
		return;
	}

	if (MenuPanel)     MenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (SettingsPanel) SettingsPanel->SetVisibility(ESlateVisibility::Visible);

	if (Btn_SettingsBack)
	{
		Btn_SettingsBack->SetKeyboardFocus();
	}

	BP_OnSettingsOpened();
}

void ULCOMainMenuWidget::CloseSettings()
{
	// 설정창(SettingsWidgetClass)이 떠 있으면 설정창의 닫기 처리로 → HandleSettingsWidgetClosed에서 BP_OnSettingsClosed
	if (IsSettingsWidgetOpen())
	{
		if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
		{
			Settings->CloseSettings();
		}
		else
		{
			SettingsWidget->RemoveFromParent();
			HandleSettingsWidgetClosed();
		}
		return;
	}

	if (SettingsPanel) SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (MenuPanel)     MenuPanel->SetVisibility(ESlateVisibility::Visible);

	BP_OnSettingsClosed();
}

void ULCOMainMenuWidget::HandleNewGameClicked()
{
	StartGameWithMode(ELCOGameStartMode::NewGame);
}

void ULCOMainMenuWidget::HandleContinueClicked()
{
	if (bIsTransitioning || !CanContinue())
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	ULCOSaveManager* SaveManager = GameInstance
		? GameInstance->GetSubsystem<ULCOSaveManager>()
		: nullptr;
	if (!SaveManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] SaveManager not found"));
		return;
	}

	bIsTransitioning = true;
	BP_OnStartTransition();

	// 저장된 맵 선택과 이어하기 모드 설정은 SaveManager에서 처리한다.
	if (!SaveManager->StartContinue())
	{
		bIsTransitioning = false;
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] StartContinue failed"));
	}
}

void ULCOMainMenuWidget::HandleSettingsClicked()
{
	OpenSettings();
}

void ULCOMainMenuWidget::HandleSettingsBackClicked()
{
	CloseSettings();
}

void ULCOMainMenuWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshLocalizedText();
}

void ULCOMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void ULCOMainMenuWidget::BindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMainMenuWidget::UnbindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMainMenuWidget::RefreshLocalizedText()
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;

	if (!LocalizationSubsystem)
	{
		return;
	}

	if (Txt_Start)    Txt_Start->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_NEW_GAME"))));
	if (Txt_Continue) Txt_Continue->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_CONTINUE"))));
	if (Txt_Settings) Txt_Settings->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_SETTINGS"))));
	if (Txt_Quit)     Txt_Quit->SetText(LocalizationSubsystem->GetUIText(FName(TEXT("MENU_QUIT"))));
}

void ULCOMainMenuWidget::StartGameWithMode(ELCOGameStartMode InStartMode)
{
	if (bIsTransitioning)
	{
		return;
	}

	const bool bUseNewGameLevel = InStartMode == ELCOGameStartMode::NewGame && !NewGameLevel.IsNull();
	const TSoftObjectPtr<UWorld> TargetLevel = bUseNewGameLevel ? NewGameLevel : GameLevel;

	if (TargetLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] GameLevel이 비어 있음 - WBP 클래스 디폴트에서 지정 필요"));
		return;
	}

	ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance());
	if (!LCOGameInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] LCOGameInstance not found"));
		return;
	}

	bIsTransitioning = true;

	// GameMode::StartGame에서 이 값을 읽어 새 게임/이어하기 분기
	LCOGameInstance->SetStartMode(InStartMode);

	BP_OnStartTransition();

	UE_LOG(LogTemp, Warning, TEXT("[LCOMainMenu] StartGame: Open %s"), *TargetLevel.ToString());
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TargetLevel);
}
