#include "UI/LCOPauseMenuWidget.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOLoadingSubsystem.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Core/LCOGameInstance.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOContainerWidget.h"
#include "UI/LCODialogueWidget.h"
#include "Player/LCOPlayerCharacter.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UI/LCOInventoryWidget.h"
#include "UI/LCONotebookWidget.h"
#include "UI/LCOTutorialSubsystem.h"
#include "UI/LCOPhoneMenuWidget.h"
#include "UI/Settings/LCOSettingsWidget.h"
#include "UI/LCOUIDebug.h"
#include "Containers/Ticker.h"

namespace
{
	// 화면 순서: 대화창(20), 휴대폰 메뉴/오버레이(19~21)보다 위, 독백·위치 자막(50) / 결말(100) / 튜토리얼 카드(900) / 로딩(최대)보다 아래
	constexpr int32 PauseMenuZOrder = 30;
	constexpr int32 PauseSettingsZOrder = 40;
}

void ULCOPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Btn_Resume)
	{
		Btn_Resume->OnClicked.RemoveDynamic(this, &ThisClass::HandleResumeClicked);
		Btn_Resume->OnClicked.AddDynamic(this, &ThisClass::HandleResumeClicked);
	}

	if (Btn_Settings)
	{
		Btn_Settings->OnClicked.RemoveDynamic(this, &ThisClass::HandleSettingsClicked);
		Btn_Settings->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsClicked);
	}

	if (Btn_MainMenu)
	{
		Btn_MainMenu->OnClicked.RemoveDynamic(this, &ThisClass::HandleMainMenuClicked);
		Btn_MainMenu->OnClicked.AddDynamic(this, &ThisClass::HandleMainMenuClicked);
	}

	if (Btn_Quit)
	{
		Btn_Quit->OnClicked.RemoveDynamic(this, &ThisClass::HandleQuitClicked);
		Btn_Quit->OnClicked.AddDynamic(this, &ThisClass::HandleQuitClicked);
	}

	// ESC (and O in editor builds) requests the pause menu.
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnOptionsRequested.RemoveDynamic(this, &ThisClass::HandleOptionsRequested);
		LCOPC->OnOptionsRequested.AddDynamic(this, &ThisClass::HandleOptionsRequested);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPauseMenu] Owning Player가 LCOPlayerController가 아님 - O 키 바인딩 안 됨"));
	}
}

void ULCOPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindLocalizationEvents();
	RefreshLocalizedTexts();
}

void ULCOPauseMenuWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	Super::NativeDestruct();
}

bool ULCOPauseMenuWidget::HandleCloseInput()
{
	if (!IsInViewport()) return false;
	if (!CloseSettingsWidget()) ClosePauseMenu();
	return true;
}

FReply ULCOPauseMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	bool bCloseKey = Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key);
#if WITH_EDITOR
	bCloseKey |= Key == EKeys::O;
#endif
	if (IsInViewport() && bCloseKey)
	{
		if (!InKeyEvent.IsRepeat()) HandleCloseInput();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCOPauseMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		HandleCloseInput();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void ULCOPauseMenuWidget::UnbindFromOptionsInput()
{
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnOptionsRequested.RemoveDynamic(this, &ThisClass::HandleOptionsRequested);
	}
}

void ULCOPauseMenuWidget::OpenPauseMenu()
{
	if (IsInViewport())
	{
		return;
	}

	// Check before closing any UI or pausing the world so a blocked request
	// cannot dismiss the phone or interrupt its fade timer. This is key-independent.
	TArray<UUserWidget*> PhoneWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, PhoneWidgets, ULCOPhoneMenuWidget::StaticClass(), false);
	for (UUserWidget* Widget : PhoneWidgets)
	{
		const ULCOPhoneMenuWidget* PhoneMenu = Cast<ULCOPhoneMenuWidget>(Widget);
		if (PhoneMenu && PhoneMenu->GetOwningPlayer() == GetOwningPlayer()
			&& PhoneMenu->IsInViewport() && PhoneMenu->IsPauseBlockedByReport())
		{
			return;
		}
	}

	// 단서 조합 연습 중 조합 전에는 수첩을 닫을 수 없으므로 메뉴도 열지 않음 (안내 독백)
	if (ULCONotebookWidget::IsAnyNotebookOpen(this))
	{
		ULCOTutorialSubsystem* Tutorials = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
		if (Tutorials && Tutorials->BlockNotebookCloseWithHint(this))
		{
			return;
		}
	}

	// 기존 메뉴를 먼저 닫아 입력 복구가 일시정지 메뉴의 UI 모드를 덮어쓰지 않도록 한다.
	CloseOtherMenus();

	// 지난번에 설정창과 함께 닫혔으면 숨긴 내용을 되돌려 둠
	RestoreMenuContent();

	AddToViewport(PauseMenuZOrder);
	RefreshLocalizedTexts();
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, true);
		}
	}
	UGameplayStatics::SetGamePaused(this, true);
	SetPlayerUIMode(true);

	// 열자마자 키보드 / 패드로 메뉴를 고를 수 있도록 계속하기 버튼에 포커스 (UI 모드 전환 뒤에 설정)
	if (Btn_Resume)
	{
		Btn_Resume->SetKeyboardFocus();
	}
	LCO_UI_DEBUG_FOCUS(TEXT("PauseMenu.Open"));
}

void ULCOPauseMenuWidget::ClosePauseMenu()
{
	if (!IsInViewport())
	{
		return;
	}

	// 설정 위젯이 떠 있으면 같이 닫음 (설정창 닫힘 알림을 거치지 않으므로 숨긴 내용도 여기서 되돌림)
	if (SettingsWidget && SettingsWidget->IsInViewport())
	{
		SettingsWidget->RemoveFromParent();
	}
	RestoreMenuContent();

	RemoveFromParent();
	UGameplayStatics::SetGamePaused(this, false);
	SetPlayerUIMode(false);

	// 대화 중에 메뉴를 열었으면 SetPlayerUIMode(false)가 바꾼 입력 모드 / 커서 / 이동·시점 차단을 대화 기준으로 되돌림
	// (대화가 없으면 아무것도 안 함 → 기존 동작 그대로)
	if (APlayerController* PC = GetOwningPlayer())
	{
		TArray<UUserWidget*> DialogueWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, DialogueWidgets, ULCODialogueWidget::StaticClass(), false);
		for (UUserWidget* Widget : DialogueWidgets)
		{
			ULCODialogueWidget* Dialogue = Cast<ULCODialogueWidget>(Widget);
			if (Dialogue && Dialogue->GetOwningPlayer() == PC && Dialogue->IsInViewport() && Dialogue->IsDialogueActive())
			{
				Dialogue->ReapplyDialogueInputAfterMenu();
			}
		}
	}
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, false);
		}
	}
}

void ULCOPauseMenuWidget::TogglePauseMenu()
{
	if (IsInViewport())
	{
		ClosePauseMenu();
	}
	else
	{
		OpenPauseMenu();
	}
}

void ULCOPauseMenuWidget::CloseOtherMenus()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}

	// 각 메뉴의 Close 함수가 UI 모드 해제까지 처리 → 이후 일시정지 메뉴가 다시 UI 모드로 전환
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOPhoneMenuWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOPhoneMenuWidget* PhoneMenu = Cast<ULCOPhoneMenuWidget>(Widget);
		if (PhoneMenu && PhoneMenu->GetOwningPlayer() == PC && PhoneMenu->IsInViewport())
		{
			// Clear save feedback and input blocks without cancelling the phone's actual save.
			PhoneMenu->ClosePhoneMenu();
		}
	}

	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCONotebookWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCONotebookWidget* Notebook = Cast<ULCONotebookWidget>(Widget);
		if (Notebook && Notebook->GetOwningPlayer() == PC && Notebook->IsNotebookOpen())
		{
			Notebook->CloseNotebook();
		}
	}

	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOInventoryWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOInventoryWidget* Inventory = Cast<ULCOInventoryWidget>(Widget);
		if (Inventory && Inventory->GetOwningPlayer() == PC && Inventory->IsInViewport())
		{
			Inventory->CloseInventory();
		}
	}

	// 대화 로그 창 / 지도 (보통은 ESC가 로그 창·지도를 먼저 닫아서 여기까지 오지 않음)
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->CloseDialogueLogIfOpen();
		LCOPC->CloseMapScreenIfOpen();
	}

	// 퀵슬롯 휠: 취소로 닫음 (선택 실행 없음). 휠이 건 시점 고정·슬로우 모션도 같이 풀림
	if (ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(PC->GetPawn()))
	{
		if (ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot())
		{
			if (QuickSlot->IsWheelOpen())
			{
				QuickSlot->CancelWheel();
			}
		}
	}

	// 수납장 UI: CloseContainer가 수납장 액터 닫기 + 입력 모드 복구까지 처리
	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOContainerWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOContainerWidget* ContainerWidget = Cast<ULCOContainerWidget>(Widget);
		if (ContainerWidget && ContainerWidget->GetOwningPlayer() == PC && ContainerWidget->IsInViewport())
		{
			ContainerWidget->CloseContainer();
		}
	}
}

void ULCOPauseMenuWidget::HandleOptionsRequested()
{
	{
		const ULCOSettingsWidget* DebugSettings = Cast<ULCOSettingsWidget>(SettingsWidget);
		LCO_UI_DEBUG_LOG(TEXT("[PauseMenu.OptionsRequested] PauseOpen=%d SettingsWidget=%s SettingsOpen=%d"),
			IsInViewport() ? 1 : 0, *GetNameSafe(SettingsWidget), (DebugSettings && DebugSettings->IsSettingsOpen()) ? 1 : 0);
	}

	// O / Esc(IA_Options): 설정창이 떠 있으면 설정창만 닫고 일시정지 메뉴로 돌아감
	if (IsInViewport() && CloseSettingsWidget())
	{
		return;
	}

	// 일시정지가 닫혀 있을 때: 인벤토리 / 수첩 / 수납장 / 휴대폰 메뉴가 열려 있으면 그 창만 닫고 끝
	if (!IsInViewport() && CloseOpenGameWindows())
	{
		return;
	}

	TogglePauseMenu();
}

bool ULCOPauseMenuWidget::CloseOpenGameWindows()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return false;
	}

	bool bClosedAny = false;
	TArray<UUserWidget*> FoundWidgets;

	// 대화 로그 창: ESC는 로그 창만 닫고 일시정지 메뉴는 열지 않음 (로그 창이 포커스를 잃었을 때 ESC가 여기로 옴)
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		if (LCOPC->CloseDialogueLogIfOpen())
		{
			return true;
		}
		// 지도도 같은 방식 (ESC는 지도만 닫음)
		if (LCOPC->CloseMapScreenIfOpen())
		{
			return true;
		}
	}

	// 휴대폰 메뉴 (보고 대기 중이면 Esc 무시)
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOPhoneMenuWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOPhoneMenuWidget* PhoneMenu = Cast<ULCOPhoneMenuWidget>(Widget);
		if (PhoneMenu && PhoneMenu->GetOwningPlayer() == PC && PhoneMenu->IsInViewport())
		{
			if (PhoneMenu->IsPauseBlockedByReport())
			{
				return true;
			}

			PhoneMenu->ClosePhoneMenu();
			bClosedAny = true;
		}
	}

	// 수첩 (닫는 소리 포함)
	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCONotebookWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCONotebookWidget* Notebook = Cast<ULCONotebookWidget>(Widget);
		if (Notebook && Notebook->GetOwningPlayer() == PC && Notebook->IsNotebookOpen())
		{
			Notebook->CloseNotebookByPlayer();
			bClosedAny = true;
		}
	}

	// 인벤토리
	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOInventoryWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOInventoryWidget* Inventory = Cast<ULCOInventoryWidget>(Widget);
		if (Inventory && Inventory->GetOwningPlayer() == PC && Inventory->IsInventoryOpen())
		{
			Inventory->CloseInventory();
			bClosedAny = true;
		}
	}

	// 수납장 (CloseContainer가 수납장 액터 닫기 + 입력 모드 복구까지)
	FoundWidgets.Reset();
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, FoundWidgets, ULCOContainerWidget::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ULCOContainerWidget* ContainerWidget = Cast<ULCOContainerWidget>(Widget);
		if (ContainerWidget && ContainerWidget->GetOwningPlayer() == PC && ContainerWidget->IsInViewport())
		{
			ContainerWidget->CloseContainer();
			bClosedAny = true;
		}
	}

	return bClosedAny;
}

bool ULCOPauseMenuWidget::CloseSettingsWidget()
{
	ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget);
	if (!Settings || !Settings->IsSettingsOpen())
	{
		return false;
	}

	// 돌아가기 버튼과 같은 닫기 처리 → OnSettingsClosed → HandleSettingsClosed
	Settings->CloseSettings();
	return true;
}

void ULCOPauseMenuWidget::HandleSettingsClosed()
{
	// 숨겼던 메뉴 내용 다시 표시
	RestoreMenuContent();

	// 일시정지 메뉴로 돌아왔을 때 키보드 / 패드 포커스는 설정 버튼에 (일시정지 메뉴까지 닫히는 중이면 무시)
	if (IsInViewport() && Btn_Settings)
	{
		Btn_Settings->SetKeyboardFocus();

		// 방금 다시 보이게 한 버튼이라 다음 프레임에 한 번 더 (Core 티커: 일시정지 중에도 동작)
		TWeakObjectPtr<ULCOPauseMenuWidget> WeakThis(this);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
		{
			ULCOPauseMenuWidget* Self = WeakThis.Get();
			const bool bSettingsOpen = Self && Self->SettingsWidget && Self->SettingsWidget->IsInViewport();
			if (Self && Self->IsInViewport() && !bSettingsOpen && Self->Btn_Settings)
			{
				Self->Btn_Settings->SetKeyboardFocus();
			}
			return false;
		}));
	}
	LCO_UI_DEBUG_FOCUS(TEXT("PauseMenu.SettingsClosed"));
}

void ULCOPauseMenuWidget::HideMenuContentForSettings()
{
	if (bMenuContentHidden)
	{
		return;
	}

	if (MenuContent)
	{
		SavedMenuContentVisibility = MenuContent->GetVisibility();
		MenuContent->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (KeyHints)
	{
		SavedKeyHintsVisibility = KeyHints->GetVisibility();
		KeyHints->SetVisibility(ESlateVisibility::Collapsed);
	}
	bMenuContentHidden = true;
}

void ULCOPauseMenuWidget::RestoreMenuContent()
{
	if (!bMenuContentHidden)
	{
		return;
	}

	if (MenuContent)
	{
		MenuContent->SetVisibility(SavedMenuContentVisibility);
	}
	if (KeyHints)
	{
		KeyHints->SetVisibility(SavedKeyHintsVisibility);
	}
	bMenuContentHidden = false;
}

void ULCOPauseMenuWidget::SetPlayerUIMode(bool bEnable)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}

	// 플레이어 컨트롤러 쪽 UI 모드 처리 사용 (커서, 이동/시점 차단, 입력 모드)
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(bEnable);
		return;
	}

	// LCOPlayerController가 아닐 때만 직접 처리
	if (bEnable)
	{
		UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(PC, this, EMouseLockMode::DoNotLock, false);
		PC->SetShowMouseCursor(true);
	}
	else
	{
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
		PC->SetShowMouseCursor(false);
	}
}

void ULCOPauseMenuWidget::HandleResumeClicked()
{
	ClosePauseMenu();
}

void ULCOPauseMenuWidget::HandleSettingsClicked()
{
	if (!SettingsWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPauseMenu] SettingsWidgetClass가 비어 있음 - 설정 위젯 완성 후 지정 필요"));
		return;
	}

	// 이미 떠 있으면 다시 만들지 않음
	if (SettingsWidget && SettingsWidget->IsInViewport())
	{
		return;
	}

	SettingsWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), SettingsWidgetClass);
	if (SettingsWidget)
	{
		// 닫힘 알림 (돌아가기 버튼 / O / Esc 모두 ULCOSettingsWidget::CloseSettings를 거침)
		if (ULCOSettingsWidget* Settings = Cast<ULCOSettingsWidget>(SettingsWidget))
		{
			Settings->OnSettingsClosed.AddUniqueDynamic(this, &ThisClass::HandleSettingsClosed);
		}

		// 일시정지 메뉴보다 위에 표시 (대화창보다도 위)
		SettingsWidget->AddToViewport(PauseSettingsZOrder);

		// 뒤에 비쳐 보이지 않게, 키보드 포커스가 넘어오지 않게 메뉴 내용 숨김 (닫히면 HandleSettingsClosed에서 표시)
		HideMenuContentForSettings();
	}
}

void ULCOPauseMenuWidget::HandleMainMenuClicked()
{
	if (bIsTransitioning)
	{
		return;
	}

	if (MainMenuLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPauseMenu] MainMenuLevel이 비어 있음 - WBP 클래스 디폴트에서 지정 필요"));
		return;
	}

	bIsTransitioning = true;

	// 일시정지 상태로 레벨을 넘기지 않도록 해제
	UGameplayStatics::SetGamePaused(this, false);

	// 메인 메뉴 복귀 시 시작 방식 초기화
	if (ULCOGameInstance* LCOGameInstance = Cast<ULCOGameInstance>(GetGameInstance()))
	{
		LCOGameInstance->ResetStartMode();
	}

	GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>()->BeginTravel(MainMenuLevel, FString());
}

void ULCOPauseMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void ULCOPauseMenuWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshLocalizedTexts();
}

void ULCOPauseMenuWidget::BindLocalizationEvents()
{
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshLocalizedTexts);
	}
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOPauseMenuWidget::UnbindLocalizationEvents()
{
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.RemoveAll(this);
	}
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOPauseMenuWidget::RefreshLocalizedTexts()
{
	LCOControlHints::RefreshMenuSelectKeycap(this);
	LCOControlHints::RefreshBackKeycaps(this, Txt_Keycap_Cancel);
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!LocalizationSubsystem)
	{
		return;
	}

	if (Txt_Resume)
	{
		Txt_Resume->SetText(LocalizationSubsystem->GetUIText(TEXT("MENU_RESUME")));
	}

	if (Txt_Settings)
	{
		Txt_Settings->SetText(LocalizationSubsystem->GetUIText(TEXT("MENU_SETTINGS")));
	}

	if (Txt_MainMenu)
	{
		Txt_MainMenu->SetText(LocalizationSubsystem->GetUIText(TEXT("MENU_MAIN_MENU")));
	}

	if (Txt_Quit)
	{
		Txt_Quit->SetText(LocalizationSubsystem->GetUIText(TEXT("MENU_QUIT")));
	}
}
