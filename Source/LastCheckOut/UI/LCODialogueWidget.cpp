#include "UI/LCODialogueWidget.h"
#include "Save/LCOSaveManager.h"
#include "UI/LCOControlHints.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
#include "Core/LCOAudio.h"
#include "UI/LCOPhoneOverlayWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/DefaultValueHelper.h"
#include "Misc/Paths.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "NPC/LCONPCBase.h"
#include "Player/LCOPlayerController.h"
#include "Serialization/Csv/CsvParser.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "TimerManager.h"
#include "UI/LCODialogueChoiceWidget.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCODialogueLogSubsystem.h"
#include "UI/LCODialogueLogButtonWidget.h"
#include "UObject/SoftObjectPath.h"

namespace
{
	const FName RowTypeLine = TEXT("Line");
	const FName RowTypeChoice = TEXT("Choice");
	const FName SystemSpeakerID = TEXT("System");
	const FName NarratorSpeakerID = TEXT("Narrator");
	const FName WorkSeniorDialogueID = TEXT("WorkSenior");
	const FName ProtagonistSpeakerID = TEXT("Protagonist");
	const FName FirstNodeID = TEXT("FIRST_01");
	const FName DefaultNodeID = TEXT("DEFAULT_01");
	const FName ArrivalRepeatNodeID = TEXT("ARRIVAL_REPEAT_01");
	const FName ArrivalRepeatByeNodeID = TEXT("ARRIVAL_REPEAT_BYE");
	const FName NoQuestionsNodeID = TEXT("__LCO_NO_QUESTIONS__");
	const FName NotebookConfiscatedNodeID = TEXT("__LCO_NOTEBOOK_CONFISCATED__");
	const FName EndNodeID = TEXT("END");

	bool IsHighSurrogate(TCHAR Character)
	{
		return Character >= 0xD800 && Character <= 0xDBFF;
	}

	bool IsLowSurrogate(TCHAR Character)
	{
		return Character >= 0xDC00 && Character <= 0xDFFF;
	}

	bool IsDialogueSilentCharacter(TCHAR Character)
	{
		if (FChar::IsWhitespace(Character))
		{
			return true;
		}

		switch (Character)
		{
		case '.':
		case ',':
		case '!':
		case '?':
		case ';':
		case ':':
		case '"':
		case '\'':
		case '(':
		case ')':
		case '[':
		case ']':
		case '{':
		case '}':
		case '-':
			return true;
		default:
			break;
		}

		const uint32 CodeUnit = static_cast<uint32>(Character);
		return CodeUnit == 0x3001
			|| CodeUnit == 0x3002
			|| CodeUnit == 0xFF0C
			|| CodeUnit == 0xFF01
			|| CodeUnit == 0xFF1F
			|| CodeUnit == 0x2026;
	}

	FName CsvCellAsName(const TArray<const TCHAR*>& Row, const TMap<FString, int32>& ColumnIndices, const TCHAR* ColumnName)
	{
		const int32* ColumnIndex = ColumnIndices.Find(FString(ColumnName));
		if (!ColumnIndex || !Row.IsValidIndex(*ColumnIndex))
		{
			return NAME_None;
		}

		const FString CellValue = FString(Row[*ColumnIndex]).TrimStartAndEnd();
		return CellValue.IsEmpty() ? NAME_None : FName(*CellValue);
	}

	bool CsvCellAsBool(const TArray<const TCHAR*>& Row, const TMap<FString, int32>& ColumnIndices, const TCHAR* ColumnName)
	{
		const int32* ColumnIndex = ColumnIndices.Find(FString(ColumnName));
		if (!ColumnIndex || !Row.IsValidIndex(*ColumnIndex))
		{
			return false;
		}

		const FString CellValue = FString(Row[*ColumnIndex]).TrimStartAndEnd();
		return CellValue.Equals(TEXT("true"), ESearchCase::IgnoreCase) || CellValue == TEXT("1");
	}

	float CsvCellAsDuration(const TArray<const TCHAR*>& Row, const TMap<FString, int32>& ColumnIndices, const TCHAR* ColumnName)
	{
		const int32* ColumnIndex = ColumnIndices.Find(FString(ColumnName));
		if (!ColumnIndex || !Row.IsValidIndex(*ColumnIndex)) return 0.f;
		const float Duration = FCString::Atof(Row[*ColumnIndex]);
		return FMath::IsFinite(Duration) && Duration > 0.f ? Duration : 0.f;
	}
}

ULCODialogueWidget::ULCODialogueWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ChoiceWidgetClass = TSoftClassPtr<ULCODialogueChoiceWidget>(FSoftObjectPath(TEXT("/Game/UI/NoteBook/WBP_DialogueChoice.WBP_DialogueChoice_C")));
	FallbackSpeakerName = NSLOCTEXT("LCODialogue", "FallbackSpeakerName", "NPC");
	WorkSeniorVoiceSettingsBySpeakerID.Add(WorkSeniorDialogueID, FLCODialogueVoiceSettings());
	WorkSeniorVoiceSettingsBySpeakerID.Add(ProtagonistSpeakerID, FLCODialogueVoiceSettings());
}

// 슬롯의 좌우 여백을 같게 맞추고 가로 가운데 정렬로 둔다.
// (WBP에서 한쪽에만 Padding이 들어가 있으면 가운데가 그만큼 밀려 보이기 때문)
template <typename TSlotType>
static void LCOCenterSlotSymmetric(TSlotType* InSlot)
{
	FMargin Padding = InSlot->GetPadding();
	const float Horizontal = (Padding.Left + Padding.Right) * 0.5f;
	Padding.Left = Horizontal;
	Padding.Right = Horizontal;
	InSlot->SetPadding(Padding);
	InSlot->SetHorizontalAlignment(HAlign_Center);
}

// 대사 텍스트 / 화자 이름 위젯을 부모 안에서 정확히 가로 가운데에 둔다.
static void LCOCenterDialogueWidgetSlot(UWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	UPanelSlot* Slot = Widget->Slot;
	if (UBorderSlot* BorderSlot = Cast<UBorderSlot>(Slot))
	{
		LCOCenterSlotSymmetric(BorderSlot);
	}
	else if (UVerticalBoxSlot* VBoxSlot = Cast<UVerticalBoxSlot>(Slot))
	{
		LCOCenterSlotSymmetric(VBoxSlot);
	}
	else if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(Slot))
	{
		LCOCenterSlotSymmetric(HBoxSlot);
	}
	else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slot))
	{
		LCOCenterSlotSymmetric(OverlaySlot);
	}
	else if (USizeBoxSlot* SizeBoxSlot = Cast<USizeBoxSlot>(Slot))
	{
		LCOCenterSlotSymmetric(SizeBoxSlot);
	}
}

// RichText 마크업 예약 문자 이스케이프 (대사에 < > & 가 들어가도 태그로 해석되지 않게)
static FString LCOEscapeRichText(const FString& In)
{
	FString Out = In;
	Out.ReplaceInline(TEXT("&"), TEXT("&amp;"));
	Out.ReplaceInline(TEXT("<"), TEXT("&lt;"));
	Out.ReplaceInline(TEXT(">"), TEXT("&gt;"));
	return Out;
}

void ULCODialogueWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);
	SetupSubtitleText();
	SetChoicesVisible(false);
	OnDialogueNodeEntered.AddUniqueDynamic(this, &ThisClass::HandlePhoneNodeEntered);
	OnDialogueNodeConfirmed.AddUniqueDynamic(this, &ThisClass::HandlePhoneNodeConfirmed);

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnOptionsRequested.RemoveDynamic(this, &ThisClass::HandleOptionsRequested);
		LCOPC->OnOptionsRequested.AddDynamic(this, &ThisClass::HandleOptionsRequested);
	}
}

void ULCODialogueWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindLocalizationEvents();
	RefreshVisibleText();
	ApplyContinueHintStyle();
}

void ULCODialogueWidget::ApplyContinueHintStyle()
{
	if (!Text_ContinueHint)
	{
		return;
	}

	Text_ContinueHint->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	if (bOverrideContinueHintStyle)
	{
		FSlateFontInfo Font = Text_ContinueHint->GetFont();
		Font.Size = ContinueHintFontSize;
		Text_ContinueHint->SetFont(Font);
		Text_ContinueHint->SetColorAndOpacity(FSlateColor(ContinueHintColor));
	}
}

void ULCODialogueWidget::UpdateContinueHint(float DeltaSeconds)
{
	if (!Text_ContinueHint)
	{
		return;
	}

	// 대사가 나오는 동안에도 자리를 지키되 흐리게, 다 나오면 온전히 켜짐
	// 자동 진행 / 선택지 / 전화 연출 중에는 숨김
	const bool bChoicesShown = Border_Choices && Border_Choices->GetVisibility() != ESlateVisibility::Collapsed
		&& Border_Choices->GetVisibility() != ESlateVisibility::Hidden;
	const bool bShouldShow = !ActiveNodeID.IsNone() && !bAutoAdvanceActive && !bChoicesShown && !IsPhoneProgressBlocked();
	const bool bReady = bShouldShow && !bIsTypewriting;

	const bool bGamepadHints = bShouldShow && LCOControlHints::UsesGamepad(this);
	if (bShouldShow != bContinueHintShown || bGamepadHints != bContinueHintUsesGamepad)
	{
		bContinueHintShown = bShouldShow;
		bContinueHintUsesGamepad = bGamepadHints;
		ContinueHintElapsed = 0.f;

		if (bShouldShow)
		{
			FText NextText;
			if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
			{
				NextText = LocalizationSubsystem->GetUIText(ContinueHintTextKey);
			}

			const FText KeyLabel = LCOControlHints::GetActionKeyDisplayText(this, TEXT("Interact"), EKeys::F);
			FString HintString = FString::Printf(TEXT("[%s] %s"), *KeyLabel.ToString(), *NextText.ToString());
			if (!ContinueHintArrow.IsEmpty())
			{
				HintString += TEXT(" ") + ContinueHintArrow;
			}
			if (CanFastForwardCurrentLine())
			{
				if (const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
				{
					HintString += TEXT("  /  ") + Localization->GetUIText(TEXT("DIALOGUE_HINT_SKIP_READ")).ToString();
				}
			}
			Text_ContinueHint->SetText(FText::FromString(HintString));
		}
	}

	// 기존 코드가 대사 표시 시점에 직접 보이게 바꾸므로, 매 프레임 실제 상태를 원하는 상태로 맞춤
	const ESlateVisibility WantedVisibility = bShouldShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (Text_ContinueHint->GetVisibility() != WantedVisibility)
	{
		Text_ContinueHint->SetVisibility(WantedVisibility);
	}

	if (!bContinueHintShown)
	{
		return;
	}

	constexpr float TypingOpacity = 0.3f;	// 대사 출력 중 흐린 정도
	constexpr float ReadyFadeSeconds = 0.2f;	// 다 나왔을 때 밝아지는 시간
	if (!bReady)
	{
		ContinueHintElapsed = 0.f;
		Text_ContinueHint->SetRenderOpacity(TypingOpacity);
		Text_ContinueHint->SetRenderTranslation(FVector2D::ZeroVector);
		return;
	}

	// 다 나옴: 0.2초 동안 밝아진 뒤 깜빡임 없이 켜진 채 유지
	ContinueHintElapsed += DeltaSeconds;
	const float FadeIn = FMath::Clamp(ContinueHintElapsed / ReadyFadeSeconds, 0.f, 1.f);
	Text_ContinueHint->SetRenderOpacity(FMath::Lerp(TypingOpacity, 1.f, FadeIn));
	Text_ContinueHint->SetRenderTranslation(FVector2D::ZeroVector);
}

void ULCODialogueWidget::NativeDestruct()
{
	// External removal is an interruption, never a completed company report.
	if ((ActiveDialogueID == WorkSeniorDialogueID || ActiveDialogueID == NotebookConfiscatedNodeID)
		&& !bIsClosingDialogue) CloseDialogue();
	ResetPhonePresentation();
	ClearAutoAdvanceTimer();
	ClearTypewriterTimer();
	UnbindLocalizationEvents();

	RestoreGameInputMode();

	ActiveNPC.Reset();
	Interactor.Reset();

	Super::NativeDestruct();
}

FReply ULCODialogueWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 잠금 없는 대화: 입력은 전부 게임으로
	if (bPassiveMode) return FReply::Unhandled();
	if (bWaitingForExternalInput) return FReply::Handled();
	const FKey InputKey = InKeyEvent.GetKey();
	const FKey PadPause = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("PadPause"));
	const bool bOptionsKey = InputKey == EKeys::Escape || InputKey == PadPause
#if WITH_EDITOR
		|| InputKey == EKeys::O
#endif
		;
	if (bOptionsKey && IsInViewport() && IsDialogueActive())
	{
		if (!InKeyEvent.IsRepeat())
		{
			if (ALCOPlayerController* PC = Cast<ALCOPlayerController>(GetOwningPlayer()))
			{
				StopFastForward();
				PC->RequestOptions();
			}
		}
		return FReply::Handled();
	}
	const bool bAdvanceKey = GetAdvanceKeys().Contains(InputKey);
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InputKey)
		&& (!bAdvanceKey || AreChoicesVisible()))
	{
		if (!InKeyEvent.IsRepeat()) TryCancelChoice();
		return FReply::Handled();
	}
	// 일시정지 중에는 메뉴를 닫는 입력만 통과한다.
	if (IsInViewport() && IsDialogueActive() && UGameplayStatics::IsGamePaused(this)
		&& !bOptionsKey)
	{
		StopFastForward();
		return FReply::Handled();
	}
	if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey())) bPhoneFDown = true;
	if (IsPhoneProgressBlocked())
	{
		if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()) && bTutorialOpen && PhoneOverlay
			&& PhoneOverlay->IsTutorialInputReady() && !bTutorialClosing
			&& !bTutorialNeedsFreshPress && !InKeyEvent.IsRepeat())
		{
			bTutorialHolding = true;
			TutorialHeldSeconds = 0.f;
		}
		else if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()) && bTutorialOpen && PhoneOverlay
			&& !PhoneOverlay->IsTutorialInputReady() && !bTutorialClosing)
		{
			bTutorialNeedsFreshPress = true;
		}
		return FReply::Handled();
	}
	if ((InputKey == EKeys::L || InputKey == LCOControlHints::GetDialogueLogGamepadKey(this))
		&& IsInViewport() && IsDialogueActive())
	{
		if (!InKeyEvent.IsRepeat())
		{
			if (ALCOPlayerController* PC = Cast<ALCOPlayerController>(GetOwningPlayer()))
			{
				StopFastForward();
				PC->ToggleDialogueLog();
			}
		}
		return FReply::Handled();
	}
	if (bAdvanceKey && InKeyEvent.IsRepeat()) return FReply::Handled();
	// Only dialogue/options keys and mouse input may reach focused children or game input.
	const FKey Key = InKeyEvent.GetKey();
	// 선택지가 떠 있으면 선택지 이동(↑↓ / W S)과 선택(Enter / Space)도 허용
	const bool bChoiceInput = AreChoicesVisible()
		&& (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::W || Key == EKeys::S
			|| Key == EKeys::Enter || Key == EKeys::SpaceBar
			|| Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down
			|| Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_LeftStick_Down);
	const bool bAllowedInput = bOptionsKey || bAdvanceKey || Key == EKeys::L
		|| ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key) || Key.IsMouseButton() || bChoiceInput;
	if (IsInViewport() && IsDialogueActive() && !bAllowedInput)
	{
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

bool ULCODialogueWidget::IsPhoneProgressBlocked() const
{
	return bTutorialOpen || bTutorialAwaitRelease || bPhoneFadeActive;
}

FReply ULCODialogueWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bPassiveMode) return FReply::Unhandled();
	const FKey Key = InMouseEvent.GetEffectingButton();
	if (IsInViewport() && (Key == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
		&& (AreChoicesVisible() || !GetAdvanceKeys().Contains(Key)))
	{
		TryCancelChoice();
		return FReply::Handled();
	}
	if (IsPhoneProgressBlocked()) return FReply::Handled();
	// 일시정지 중에는 대화창 / 선택지 클릭 무시
	if (IsDialogueActive() && UGameplayStatics::IsGamePaused(this)) return FReply::Handled();
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void ULCODialogueWidget::HandlePhoneNodeEntered(FName DialogueID, FName NodeID)
{
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(NodeID);
	if ((Node && Node->RowType == RowTypeChoice)
		|| (DialogueID == WorkSeniorDialogueID && (NodeID == FName(TEXT("REPORT_002"))
			|| NodeID == FName(TEXT("REPORT_004"))))) StopFastForward();
	if (DialogueID != WorkSeniorDialogueID || NodeID != FName(TEXT("REPORT_001"))) return;
	StopFastForward();
	bPhoneReport = true;
	bPhoneFadeActive = true;
	bPhoneFadeIn = false;
	PhoneFadeElapsed = 0.f;
	PhoneOverlay = CreateWidget<ULCOPhoneOverlayWidget>(GetOwningPlayer());
	if (!PhoneOverlay)
	{
		CloseDialogue();
		return;
	}
	PhoneOverlay->ConfigureFade();
	PhoneOverlay->SetFadeOpacity(0.f);
	PhoneOverlay->AddToViewport(ViewportZOrder - 1);
}

void ULCODialogueWidget::HandlePhoneNodeConfirmed(FName DialogueID, FName NodeID)
{
	if (DialogueID != WorkSeniorDialogueID) return;
	if (bPhoneReport && NodeID == FName(TEXT("REPORT_004")))
	{
		bPhoneFadeActive = true;
		bPhoneFadeIn = true;
		PhoneFadeElapsed = 0.f;
		return;
	}
	// 선배 통화에서는 감각(능력) 설명만 띄움
	// 카메라 튜토리얼: 촬영 지점 근처에 처음 갔을 때 (LCOCameraCapturePointComponent → LCOTutorialSubsystem)
	// 수첩·조합 튜토리얼: 조합 가능한 증거가 처음 생겼을 때 (LCOTutorialSubsystem)
	FName Tutorial;
	if (NodeID == FName(TEXT("FIRST_036")) || NodeID == FName(TEXT("SECOND_TUTORIAL_005"))) Tutorial = TEXT("Sense");
	if (Tutorial.IsNone()) return;
	StopFastForward();

	PhoneOverlay = CreateWidget<ULCOPhoneOverlayWidget>(GetOwningPlayer());
	if (!PhoneOverlay)
	{
		CloseDialogue();
		return;
	}
	// 픽토그램 튜토리얼 카드 (제목 / 그림 / 문구는 오버레이가 UI.csv에서 가져옴)
	PhoneOverlay->ConfigureTutorial(Tutorial);
	PhoneOverlay->SetHoldProgress(0.f);
	PhoneOverlay->AddToViewport(ViewportZOrder + 1);
	bTutorialOpen = true;
	bTutorialClosing = false;
	bTutorialNeedsFreshPress = bPhoneFDown;
	bTutorialAdvancePending = true;
	bTutorialHolding = false;
	TutorialHeldSeconds = 0.f;
	SetKeyboardFocus();
}

FReply ULCODialogueWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (ReleaseAdvanceHold(InKeyEvent.GetKey()))
	{
		return FReply::Handled();
	}
	if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, InKeyEvent.GetKey()))
	{
		bPhoneFDown = false;
		if (bTutorialClosing) return FReply::Handled();
		bTutorialHolding = false;
		bTutorialNeedsFreshPress = false;
		TutorialHeldSeconds = 0.f;
		if (PhoneOverlay && bTutorialOpen) PhoneOverlay->SetHoldProgress(0.f);
		if (bTutorialAwaitRelease)
		{
			ReleaseTutorialInput();
			return FReply::Handled();
		}
		if (bTutorialOpen) return FReply::Handled();
	}
	return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}

void ULCODialogueWidget::ReleaseTutorialInput()
{
	bTutorialAwaitRelease = false;
	const bool bResume = bTutorialAdvancePending;
	bTutorialAdvancePending = false;
	// This node was already acknowledged before opening the popup.
	if (bResume && IsDialogueActive()) AdvanceDialogue(false);
}

TArray<FKey, TInlineAllocator<6>> ULCODialogueWidget::GetAdvanceKeys() const
{
	TArray<FKey, TInlineAllocator<6>> Keys;
	Keys.Add(ULCOGameSettingsSubsystem::GetBoundKeyForWorld(this, TEXT("Interact"), EKeys::F));
	Keys.AddUnique(EKeys::Enter);
	Keys.AddUnique(EKeys::SpaceBar);
	Keys.AddUnique(EKeys::LeftMouseButton);
	Keys.AddUnique(ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("Interact")));
	Keys.AddUnique(ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("PadConfirm")));
	return Keys;
}

bool ULCODialogueWidget::CanAdvanceFromInput() const
{
	return IsInViewport() && IsDialogueActive() && !ActiveNodeID.IsNone() && !AreChoicesVisible()
		&& !bAutoAdvanceActive && !bWaitingForExternalInput && !IsPhoneProgressBlocked()
		&& !UGameplayStatics::IsGamePaused(this);
}

bool ULCODialogueWidget::BeginAdvanceHold(const FKey& Key)
{
	if (HeldAdvanceKey.IsValid() || !CanAdvanceFromInput()) return false;
	HeldAdvanceKey = Key;
	bAdvanceHoldTriggered = false;
	FastForwardElapsed = 0.f;
	return true;
}

bool ULCODialogueWidget::ReleaseAdvanceHold(const FKey& Key)
{
	if (Key != HeldAdvanceKey) return false;
	const bool bTap = !bAdvanceHoldTriggered;
	StopFastForward();
	if (ULCOGameSettingsSubsystem::IsConfirmHoldKeyForWorld(this, Key)) bPhoneFDown = false;
	if (bTap && CanAdvanceFromInput())
	{
		AdvanceFromInput();
	}
	return true;
}

void ULCODialogueWidget::StopFastForward()
{
	HeldAdvanceKey = FKey();
	bAdvanceHoldTriggered = false;
	FastForwardElapsed = 0.f;
}

void ULCODialogueWidget::TickFastForward(float DeltaSeconds)
{
	if (!HeldAdvanceKey.IsValid()) return;
	APlayerController* PC = GetOwningPlayer();
	if (!CanAdvanceFromInput() || !PC
		|| (HeldAdvanceKey.IsMouseButton() ? !HasMouseCapture() : (!HasUserFocus(PC) && !HasUserFocusedDescendants(PC))))
	{
		StopFastForward();
		return;
	}
	FastForwardElapsed += DeltaSeconds;
	const float Interval = bAdvanceHoldTriggered ? FMath::Max(0.01f, FastForwardInterval) : SkipHoldSeconds;
	if (FastForwardElapsed < Interval) return;
	bAdvanceHoldTriggered = true;
	if (!CanFastForwardCurrentLine())
	{
		StopFastForward();
		return;
	}
	// At most one existing dialogue action per tick; never catch up in an unbounded loop.
	FastForwardElapsed = 0.f;
	ClearAutoAdvanceTimer();
	AdvanceDialogue(); // Completes typing first, then advances on the next interval.
}

bool ULCODialogueWidget::CanFastForwardCurrentLine() const
{
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	return bActiveLineWasRead && Node && Node->RowType == RowTypeLine
		&& !bWaitingForExternalInput && !IsPhoneProgressBlocked()
		&& !(bPhoneReport && ActiveNodeID == FName(TEXT("REPORT_004")));
}

void ULCODialogueWidget::RecordCurrentLineAsRead()
{
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (Dialogue && Node && Node->RowType == RowTypeLine && !bIsTypewriting)
	{
		Dialogue->RecordReadDialogueLine(ActiveDialogueID, ActiveNodeID, Node->TextKey);
	}
}

void ULCODialogueWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickFastForward(InDeltaTime);
	UpdateContinueHint(InDeltaTime);

	// 대화 상대 NPC 입 움직임: NPC 대사가 타이핑되는 동안만 (주인공 / 시스템 / 내레이션 대사는 제외)
	if (ALCONPCBase* SpeakingNPC = ActiveNPC.Get())
	{
		const bool bNPCLine = !LastLineSpeakerID.IsNone() && LastLineSpeakerID != ProtagonistSpeakerID
			&& LastLineSpeakerID != SystemSpeakerID && LastLineSpeakerID != NarratorSpeakerID;
		SpeakingNPC->SetSpeakingLine(bIsTypewriting && bNPCLine);
	}
	if (bTutorialClosing && (!PhoneOverlay || PhoneOverlay->IsTutorialFadeOutFinished()))
	{
		if (PhoneOverlay) PhoneOverlay->RemoveFromParent();
		PhoneOverlay = nullptr;
		bTutorialClosing = false;
		bTutorialOpen = false;
		bTutorialAwaitRelease = true;
		// A release during fade-out is remembered, but cannot advance the dialogue early.
		if (!bPhoneFDown) ReleaseTutorialInput();
	}
	if (bTutorialOpen && !bTutorialClosing && PhoneOverlay && PhoneOverlay->IsTutorialInputReady() && bTutorialHolding)
	{
		if (!HasKeyboardFocus() || UGameplayStatics::IsGamePaused(this))
		{
			bTutorialHolding = false;
			TutorialHeldSeconds = 0.f;
			if (PhoneOverlay) PhoneOverlay->SetHoldProgress(0.f);
		}
		else
		{
			TutorialHeldSeconds += InDeltaTime;
			if (PhoneOverlay) PhoneOverlay->SetHoldProgress(TutorialHeldSeconds / FMath::Max(0.01f, TutorialHoldSeconds));
			if (TutorialHeldSeconds >= FMath::Max(0.01f, TutorialHoldSeconds))
			{
				bTutorialClosing = true;
				bTutorialHolding = false;
				PhoneOverlay->BeginTutorialFadeOut();
			}
		}
	}
	if (!bPhoneFadeActive || !PhoneOverlay || UGameplayStatics::IsGamePaused(this)) return;
	PhoneFadeElapsed += InDeltaTime;
	const float Alpha = FMath::Clamp(PhoneFadeElapsed / FMath::Max(0.01f, PhoneReportFadeSeconds), 0.f, 1.f);
	PhoneOverlay->SetFadeOpacity(bPhoneFadeIn ? 1.f - Alpha : Alpha);
	if (Alpha < 1.f) return;
	bPhoneFadeActive = false;
	if (bPhoneFadeIn)
	{
		// Normal completion is emitted only after the final acknowledgement AND fade-in.
		CompleteActiveConversation();
	}
}

void ULCODialogueWidget::ResetPhonePresentation()
{
	StopFastForward();
	if (PhoneOverlay) PhoneOverlay->RemoveFromParent();
	PhoneOverlay = nullptr;
	bTutorialOpen = false;
	bTutorialClosing = false;
	bPhoneFDown = false;
	bTutorialAwaitRelease = false;
	bTutorialHolding = false;
	bTutorialNeedsFreshPress = false;
	bTutorialAdvancePending = false;
	TutorialHeldSeconds = 0.f;
	bPhoneReport = false;
	bPhoneFadeActive = false;
	bPhoneFadeIn = false;
	PhoneFadeElapsed = 0.f;
}

FReply ULCODialogueWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bPassiveMode) return FReply::Unhandled();
	const FKey Key = InKeyEvent.GetKey();
	if (IsInViewport() && GetAdvanceKeys().Contains(Key))
	{
		if (!InKeyEvent.IsRepeat()) BeginAdvanceHold(Key);
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void ULCODialogueWidget::AdvanceFromInput()
{
	if (bIsTypewriting)
	{
		FinishTypewriter();
	}
	else
	{
		AdvanceDialogue();
	}
}

FReply ULCODialogueWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bPassiveMode) return FReply::Unhandled();
	const FKey Key = InMouseEvent.GetEffectingButton();
	if (IsInViewport() && GetAdvanceKeys().Contains(Key))
	{
		if (BeginAdvanceHold(Key))
		{
			CapturedAdvanceMouseKey = Key;
			return FReply::Handled().CaptureMouse(TakeWidget());
		}
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCODialogueWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (CanAdvanceFromInput() && GetAdvanceKeys().Contains(InMouseEvent.GetEffectingButton()))
	{
		return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	return Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
}

FReply ULCODialogueWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FKey Key = InMouseEvent.GetEffectingButton();
	if (CapturedAdvanceMouseKey.IsValid() && Key == CapturedAdvanceMouseKey)
	{
		CapturedAdvanceMouseKey = FKey();
		ReleaseAdvanceHold(Key);
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void ULCODialogueWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	CapturedAdvanceMouseKey = FKey();
	if (HeldAdvanceKey.IsMouseButton()) StopFastForward();
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

bool ULCODialogueWidget::OpenDialogue(ALCONPCBase* InNPC, AActor* InInteractor, bool bPlayFirstConversation, const FString& NodePrefix)
{
	ClosePassiveDialogueForNormal();
	if (!IsValid(InNPC))
	{
		return false;
	}

	if (InNPC->GetNPCId().IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] NPC %s has no DialogueID/NPCId."), *GetNameSafe(InNPC));
		return false;
	}

	const FName BaseNodeID = bPlayFirstConversation ? FirstNodeID : DefaultNodeID;
	const FName InitialNodeID = NodePrefix.IsEmpty() ? BaseNodeID : FName(*(NodePrefix + BaseNodeID.ToString()));
	return OpenDialogueInternal(InNPC, InInteractor, InNPC->GetNPCId(), InitialNodeID, bPlayFirstConversation);
}

bool ULCODialogueWidget::OpenDialogueByID(FName DialogueID, FName StartNodeID, AActor* InInteractor, bool bPlayFirstConversation)
{
	if (DialogueID.IsNone() || StartNodeID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] OpenDialogueByID requires DialogueID and StartNodeID (DialogueID: %s, StartNodeID: %s)"),
			*DialogueID.ToString(),
			*StartNodeID.ToString());
		return false;
	}

	ClosePassiveDialogueForNormal();

	// 진행 중인 대화를 덮어쓰지 않음
	if (IsDialogueActive())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] OpenDialogueByID ignored: dialogue '%s' is already active"), *ActiveDialogueID.ToString());
		return false;
	}

	return OpenDialogueInternal(nullptr, InInteractor, DialogueID, StartNodeID, bPlayFirstConversation);
}

bool ULCODialogueWidget::OpenPassiveDialogueByID(FName DialogueID, FName StartNodeID, float LineSeconds, ELCOPassiveDialogueInputLock InputLock)
{
	if (DialogueID.IsNone() || StartNodeID.IsNone() || IsDialogueActive())
	{
		return false;
	}

	bPassiveMode = true;
	PassiveLineSeconds = FMath::Max(0.5f, LineSeconds);

	if (!OpenDialogueInternal(nullptr, GetOwningPlayerPawn(), DialogueID, StartNodeID, false))
	{
		bPassiveMode = false;
		return false;
	}

	if (APlayerController* PC = GetOwningPlayer();
		InputLock != ELCOPassiveDialogueInputLock::None && IsPassiveDialogue() && PC && PC->IsLocalPlayerController())
	{
		InputModePlayerController = PC;
		PC->SetIgnoreMoveInput(true);
		bMoveInputBlockedByThisWidget = true;
		if (APawn* Pawn = PC->GetPawn())
		{
			if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
			{
				Movement->StopMovementImmediately();
			}
		}
		if (InputLock == ELCOPassiveDialogueInputLock::Gameplay)
		{
			PC->SetIgnoreLookInput(true);
			bLookInputBlockedByThisWidget = true;
			if (ALCOPlayerController* LCOController = Cast<ALCOPlayerController>(PC))
			{
				LCOController->SetActionRestricted(true, this);
				bActionInputBlockedByThisWidget = true;
			}
		}
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCODialogue] Passive dialogue %s / %s (%.1f s per line)"),
		*DialogueID.ToString(), *StartNodeID.ToString(), PassiveLineSeconds);
	return true;
}

void ULCODialogueWidget::ClosePassiveDialogueForNormal()
{
	if (bPassiveMode && IsDialogueActive())
	{
		// Log Test
		UE_LOG(LogTemp, Log, TEXT("[LCODialogue] Passive dialogue %s closed for normal dialogue"), *ActiveDialogueID.ToString());
		CloseDialogue(false);
	}
}

bool ULCODialogueWidget::OpenNotebookConfiscatedDialogue(ALCONPCBase* InNPC, AActor* InInteractor)
{
	ClosePassiveDialogueForNormal();
	if (!IsValid(InNPC) || !IsValid(InInteractor) || IsDialogueActive()) return false;
	return OpenDialogueInternal(InNPC, InInteractor, NotebookConfiscatedNodeID, NotebookConfiscatedNodeID, false);
}

bool ULCODialogueWidget::OpenDialogueInternal(ALCONPCBase* InNPC, AActor* InInteractor, FName DialogueID, FName InitialNodeID, bool bPlayFirstConversation)
{
	if (!bPassiveMode)
	{
		ULCODialogueSubsystem::CloseMenusForDialogue(GetOwningPlayer());
	}
	ActiveNPC = InNPC;
	Interactor = InInteractor;
	ActiveDialogueID = DialogueID;
	LastLineSpeakerID = NAME_None;
	bActiveDialogueStartedAsFirstConversation = bPlayFirstConversation;
	bActiveDialogueCompletedNormally = false;
	PendingDeferredEvents.Reset();
	bActiveDialogueIsPostT15 = false;
	bActiveDialogueConfirms407 = false;
	LastVoicePlaybackTime = -FLT_MAX;

	const bool bConfiscationOnly = ActiveDialogueID == NotebookConfiscatedNodeID;
	if (bConfiscationOnly)
	{
		// Runtime-only flow: never load or execute the original NPC's nodes.
		ActiveFlow = FLCODialogueFlow();
		VisibleChoiceTargets.Empty();
	}
	else if (!LoadFlowForDialogueID(ActiveDialogueID, IsValid(InNPC)))
	{
		ActiveNPC.Reset();
		Interactor.Reset();
		ActiveDialogueID = NAME_None;
		bActiveDialogueStartedAsFirstConversation = false;
		return false;
	}

	if (!bPlayFirstConversation && ActiveDialogueID == FName(TEXT("Bellboy")) && IsValid(InNPC)
		&& InNPC->ActorHasTag(LCOStoryIDs::BellboyArrivalTag) && !HasEvidenceToken(TEXT("E01"))
		&& ActiveFlow.Nodes.Contains(ArrivalRepeatNodeID))
	{
		InitialNodeID = ArrivalRepeatNodeID;
	}

	if (ActiveDialogueID == FName(TEXT("SeniorCleaner")) && IsValid(InNPC))
	{
		FName PreferredNode = InitialNodeID;
		if (IsConditionMet(TEXT("T15")))
		{
			PreferredNode = IsConditionMet(TEXT("SC_POST_T15_SEEN")) ? FName(TEXT("POST_T15_DEFAULT")) : FName(TEXT("POST_T15_01"));
		}
		else if (bPlayFirstConversation)
		{
			PreferredNode = IsConditionMet(TEXT("T12")) ? FName(TEXT("FIRST_T12_01")) : FirstNodeID;
		}
		else if (IsConditionMet(TEXT("T12&!SC_407_CONFIRMED"))) PreferredNode = TEXT("T12_REVISIT_01");
		else if (IsConditionMet(TEXT("SC_407_CONFIRMED"))) PreferredNode = TEXT("DEFAULT_02");
		// Older CSVs retain their original entry points.
		if (ActiveFlow.Nodes.Contains(PreferredNode)) InitialNodeID = PreferredNode;
		bActiveDialogueIsPostT15 = InitialNodeID == FName(TEXT("POST_T15_01"));
		bActiveDialogueConfirms407 = InitialNodeID == FName(TEXT("FIRST_T12_01"))
			|| InitialNodeID == FName(TEXT("T12_REVISIT_01"));
	}

	if (IsValid(InNPC))
	{
		FLCODialogueNode Confiscated;
		Confiscated.NodeID = NotebookConfiscatedNodeID;
		Confiscated.RowType = RowTypeLine;
		Confiscated.SpeakerID = NarratorSpeakerID;
		Confiscated.TextKey = TEXT("NPC_NOTEBOOK_CONFISCATED");
		Confiscated.bEndConversation = true;
		ActiveFlow.Nodes.Add(NotebookConfiscatedNodeID, MoveTemp(Confiscated));
	}

	if (!ActiveFlow.Nodes.Contains(InitialNodeID))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Initial node '%s' is missing for DialogueID '%s': %s"),
			*InitialNodeID.ToString(),
			*ActiveDialogueID.ToString(),
			*ActiveFlow.SourcePath);
		ActiveNPC.Reset();
		Interactor.Reset();
		ActiveDialogueID = NAME_None;
		ActiveFlow = FLCODialogueFlow();
		bActiveDialogueStartedAsFirstConversation = false;
		return false;
	}

	if (IsValid(InNPC) && !bPlayFirstConversation && !bConfiscationOnly)
	{
		// Register before playback so switching to this line never invalidates pointers into Nodes.
		FLCODialogueNode Fallback;
		Fallback.NodeID = NoQuestionsNodeID;
		Fallback.RowType = RowTypeLine;
		Fallback.TextKey = TEXT("NPC_NO_QUESTIONS");
		Fallback.bEndConversation = true;
		ActiveFlow.Nodes.Add(NoQuestionsNodeID, MoveTemp(Fallback));
	}

	if (!IsInViewport())
	{
		AddToViewport(ViewportZOrder);
	}

	// 잠금 없는 대화는 로그 버튼 / 상호작용 안내 차단 / 입력 모드를 건드리지 않음
	if (!bPassiveMode)
	{
		ShowDialogueLogButton();

		if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
		{
			if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
			{
				InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, true);
			}
		}

		ApplyDialogueInputMode();
	}

	StartNode(InitialNodeID);
	return true;
}

void ULCODialogueWidget::CloseDialogue(bool bEndNPCConversation)
{
	if (bIsClosingDialogue)
	{
		return;
	}

	bWaitingForExternalInput = false;
	ExternalInputOwner.Reset();
	TGuardValue<bool> ClosingGuard(bIsClosingDialogue, true);
	ResetPhonePresentation();
	++NodeActivationSerial;
	bActiveNodeConfirmed = false;

	ALCONPCBase* NPC = ActiveNPC.Get();
	if (NPC)
	{
		NPC->SetSpeakingLine(false);
	}
	const FName ClosingDialogueID = ActiveDialogueID;
	const bool bCompletedNormally = bActiveDialogueCompletedNormally;
	const bool bCompletedFirstConversation = bActiveDialogueStartedAsFirstConversation && bCompletedNormally
		&& ActiveNodeID != NotebookConfiscatedNodeID;

	// 보류한 이벤트: 정상 완료면 닫은 뒤 순서대로 처리, 아니면 버림
	TArray<FName> DeferredEventsToProcess;
	if (bCompletedNormally)
	{
		DeferredEventsToProcess = PendingDeferredEvents;
	}
	else if (PendingDeferredEvents.Num() > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCODialogue] Dialogue %s closed before completion -> %d deferred event(s) discarded"),
			*ClosingDialogueID.ToString(), PendingDeferredEvents.Num());
	}
	PendingDeferredEvents.Reset();

	ClearAutoAdvanceTimer();
	ClearTypewriterTimer();

	RestoreGameInputMode();

	ActiveNodeID = NAME_None;
	ActiveDialogueID = NAME_None;
	LastLineSpeakerID = NAME_None;
	FullTypewriterString.Empty();
	TypewriterVisibleLength = 0;
	bIsTypewriting = false;
	LastVoicePlaybackTime = -FLT_MAX;
	ActiveFlow = FLCODialogueFlow();
	VisibleChoiceTargets.Empty();
	bActiveDialogueStartedAsFirstConversation = false;
	bActiveDialogueCompletedNormally = false;
	bActiveDialogueConfirms407 = false;
	bActiveDialogueIsPostT15 = false;
	bPassiveMode = false;
	SetChoicesVisible(false);

	// 로그 창 때문에 숨긴 상태로 닫히면 다음 대화가 안 보이지 않게 되돌림
	SetHiddenByDialogueLog(false);
	if (IsInViewport())
	{
		RemoveFromParent();
	}
	HideDialogueLogButton();

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPromptSubsystem = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPromptSubsystem->NotifyBlockingWidgetVisibilityChanged(this, false);
		}
	}

	if (bEndNPCConversation && IsValid(NPC) && NPC->IsInConversation())
	{
		NPC->EndConversation();
	}

	ActiveNPC.Reset();
	Interactor.Reset();
	OnDialogueWidgetClosed.Broadcast(NPC, ClosingDialogueID, bCompletedNormally, bCompletedFirstConversation);

	// 대화 진행 기록(첫 대화 완료 등)이 반영된 뒤 이벤트를 순서대로 처리한다.
	for (const FName& DeferredEvent : DeferredEventsToProcess)
	{
		HandleDefaultDialogueEvent(DeferredEvent);
	}
}

void ULCODialogueWidget::UnbindFromOptionsInput()
{
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnOptionsRequested.RemoveDynamic(this, &ThisClass::HandleOptionsRequested);
	}
}

void ULCODialogueWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshVisibleText();
}

void ULCODialogueWidget::HandleOptionsRequested()
{
	// ESC / O는 일시정지 메뉴만 연다. 대화는 닫지 않고 메뉴 뒤에 그대로 둠
	// (예전에는 여기서 CloseDialogue → 택시 대화 등이 미완료로 끝나 진행이 막히거나 대사·보류 이벤트가 사라졌음)
	// 일시정지 중 대화 입력 차단: NativeOnKeyDown / 마우스 / 선택지에서 IsGamePaused 확인
	// 메뉴를 닫은 뒤 입력 복구: ULCOPauseMenuWidget::ClosePauseMenu → ReapplyDialogueInputAfterMenu
}

void ULCODialogueWidget::ReapplyDialogueInputAfterMenu()
{
	// 잠금 없는 대화는 메뉴를 닫아도 잠그지 않음
	if (bPassiveMode) return;
	if (bWaitingForExternalInput) return;
	if (bIsClosingDialogue || UGameplayStatics::IsGamePaused(this) || !IsInViewport() || !IsDialogueActive())
	{
		return;
	}

	APlayerController* PC = GetOwningPlayer();
	if (!PC || !PC->IsLocalPlayerController())
	{
		return;
	}

	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	if (LCOPC && (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsDialogueLogOpen())) return;

	// SetUIMode(false)는 이제 메뉴 몫만 풀어서 대화 차단은 남아 있음. 혹시 다른 곳에서 차단이 전부 풀렸을 때만 이 대화 몫을 다시 건다
	// (차단 플래그는 그대로라 대화가 끝날 때 RestoreGameInputMode가 한 번만 해제)
	if (bDialogueInputModeApplied && InputModePlayerController.Get() == PC)
	{
		if (bMoveInputBlockedByThisWidget && !PC->IsMoveInputIgnored())
		{
			PC->SetIgnoreMoveInput(true);
		}
		if (bLookInputBlockedByThisWidget && !PC->IsLookInputIgnored())
		{
			PC->SetIgnoreLookInput(true);
		}
	}

	// 입력 모드(GameAndUI + 대화 포커스)와 커서
	ApplyDialogueInputMode();

	// 선택지가 떠 있으면 첫 선택지, 아니면 대화창에 키보드 포커스 (F로 계속 진행)
	if (AreChoicesVisible())
	{
		for (int32 Index = 0; Index < ChoicesPanel->GetChildrenCount(); ++Index)
		{
			if (ULCODialogueChoiceWidget* ChoiceWidget = Cast<ULCODialogueChoiceWidget>(ChoicesPanel->GetChildAt(Index)))
			{
				ChoiceWidget->FocusChoice(/*bPlaySound*/ false);
				return;
			}
		}
	}
	SetKeyboardFocus();
}

void ULCODialogueWidget::HandleChoiceSelected(FName ChoiceID)
{
	if (IsPhoneProgressBlocked()) return;
	if (UGameplayStatics::IsGamePaused(this)) return; // 일시정지 메뉴가 열린 동안 선택 무시
	const FLCODialogueNode* CurrentNode = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (CurrentNode && TryStartNotebookConfiscatedDialogue(*CurrentNode)) return;

	const FName* TargetNodeID = VisibleChoiceTargets.Find(ChoiceID);
	if (!TargetNodeID)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice '%s' has no target in node '%s' (%s)."),
			*ChoiceID.ToString(),
			*ActiveNodeID.ToString(),
			*ActiveFlow.SourcePath);
		return;
	}

	FName SelectedTarget = *TargetNodeID;
	const FLCODialogueNode* ChoiceNode = ActiveFlow.Nodes.Find(ActiveNodeID);
	const FLCODialogueChoiceRow* Choice = ChoiceNode ? ChoiceNode->Choices.FindByPredicate([ChoiceID](const FLCODialogueChoiceRow& Row)
	{
		return Row.ChoiceID == ChoiceID;
	}) : nullptr;
	if (Choice)
	{
		if (!IsChoiceAvailable(*Choice))
		{
			RefreshChoices();
			return;
		}
		if (!Choice->AlternateCondition.IsNone() && IsConditionMet(Choice->AlternateCondition))
		{
			SelectedTarget = Choice->AlternateTargetNodeID;
		}
	}

	if (!ConfirmActiveNode()) return;

	if (ActiveDialogueID == TEXT("Manager") && SelectedTarget == TEXT("REPORT_K07_01"))
	{
		if (ULCOSaveManager* Saves = GetGameInstance()->GetSubsystem<ULCOSaveManager>())
		{
			Saves->CaptureEndingCheckpoint();
		}
	}

	// 대화 로그: 고른 선택지 한 줄 ("▶ 문장"은 로그 창에서 붙임)
	if (Choice)
	{
		if (ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this))
		{
			DialogueLog->AddChoice(Choice->ChoiceTextKey);
		}
	}

	if (IsEndNode(SelectedTarget))
	{
		CompleteActiveConversation();
		return;
	}

	StartNode(SelectedTarget);
}

bool ULCODialogueWidget::LoadFlowForDialogueID(FName DialogueID, bool bCheckNPCEntryNodes)
{
	ActiveFlow = FLCODialogueFlow();
	VisibleChoiceTargets.Empty();

	const FString FlowPath = FPaths::Combine(
		FPaths::ProjectDir(),
		TEXT("Localization"),
		FString::Printf(TEXT("DialogueFlow_%s.csv"), *DialogueID.ToString()));
	ActiveFlow.SourcePath = FlowPath;

	FString CsvContent;
	if (!FFileHelper::LoadFileToString(CsvContent, *FlowPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Failed to load dialogue flow CSV for DialogueID '%s': %s"),
			*DialogueID.ToString(),
			*FlowPath);
		return false;
	}

	FCsvParser CsvParser(CsvContent);
	const FCsvParser::FRows& Rows = CsvParser.GetRows();
	if (Rows.Num() <= 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Dialogue flow CSV has no data rows: %s"), *FlowPath);
		return false;
	}

	TMap<FString, int32> ColumnIndices;
	for (int32 ColumnIndex = 0; ColumnIndex < Rows[0].Num(); ++ColumnIndex)
	{
		ColumnIndices.Add(FString(Rows[0][ColumnIndex]).TrimStartAndEnd(), ColumnIndex);
	}

	const TCHAR* RequiredColumns[] =
	{
		TEXT("NodeID"),
		TEXT("RowType"),
		TEXT("SpeakerID"),
		TEXT("TextKey"),
		TEXT("NextNodeID"),
		TEXT("ChoiceID"),
		TEXT("ChoiceTextKey"),
		TEXT("ChoiceTargetNodeID"),
		TEXT("Condition"),
		TEXT("EndConversation")
	};

	for (const TCHAR* RequiredColumn : RequiredColumns)
	{
		if (!ColumnIndices.Contains(FString(RequiredColumn)))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Dialogue flow CSV is missing column '%s': %s"), RequiredColumn, *FlowPath);
			return false;
		}
	}

	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<const TCHAR*>& CsvRow = Rows[RowIndex];
		const FName NodeID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("NodeID"));
		const FName RowType = CsvCellAsName(CsvRow, ColumnIndices, TEXT("RowType"));
		if (NodeID.IsNone() || RowType.IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Skipping flow row %d with missing NodeID or RowType: %s"), RowIndex + 1, *FlowPath);
			continue;
		}

		if (RowType == RowTypeLine)
		{
			if (ActiveFlow.Nodes.Contains(NodeID))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Duplicate node '%s' at row %d: %s. Keeping the first node."),
					*NodeID.ToString(),
					RowIndex + 1,
					*FlowPath);
				continue;
			}

			FLCODialogueNode Node;
			Node.NodeID = NodeID;
			Node.RowType = RowTypeLine;
			Node.SpeakerID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("SpeakerID"));
			Node.TextKey = CsvCellAsName(CsvRow, ColumnIndices, TEXT("TextKey"));
			Node.NextNodeID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("NextNodeID"));
			Node.AlternateCondition = CsvCellAsName(CsvRow, ColumnIndices, TEXT("AlternateCondition"));
			Node.AlternateTargetNodeID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("AlternateTargetNodeID"));
			if (Node.AlternateCondition.IsNone() != Node.AlternateTargetNodeID.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Line node '%s' requires both AlternateCondition and AlternateTargetNodeID: %s"),
					*NodeID.ToString(), *FlowPath);
				return false;
			}
			Node.bEndConversation = CsvCellAsBool(CsvRow, ColumnIndices, TEXT("EndConversation"));
			// 선택 열 (없는 CSV는 그대로 동작)
			Node.UnlockFlag = CsvCellAsName(CsvRow, ColumnIndices, TEXT("UnlockFlag"));
			Node.EventID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("EventID"));
			Node.ReportKeyword = CsvCellAsName(CsvRow, ColumnIndices, TEXT("ReportKeyword"));
			Node.AutoAdvanceSeconds = CsvCellAsDuration(CsvRow, ColumnIndices, TEXT("AutoAdvanceSeconds"));
			ValidateDialogueTextKey(Node.TextKey, FString::Printf(TEXT("%s row %d"), *FlowPath, RowIndex + 1));
			ActiveFlow.Nodes.Add(NodeID, MoveTemp(Node));
		}
		else if (RowType == RowTypeChoice)
		{
			FLCODialogueNode* Node = ActiveFlow.Nodes.Find(NodeID);
			if (!Node)
			{
				FLCODialogueNode NewNode;
				NewNode.NodeID = NodeID;
				NewNode.RowType = RowTypeChoice;
				NewNode.SpeakerID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("SpeakerID"));
				Node = &ActiveFlow.Nodes.Add(NodeID, MoveTemp(NewNode));
			}
			else if (Node->RowType != RowTypeChoice)
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Node '%s' mixes Line and Choice rows at row %d: %s"),
					*NodeID.ToString(),
					RowIndex + 1,
					*FlowPath);
				continue;
			}

			FLCODialogueChoiceRow Choice;
			Choice.ChoiceID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("ChoiceID"));
			Choice.ChoiceTextKey = CsvCellAsName(CsvRow, ColumnIndices, TEXT("ChoiceTextKey"));
			Choice.ChoiceTargetNodeID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("ChoiceTargetNodeID"));
			Choice.Condition = CsvCellAsName(CsvRow, ColumnIndices, TEXT("Condition"));
			Choice.AlternateCondition = CsvCellAsName(CsvRow, ColumnIndices, TEXT("AlternateCondition"));
			Choice.AlternateTargetNodeID = CsvCellAsName(CsvRow, ColumnIndices, TEXT("AlternateTargetNodeID"));
			Choice.bEndConversation = CsvCellAsBool(CsvRow, ColumnIndices, TEXT("EndConversation"));

			if (Choice.ChoiceID.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice node '%s' has an empty ChoiceID at row %d: %s"),
					*NodeID.ToString(),
					RowIndex + 1,
					*FlowPath);
				continue;
			}

			if (!Choice.bEndConversation && Choice.ChoiceTargetNodeID.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice '%s' in node '%s' has no ChoiceTargetNodeID and does not end conversation at row %d: %s"),
					*Choice.ChoiceID.ToString(),
					*NodeID.ToString(),
					RowIndex + 1,
					*FlowPath);
			}
			if (Choice.AlternateCondition.IsNone() != Choice.AlternateTargetNodeID.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice '%s' requires both AlternateCondition and AlternateTargetNodeID: %s"),
				*Choice.ChoiceID.ToString(), *FlowPath);
				return false;
			}

			if (Node->Choices.ContainsByPredicate([&Choice](const FLCODialogueChoiceRow& ExistingChoice)
				{
					return ExistingChoice.ChoiceID == Choice.ChoiceID;
				}))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Duplicate choice '%s' in node '%s' at row %d: %s"),
					*Choice.ChoiceID.ToString(),
					*NodeID.ToString(),
					RowIndex + 1,
					*FlowPath);
				continue;
			}

			ValidateDialogueTextKey(Choice.ChoiceTextKey, FString::Printf(TEXT("%s row %d"), *FlowPath, RowIndex + 1));
			Node->Choices.Add(MoveTemp(Choice));
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Unknown RowType '%s' at row %d: %s"),
				*RowType.ToString(),
				RowIndex + 1,
				*FlowPath);
		}
	}

	TSet<FName> ValidatedSpeakerIDs;
	for (const TPair<FName, FLCODialogueNode>& NodePair : ActiveFlow.Nodes)
	{
		const FLCODialogueNode& Node = NodePair.Value;
		if (!ValidatedSpeakerIDs.Contains(Node.SpeakerID))
		{
			ValidateSpeakerNameKey(Node.SpeakerID, FString::Printf(TEXT("%s node '%s'"), *FlowPath, *Node.NodeID.ToString()));
			ValidatedSpeakerIDs.Add(Node.SpeakerID);
		}

		if (Node.RowType == RowTypeLine && !Node.bEndConversation && !Node.NextNodeID.IsNone() && !IsEndNode(Node.NextNodeID) && !ActiveFlow.Nodes.Contains(Node.NextNodeID))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Line node '%s' points to missing NextNodeID '%s': %s"),
				*Node.NodeID.ToString(),
				*Node.NextNodeID.ToString(),
				*FlowPath);
		}

		if (Node.RowType == RowTypeLine && !Node.AlternateTargetNodeID.IsNone()
			&& !IsEndNode(Node.AlternateTargetNodeID) && !ActiveFlow.Nodes.Contains(Node.AlternateTargetNodeID))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Line node '%s' points to missing AlternateTargetNodeID '%s': %s"),
				*Node.NodeID.ToString(), *Node.AlternateTargetNodeID.ToString(), *FlowPath);
		}

		if (Node.RowType == RowTypeChoice)
		{
			for (const FLCODialogueChoiceRow& Choice : Node.Choices)
			{
				if (!Choice.bEndConversation && !Choice.ChoiceTargetNodeID.IsNone() && !IsEndNode(Choice.ChoiceTargetNodeID) && !ActiveFlow.Nodes.Contains(Choice.ChoiceTargetNodeID))
				{
					UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice '%s' in node '%s' points to missing ChoiceTargetNodeID '%s': %s"),
						*Choice.ChoiceID.ToString(),
						*Node.NodeID.ToString(),
						*Choice.ChoiceTargetNodeID.ToString(),
						*FlowPath);
				}
				if (!Choice.AlternateTargetNodeID.IsNone() && !IsEndNode(Choice.AlternateTargetNodeID)
					&& !ActiveFlow.Nodes.Contains(Choice.AlternateTargetNodeID))
				{
					UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice '%s' points to missing alternate node '%s': %s"),
						*Choice.ChoiceID.ToString(), *Choice.AlternateTargetNodeID.ToString(), *FlowPath);
					return false;
				}
			}
		}
	}

	if (bCheckNPCEntryNodes)
	{
		if (!ActiveFlow.Nodes.Contains(FirstNodeID))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Dialogue flow has no FIRST_01 node: %s"), *FlowPath);
		}

		if (!ActiveFlow.Nodes.Contains(DefaultNodeID))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Dialogue flow has no DEFAULT_01 node: %s"), *FlowPath);
		}
	}

	return true;
}

bool ULCODialogueWidget::ValidateSpeakerNameKey(FName SpeakerID, const FString& Context) const
{
	if (SpeakerID == SystemSpeakerID || SpeakerID == NarratorSpeakerID) return true;

	if (SpeakerID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Missing SpeakerID in %s"), *Context);
		return false;
	}

	const FName LocalSpeakerNameKey = FName(*(SpeakerID.ToString() + TEXT("_NAME")));
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText LocalizedName = LocalizationSubsystem->GetDialogueText(LocalSpeakerNameKey);
		if (!LocalizedName.IsEmpty() && LocalizedName.ToString() != LocalSpeakerNameKey.ToString())
		{
			return true;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] SpeakerID '%s' expects localized name key '%s', but it is missing or unresolved in %s"),
		*SpeakerID.ToString(),
		*LocalSpeakerNameKey.ToString(),
		*Context);
	return false;
}

void ULCODialogueWidget::StartNode(FName NodeID)
{
	ClearAutoAdvanceTimer();
	if (IsEndNode(NodeID))
	{
		CompleteActiveConversation();
		return;
	}

	FLCODialogueNode* Node = ActiveFlow.Nodes.Find(NodeID);
	if (!Node)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Missing node '%s' in %s"), *NodeID.ToString(), *ActiveFlow.SourcePath);
		EndActiveConversation();
		return;
	}

	if (TryStartNotebookConfiscatedDialogue(*Node)) return;
	if (TryStartNoQuestionsDialogue(*Node)) return;

	ActiveNodeID = NodeID;
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	bActiveLineWasRead = Node->RowType == RowTypeLine && Dialogue
		&& Dialogue->HasReadDialogueLine(ActiveDialogueID, NodeID, Node->TextKey);
	bContinueHintShown = false;
	if (!CanFastForwardCurrentLine()) StopFastForward();
	SetChoicesVisible(false);
	VisibleChoiceTargets.Empty();
	bActiveNodeConfirmed = false;
	const uint64 EntrySerial = ++NodeActivationSerial;
	bActiveNodeEventDispatched = false;
	OnDialogueNodeEntered.Broadcast(ActiveDialogueID, ActiveNodeID);
	// Subscribers may close the UI or begin a different node/dialogue synchronously.
	if (NodeActivationSerial != EntrySerial) return;

	if (Node->RowType == RowTypeLine)
	{
		// 대화 로그: 노드에 들어올 때 한 번만 기록 (언어 변경으로 ShowCurrentLine을 다시 불러도 중복 기록 안 함)
		if (ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this))
		{
			DialogueLog->AddDialogueLine(Node->SpeakerID, Node->TextKey);
		}

		// 잠금 없는 대화는 CSV 값이 없으면 PassiveLineSeconds마다 자동 진행
		const float AutoAdvanceSeconds = Node->AutoAdvanceSeconds > 0.f ? Node->AutoAdvanceSeconds
			: (bPassiveMode ? PassiveLineSeconds : 0.f);
		bAutoAdvanceActive = AutoAdvanceSeconds > 0.f;
		ShowCurrentLine();
		if (NodeActivationSerial != EntrySerial) return;
		if (bAutoAdvanceActive)
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(AutoAdvanceTimerHandle, this,
					&ThisClass::HandleAutoAdvance, AutoAdvanceSeconds, false);
			}
		}
	}
	else if (Node->RowType == RowTypeChoice)
	{
		RefreshChoices();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Node '%s' has unsupported RowType '%s' in %s"),
			*NodeID.ToString(),
			*Node->RowType.ToString(),
			*ActiveFlow.SourcePath);
		EndActiveConversation();
	}
}

void ULCODialogueWidget::ShowCurrentLine()
{
	ClearTypewriterTimer();
	SetChoicesVisible(false);

	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (!Node || Node->RowType != RowTypeLine)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Cannot show line for node '%s' in %s"), *ActiveNodeID.ToString(), *ActiveFlow.SourcePath);
		EndActiveConversation();
		return;
	}

	LastLineSpeakerID = Node->SpeakerID;
	const uint64 DisplaySerial = NodeActivationSerial;
	const FName DisplayDialogueID = ActiveDialogueID;
	const FName DisplayNodeID = ActiveNodeID;
	const FName UnlockFlag = Node->UnlockFlag;
	const FName EventID = Node->EventID;
	RefreshSpeakerPresentation(LastLineSpeakerID);
	const FText DisplayText = ReplaceDialogueKeyPlaceholders(ResolveDialogueText(Node->TextKey));

	if (bAutoAdvanceActive)
	{
		// 연결 문구는 타이핑 없이 즉시 표시한다. 언어 변경으로 진행 타이머를 다시 시작하지 않는다.
		bIsTypewriting = false;
		const FString DisplayString = DisplayText.ToString();
		SetDialogueDisplayString(DisplayString, DisplayString.Len());
	}
	else
	{
		StartTypewriter(DisplayText);
	}

	// 증언 획득 (조건 검사 후 수첩 증언 탭에 자동 기록, 이미 있으면 무시)
	// SeniorCleaner completion states are committed by CompleteActiveConversation, never Story unlocks.
	if (NodeActivationSerial != DisplaySerial) return;
	if (!UnlockFlag.IsNone()
		&& !(ActiveDialogueID == FName(TEXT("SeniorCleaner")) && UnlockFlag.ToString().StartsWith(TEXT("SC_"))))
	{
		if (ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			StorySubsystem->TryUnlockByName(UnlockFlag);
		}
	}

	if (NodeActivationSerial != DisplaySerial) return;
	if (!EventID.IsNone() && !bActiveNodeEventDispatched)
	{
		// Mark before any inventory/delegate callback can refresh or replace the dialogue.
		bActiveNodeEventDispatched = true;
		// 인벤토리 / 상태 변경은 대화가 정상 완료될 때까지 미룸 (CloseDialogue에서 처리 / 폐기)
		// 그 외 이벤트와 OnDialogueEvent 알림은 지금처럼 이 대사에서 바로 처리
		const FString EventName = EventID.ToString();
		const bool bGiveEvent = EventName.StartsWith(TEXT("GIVE_"), ESearchCase::CaseSensitive);
		if (bGiveEvent || EventName.StartsWith(TEXT("FLAG_"), ESearchCase::CaseSensitive)
			|| EventName.StartsWith(TEXT("TAKE_"), ESearchCase::CaseSensitive))
		{
			// 다른 NPC의 기존 단일 지급 이벤트 중복 제거는 유지한다.
			if (bGiveEvent && !EventName.Contains(TEXT("*")) && ActiveDialogueID != FName(TEXT("Bartender")))
			{
				PendingDeferredEvents.AddUnique(EventID);
			}
			else
			{
				PendingDeferredEvents.Add(EventID);
			}
		}
		else
		{
			HandleDefaultDialogueEvent(EventID);
		}
		OnDialogueEvent.Broadcast(DisplayDialogueID, DisplayNodeID, EventID);
		if (NodeActivationSerial != DisplaySerial) return;
	}

	if (Text_ContinueHint)
	{
		Text_ContinueHint->SetVisibility(!bAutoAdvanceActive && !ActiveNodeID.IsNone() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULCODialogueWidget::HandleDefaultDialogueEvent(FName EventID)
{
	const FString EventName = EventID.ToString();
	const FString TutorialPrefix(TEXT("TUTORIAL_"));
	if (EventName.StartsWith(TutorialPrefix, ESearchCase::CaseSensitive))
	{
		const FName TutorialId(*EventName.RightChop(TutorialPrefix.Len()).TrimStartAndEnd());
		if (TutorialId.IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s' has no tutorial ID"), *EventName);
			return;
		}
		if (ULCOTutorialSubsystem* Tutorial = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>() : nullptr)
		{
			Tutorial->RequestTutorial(TutorialId);
		}
		return;
	}
	const FString GivePrefix(TEXT("GIVE_"));
	const FString TakePrefix(TEXT("TAKE_"));
	const FString FlagPrefix(TEXT("FLAG_"));
	if (EventName.StartsWith(FlagPrefix, ESearchCase::CaseSensitive))
	{
		const FName FlagName(*EventName.RightChop(FlagPrefix.Len()).TrimStartAndEnd());
		if (FlagName.IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s' has no state flag name"), *EventName);
			return;
		}
		if (ULCOStorySubsystem* Story = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			Story->SetStateFlag(FlagName);
		}
		return;
	}

	const bool bGiveEvent = EventName.StartsWith(GivePrefix, ESearchCase::CaseSensitive);
	const bool bTakeEvent = EventName.StartsWith(TakePrefix, ESearchCase::CaseSensitive);
	if (!bGiveEvent && !bTakeEvent) return;

	FString ItemName = EventName.RightChop(bGiveEvent ? GivePrefix.Len() : TakePrefix.Len()).TrimStartAndEnd();
	int32 Quantity = 1;
	bool bExplicitQuantity = false;
	if (bGiveEvent)
	{
		FString QuantityText;
		FString ParsedItemName;
		if (ItemName.Split(TEXT("*"), &ParsedItemName, &QuantityText))
		{
			bExplicitQuantity = true;
			ItemName = ParsedItemName.TrimStartAndEnd();
			QuantityText.TrimStartAndEndInline();
			if (!FDefaultValueHelper::ParseInt(QuantityText, Quantity) || Quantity < 1)
			{
				UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s' has an invalid item quantity; using 1"), *EventName);
				Quantity = 1;
			}
		}
	}

	const FName ItemID(*ItemName);
	if (ItemID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s' has no item ID"), *EventName);
		return;
	}

	AActor* InventoryOwner = GetOwningPlayerPawn();
	UInventoryComponent* Inventory = IsValid(InventoryOwner)
		? InventoryOwner->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		InventoryOwner = Interactor.Get();
		Inventory = IsValid(InventoryOwner)
			? InventoryOwner->FindComponentByClass<UInventoryComponent>() : nullptr;
	}
	if (!Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s': player inventory not found"), *EventName);
		return;
	}
	if (bTakeEvent)
	{
		if (!Inventory->RemoveItem(ItemID, 1))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s': item '%s' is not available to remove"),
				*EventName, *ItemID.ToString());
		}
		return;
	}
	if (!bExplicitQuantity && Inventory->HasItem(ItemID)) return;
	if (!Inventory->GetItemData(ItemID))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Event '%s': item '%s' is missing from the inventory ItemDataTable"),
			*EventName, *ItemID.ToString());
		return;
	}

	Inventory->AddItem(ItemID, Quantity);
}

bool ULCODialogueWidget::WaitForExternalInput(UObject* Owner, FName DialogueID, FName NodeID)
{
	if (!IsValid(Owner) || bWaitingForExternalInput || !bActiveNodeConfirmed
		|| ActiveDialogueID != DialogueID || ActiveNodeID != NodeID || bIsClosingDialogue) return false;
	bWaitingForExternalInput = true;
	ExternalInputOwner = Owner;
	ExternalInputNodeSerial = NodeActivationSerial;
	ClearAutoAdvanceTimer();
	StopFastForward();
	bPhoneFDown = false;
	return true;
}

void ULCODialogueWidget::ResumeExternalInput(UObject* Owner)
{
	if (!bWaitingForExternalInput || ExternalInputOwner.Get() != Owner) return;
	const bool bSameNode = IsDialogueActive() && ExternalInputNodeSerial == NodeActivationSerial;
	bWaitingForExternalInput = false;
	ExternalInputOwner.Reset();
	if (!bSameNode) return;
	if (bIsTypewriting) FinishTypewriter();
	ReapplyDialogueInputAfterMenu();
	AdvanceDialogue(false); // The waiting node was already acknowledged; do not broadcast it again.
}

bool ULCODialogueWidget::ConfirmActiveNode()
{
	if (bIsClosingDialogue || ActiveDialogueID.IsNone() || ActiveNodeID.IsNone() || bActiveNodeConfirmed) return false;
	bActiveNodeConfirmed = true;
	const uint64 ConfirmedSerial = NodeActivationSerial;
	OnDialogueNodeConfirmed.Broadcast(ActiveDialogueID, ActiveNodeID);
	return NodeActivationSerial == ConfirmedSerial && !IsPhoneProgressBlocked() && !bWaitingForExternalInput;
}

FName ULCODialogueWidget::ResolveLineNextNodeID(const FLCODialogueNode& Node) const
{
	return !Node.AlternateCondition.IsNone() && IsConditionMet(Node.AlternateCondition)
		? Node.AlternateTargetNodeID : Node.NextNodeID;
}

void ULCODialogueWidget::AdvanceDialogue(bool bPlayerConfirmed)
{
	if (bWaitingForExternalInput) return;
	if (IsPhoneProgressBlocked()) return;
	if (bAutoAdvanceActive) return;
	if (bIsTypewriting)
	{
		FinishTypewriter();
		return;
	}

	if (ActiveNodeID.IsNone())
	{
		return;
	}

	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (!Node)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Cannot advance missing node '%s' in %s"), *ActiveNodeID.ToString(), *ActiveFlow.SourcePath);
		EndActiveConversation();
		return;
	}

	if (Node->RowType == RowTypeChoice)
	{
		return;
	}

	const FName NextNodeID = Node->bEndConversation ? NAME_None : ResolveLineNextNodeID(*Node);
	RecordCurrentLineAsRead();
	if (Node->bEndConversation || IsEndNode(NextNodeID))
	{
		if (bPlayerConfirmed && !ConfirmActiveNode()) return;
		CompleteActiveConversation();
		return;
	}

	if (NextNodeID.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Line node '%s' has no NextNodeID and does not end conversation: %s"),
			*ActiveNodeID.ToString(),
			*ActiveFlow.SourcePath);
		EndActiveConversation();
		return;
	}

	if (bPlayerConfirmed && !ConfirmActiveNode()) return;
	StartNode(NextNodeID);
}

void ULCODialogueWidget::HandleAutoAdvance()
{
	if (!bAutoAdvanceActive || !IsInViewport()) return;
	bAutoAdvanceActive = false;

	// 잠금 없는 대화: 글자가 다 안 나왔어도 바로 다음 줄로
	if (bPassiveMode && bIsTypewriting)
	{
		ClearTypewriterTimer();
		bIsTypewriting = false;
	}
	AdvanceDialogue(false);
}

void ULCODialogueWidget::ClearAutoAdvanceTimer()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(AutoAdvanceTimerHandle);
	bAutoAdvanceActive = false;
}

void ULCODialogueWidget::CompleteActiveConversation()
{
	if (ActiveNodeID == NotebookConfiscatedNodeID)
	{
		// Acknowledging this line closes the UI, not the NPC's story conversation.
		CloseDialogue(true);
		return;
	}
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	const FName ReportKeyword = ActiveDialogueID == FName(TEXT("Manager")) && Node
		? Node->ReportKeyword : NAME_None;
	const bool bHasReportEvidence = !ReportKeyword.IsNone() && IsConditionMet(ReportKeyword);
	bActiveDialogueCompletedNormally = true;
	// Only the original SeniorCleaner flow can commit its completion states.
	if (ActiveDialogueID == FName(TEXT("SeniorCleaner")) && ActiveNodeID != NotebookConfiscatedNodeID)
	{
		if (ULCODialogueSubsystem* Dialogue = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>() : nullptr)
		{
			if (bActiveDialogueConfirms407) Dialogue->SetSeniorCleanerState(TEXT("SC_407_CONFIRMED"), true);
			if (ActiveNodeID == FName(TEXT("K09_FAIL_04")) || ActiveNodeID == FName(TEXT("K10_FAIL_04")))
				Dialogue->SetSeniorCleanerState(TEXT("SC_INTERROGATION_ATTEMPTED"), true);
			if (bActiveDialogueIsPostT15) Dialogue->SetSeniorCleanerState(TEXT("SC_POST_T15_SEEN"), true);
		}
	}
	CloseDialogue(true);

	// Finish the dialogue and commit its progress before an existing report API can travel/save.
	if (bHasReportEvidence && ReportKeyword == FName(TEXT("K05")))
	{
		if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			if (Story->CanReportToManager(ELCOStoryFlag::K05))
			{
				Story->ReportToManager(ELCOStoryFlag::K05);
			}
		}
	}
	else if (bHasReportEvidence && ReportKeyword == FName(TEXT("K07")))
	{
		if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
		{
			if (Story->CanReportToManager(ELCOStoryFlag::K07))
			{
				Story->ReportToManager(ELCOStoryFlag::K07);
			}
		}
	}
}

void ULCODialogueWidget::EndActiveConversation()
{
	CloseDialogue(true);
}

void ULCODialogueWidget::SetupSubtitleText()
{
	if (!Text_Dialogue || RichText_Dialogue || !WidgetTree)
	{
		return;
	}

	UPanelWidget* Parent = Text_Dialogue->GetParent();
	const int32 ChildIndex = Parent ? Parent->GetChildIndex(Text_Dialogue) : INDEX_NONE;
	if (ChildIndex == INDEX_NONE)
	{
		// 교체할 수 없는 구조면 기존 TextBlock을 가운데 정렬로만 사용
		Text_Dialogue->SetJustification(ETextJustify::Center);
		return;
	}

	// WBP에서 잡아 둔 Text_Dialogue 스타일을 그대로 복사해 Default / Hidden(투명) 스타일을 만든다.
	FRichTextStyleRow DefaultRow;
	DefaultRow.TextStyle.SetFont(Text_Dialogue->GetFont());
	DefaultRow.TextStyle.SetColorAndOpacity(Text_Dialogue->GetColorAndOpacity());
	DefaultRow.TextStyle.SetShadowOffset(Text_Dialogue->GetShadowOffset());
	DefaultRow.TextStyle.SetShadowColorAndOpacity(Text_Dialogue->GetShadowColorAndOpacity());

	FRichTextStyleRow HiddenRow = DefaultRow;
	HiddenRow.TextStyle.SetColorAndOpacity(FSlateColor(FLinearColor::Transparent));
	HiddenRow.TextStyle.SetShadowColorAndOpacity(FLinearColor::Transparent);

	UDataTable* StyleSet = NewObject<UDataTable>(this, TEXT("DialogueSubtitleStyleSet"), RF_Transient);
	StyleSet->RowStruct = FRichTextStyleRow::StaticStruct();
	StyleSet->AddRow(TEXT("Default"), DefaultRow);
	StyleSet->AddRow(TEXT("Hidden"), HiddenRow);

	URichTextBlock* RichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("RichText_DialogueSubtitle"));
	RichText->SetTextStyleSet(StyleSet);
	RichText->SetJustification(ETextJustify::Center);
	RichText->SetAutoWrapText(false);
	RichText->SetWrapTextAt(MaxDialogueLineWidth);
	RichText->SetVisibility(Text_Dialogue->GetVisibility());

	// 같은 슬롯(패딩/정렬 유지)에 RichText를 끼워 넣는다. Text_Dialogue는 트리에서 빠진다.
	// ReplaceChildAt은 WITH_EDITOR 전용이다. 초기화 단계에서 런타임 API로 같은 위치에 교체한다.
	if (!Parent->RemoveChildAt(ChildIndex) || !Parent->InsertChildAt(ChildIndex, RichText))
	{
		Text_Dialogue->SetJustification(ETextJustify::Center);
		return;
	}
	LCOCenterDialogueWidgetSlot(RichText);

	// 화자 이름도 같은 기준으로 가운데에 맞춘다.
	if (Text_SpeakerName)
	{
		Text_SpeakerName->SetJustification(ETextJustify::Center);
		LCOCenterDialogueWidgetSlot(Text_SpeakerName);
	}

	RichText_Dialogue = RichText;
}

void ULCODialogueWidget::SetDialogueDisplayString(const FString& FullString, int32 VisibleLength)
{
	VisibleLength = FMath::Clamp(VisibleLength, 0, FullString.Len());

	if (!RichText_Dialogue)
	{
		if (Text_Dialogue)
		{
			Text_Dialogue->SetText(FText::FromString(FullString.Left(VisibleLength)));
		}
		return;
	}

	// 보이는 부분은 Default, 남은 부분은 <Hidden>(투명)으로 미리 깔아 둔다.
	// 마크업 태그는 줄을 넘어갈 수 없으므로 줄 단위로 감싼다.
	FString Markup = LCOEscapeRichText(FullString.Left(VisibleLength));

	TArray<FString> HiddenLines;
	FullString.Mid(VisibleLength).ParseIntoArray(HiddenLines, TEXT("\n"), false);
	for (int32 LineIndex = 0; LineIndex < HiddenLines.Num(); ++LineIndex)
	{
		FString Line = HiddenLines[LineIndex];
		Line.ReplaceInline(TEXT("\r"), TEXT(""));
		if (!Line.IsEmpty())
		{
			Markup += TEXT("<Hidden>") + LCOEscapeRichText(Line) + TEXT("</>");
		}
		if (LineIndex < HiddenLines.Num() - 1)
		{
			Markup += TEXT("\n");
		}
	}

	RichText_Dialogue->SetText(FText::FromString(Markup));
}

void ULCODialogueWidget::StartTypewriter(const FText& FullText)
{
	ClearTypewriterTimer();

	FullTypewriterString = FullText.ToString();
	TypewriterVisibleLength = 0;
	bIsTypewriting = !FullTypewriterString.IsEmpty() && TypewriterInterval > 0.f;

	SetDialogueDisplayString(FullTypewriterString, 0);

	if (!bIsTypewriting)
	{
		FinishTypewriter();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TypewriterTimerHandle, this, &ThisClass::RevealNextTypewriterCharacter, TypewriterInterval, true);
	}
	else
	{
		FinishTypewriter();
	}
}

void ULCODialogueWidget::RevealNextTypewriterCharacter()
{
	if (!bIsTypewriting)
	{
		return;
	}

	const int32 PreviousVisibleLength = TypewriterVisibleLength;
	TypewriterVisibleLength = GetNextTypewriterIndex();

	SetDialogueDisplayString(FullTypewriterString, TypewriterVisibleLength);

	const FString RevealedCharacter = FullTypewriterString.Mid(PreviousVisibleLength, TypewriterVisibleLength - PreviousVisibleLength);
	PlayDialogueCharacterSound(RevealedCharacter);
	OnDialogueCharacterRevealed(RevealedCharacter);

	if (TypewriterVisibleLength >= FullTypewriterString.Len())
	{
		bIsTypewriting = false;
		ClearTypewriterTimer();
		HandleTypewriterCompleted();
	}
}

void ULCODialogueWidget::FinishTypewriter()
{
	const bool bShouldHandleCompletion = !ActiveNodeID.IsNone();
	ClearTypewriterTimer();
	bIsTypewriting = false;
	TypewriterVisibleLength = FullTypewriterString.Len();

	SetDialogueDisplayString(FullTypewriterString, FullTypewriterString.Len());

	if (bShouldHandleCompletion)
	{
		HandleTypewriterCompleted();
	}
}

void ULCODialogueWidget::HandleTypewriterCompleted()
{
	if (IsPhoneProgressBlocked()) return;
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (!Node || Node->bEndConversation)
	{
		return;
	}

	// Conditional lines resolve only on advance, so a preview cannot freeze or evaluate the branch early.
	if (!Node->AlternateCondition.IsNone()) return;
	const FName NextNodeID = ResolveLineNextNodeID(*Node);
	if (IsEndNode(NextNodeID)) return;
	const FLCODialogueNode* NextNode = ActiveFlow.Nodes.Find(NextNodeID);
	if (NextNode && NextNode->RowType == RowTypeChoice)
	{
		RecordCurrentLineAsRead();
		StartNode(NextNodeID);
	}
}

void ULCODialogueWidget::ClearTypewriterTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TypewriterTimerHandle);
	}
}

int32 ULCODialogueWidget::GetNextTypewriterIndex() const
{
	if (TypewriterVisibleLength >= FullTypewriterString.Len())
	{
		return FullTypewriterString.Len();
	}

	int32 NextIndex = TypewriterVisibleLength + 1;
	if (FullTypewriterString.IsValidIndex(TypewriterVisibleLength)
		&& IsHighSurrogate(FullTypewriterString[TypewriterVisibleLength])
		&& FullTypewriterString.IsValidIndex(NextIndex)
		&& IsLowSurrogate(FullTypewriterString[NextIndex]))
	{
		++NextIndex;
	}

	return FMath::Min(NextIndex, FullTypewriterString.Len());
}

void ULCODialogueWidget::TryCancelChoice()
{
	if (bWaitingForExternalInput || IsPhoneProgressBlocked() || UGameplayStatics::IsGamePaused(this)) return;
	if (ActiveDialogueID == FName(TEXT("Bellboy")) &&
		(ActiveNodeID == ArrivalRepeatNodeID || ActiveNodeID == ArrivalRepeatByeNodeID))
	{
		if (ActiveNodeID == ArrivalRepeatNodeID && bIsTypewriting) FinishTypewriter();
		AdvanceDialogue(true);
		return;
	}
	if (!AreChoicesVisible()) return;
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (!Node) return;
	for (const FLCODialogueChoiceRow& Choice : Node->Choices)
	{
		// Use the explicit BYE convention; an arbitrary terminal choice may accept a quest.
		if (Choice.ChoiceID == FName(TEXT("BYE")) && VisibleChoiceTargets.Contains(Choice.ChoiceID) && IsConditionMet(Choice.Condition))
		{
			const FName ChoiceID = Choice.ChoiceID;
			HandleChoiceSelected(ChoiceID);
			return;
		}
	}
}

bool ULCODialogueWidget::IsExitChoice(const FLCODialogueChoiceRow& Choice) const
{
	// Support the existing BYE -> BYE_01 convention and explicit end choices.
	return Choice.ChoiceID == FName(TEXT("BYE")) || Choice.bEndConversation || IsEndNode(Choice.ChoiceTargetNodeID);
}

bool ULCODialogueWidget::IsChoiceAvailable(const FLCODialogueChoiceRow& Choice) const
{
	if (!IsConditionMet(Choice.Condition)) return false;
	if (IsExitChoice(Choice)) return true;

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	FLCONotebookEntry Entry;
	// Direct testimony questions use the awarded notebook entry ID as their choice ID.
	return !Notebook || !Notebook->FindEntry(Choice.ChoiceID, Entry) || Entry.Category != ELCONotebookCategory::Testimony;
}

bool ULCODialogueWidget::HasAvailableQuestions(const FLCODialogueNode& ChoiceNode) const
{
	return ChoiceNode.Choices.ContainsByPredicate([this](const FLCODialogueChoiceRow& Choice)
	{
		return !IsExitChoice(Choice) && IsChoiceAvailable(Choice);
	});
}

bool ULCODialogueWidget::TryStartNoQuestionsDialogue(const FLCODialogueNode& Node)
{
	// Preserve preceding lines; the common confiscation gate runs at the actual choice node.
	if (IsNotebookConfiscated()) return false;
	// Only NPC repeat conversations with an actual choice step use this fallback.
	// Phone dialogue, first conversations and ordinary line-only sequences retain their flow.
	if (!ActiveNPC.IsValid() || bActiveDialogueStartedAsFirstConversation || Node.bEndConversation) return false;
	const FLCODialogueNode* ChoiceNode = Node.RowType == RowTypeChoice ? &Node : nullptr;
	if (Node.RowType == RowTypeLine && Node.UnlockFlag.IsNone() && Node.ReportKeyword.IsNone() && Node.EventID.IsNone())
	{
		// Defer conditional destinations to AdvanceDialogue; the actual choice node checks this fallback on entry.
		if (!Node.AlternateCondition.IsNone()) return false;
		const FLCODialogueNode* NextNode = ActiveFlow.Nodes.Find(ResolveLineNextNodeID(Node));
		if (NextNode && NextNode->RowType == RowTypeChoice) ChoiceNode = NextNode;
	}
	if (!ChoiceNode || HasAvailableQuestions(*ChoiceNode)) return false;
	// Keep available exit choices visible so the player decides when to leave.
	if (ChoiceNode->Choices.ContainsByPredicate([this](const FLCODialogueChoiceRow& Choice)
	{
		return IsExitChoice(Choice) && IsConditionMet(Choice.Condition);
	})) return false;

	// Feed a side-effect-free terminal line through the existing typewriter/normal-close path.
	FLCODialogueNode* Fallback = ActiveFlow.Nodes.Find(NoQuestionsNodeID);
	if (!Fallback) return false;
	Fallback->SpeakerID = Node.SpeakerID.IsNone() ? ActiveDialogueID : Node.SpeakerID;
	StartNode(NoQuestionsNodeID);
	return true;
}

void ULCODialogueWidget::RefreshChoices()
{
	const FLCODialogueNode* CurrentNode = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (CurrentNode && TryStartNotebookConfiscatedDialogue(*CurrentNode)) return;

	if (!ChoicesPanel)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Cannot display choices: ChoicesPanel is not bound (Dialogue=%s Node=%s Widget=%s)"),
			*ActiveDialogueID.ToString(), *ActiveNodeID.ToString(), *GetClass()->GetPathName());
		return;
	}

	// 지우기 전에 포커스를 대화 위젯으로 (지워진 버튼에 포커스가 남아 키 입력이 사라지지 않게)
	ReclaimFocusFromChoices();
	ChoicesPanel->ClearChildren();
	VisibleChoiceTargets.Empty();

	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (!Node || Node->RowType != RowTypeChoice)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Cannot show choices for node '%s' in %s"),
			*ActiveNodeID.ToString(),
			*ActiveFlow.SourcePath);
		SetChoicesVisible(false);
		return;
	}
	if (TryStartNoQuestionsDialogue(*Node)) return;

	// The displayed text still belongs to the last Line, including on language refresh.
	if (!LastLineSpeakerID.IsNone()) RefreshSpeakerPresentation(LastLineSpeakerID);

	TSubclassOf<ULCODialogueChoiceWidget> LoadedChoiceWidgetClass = ChoiceWidgetClass.IsNull() ? nullptr : ChoiceWidgetClass.LoadSynchronous();
	if (!LoadedChoiceWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] ChoiceWidgetClass is not configured"));
		SetChoicesVisible(false);
		return;
	}

	for (const FLCODialogueChoiceRow& Choice : Node->Choices)
	{
		if (!IsChoiceAvailable(Choice))
		{
			continue;
		}

		ULCODialogueChoiceWidget* ChoiceWidget = CreateWidget<ULCODialogueChoiceWidget>(GetOwningPlayer(), LoadedChoiceWidgetClass);
		if (!ChoiceWidget)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Failed to create choice '%s' using %s"),
				*Choice.ChoiceID.ToString(), *LoadedChoiceWidgetClass->GetPathName());
			continue;
		}

		ChoiceWidget->SetChoice(Choice.ChoiceID, ResolveDialogueText(Choice.ChoiceTextKey));
		ChoiceWidget->OnChoiceSelected.RemoveDynamic(this, &ThisClass::HandleChoiceSelected);
		ChoiceWidget->OnChoiceSelected.AddDynamic(this, &ThisClass::HandleChoiceSelected);
		ChoicesPanel->AddChild(ChoiceWidget);

		VisibleChoiceTargets.Add(Choice.ChoiceID, Choice.bEndConversation ? EndNodeID : Choice.ChoiceTargetNodeID);
	}

	if (VisibleChoiceTargets.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Choice node '%s' has no visible choices: %s"),
			*ActiveNodeID.ToString(),
			*ActiveFlow.SourcePath);
	}

	SetChoicesVisible(true);
	SetupChoiceNavigation();
	if (UsesActOneNotebookConditions())
	{
		// Re-measure newly added rows after revealing the previously collapsed choices border.
		InvalidateLayoutAndVolatility();
		ForceLayoutPrepass();
		UE_LOG(LogTemp, Log, TEXT("[LCODialogue] Choices displayed: Dialogue=%s Node=%s Configured=%d Visible=%d Children=%d Panel=%s Border=%s Class=%s"),
			*ActiveDialogueID.ToString(), *ActiveNodeID.ToString(), Node->Choices.Num(), VisibleChoiceTargets.Num(),
			ChoicesPanel->GetChildrenCount(), *GetNameSafe(ChoicesPanel), *GetNameSafe(Border_Choices), *LoadedChoiceWidgetClass->GetPathName());
	}
	if (Text_ContinueHint)
	{
		Text_ContinueHint->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULCODialogueWidget::RefreshVisibleText()
{
	if (!IsInViewport())
	{
		return;
	}

	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (Node && Node->RowType == RowTypeLine)
	{
		ShowCurrentLine();
	}
	else if (Node && Node->RowType == RowTypeChoice)
	{
		RefreshChoices();
	}
}

void ULCODialogueWidget::RefreshSpeakerPresentation(FName SpeakerID)
{
	if (SpeakerID == SystemSpeakerID || SpeakerID == NarratorSpeakerID)
	{
		if (Text_SpeakerName) Text_SpeakerName->SetText(FText::GetEmpty());
		if (Img_SpeakerPortrait)
		{
			Img_SpeakerPortrait->SetBrushFromTexture(nullptr, false);
			Img_SpeakerPortrait->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	if (Text_SpeakerName)
	{
		Text_SpeakerName->SetText(ResolveSpeakerName(SpeakerID));
	}
	if (!Img_SpeakerPortrait)
	{
		return;
	}

	UTexture2D* Portrait = DefaultSpeakerPortrait.Get();
	if (const TObjectPtr<UTexture2D>* SpeakerPortrait = SpeakerPortraitsBySpeakerID.Find(SpeakerID))
	{
		if (IsValid(SpeakerPortrait->Get())) Portrait = SpeakerPortrait->Get();
	}
	if (IsValid(Portrait))
	{
		// 디자이너에서 설정한 이미지 크기를 유지한다.
		Img_SpeakerPortrait->SetBrushFromTexture(Portrait, false);
		Img_SpeakerPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		// 이전 화자의 이미지가 남지 않도록 브러시도 비운다.
		Img_SpeakerPortrait->SetBrushFromTexture(nullptr, false);
		Img_SpeakerPortrait->SetVisibility(ESlateVisibility::Collapsed);
	}
}

bool ULCODialogueWidget::AreChoicesVisible() const
{
	return Border_Choices && ChoicesPanel
		&& Border_Choices->GetVisibility() == ESlateVisibility::Visible
		&& ChoicesPanel->GetChildrenCount() > 0;
}

void ULCODialogueWidget::ReclaimFocusFromChoices()
{
	// 대화가 끝나는 중이면 건드리지 않음 (끝날 때 게임 입력 모드가 포커스를 되돌림)
	if (IsInViewport() && IsDialogueActive() && ChoicesPanel && ChoicesPanel->HasFocusedDescendants())
	{
		SetKeyboardFocus();
	}
}

void ULCODialogueWidget::SetupChoiceNavigation()
{
	if (!ChoicesPanel)
	{
		return;
	}

	TArray<ULCODialogueChoiceWidget*> ChoiceWidgets;
	for (int32 Index = 0; Index < ChoicesPanel->GetChildrenCount(); ++Index)
	{
		ULCODialogueChoiceWidget* ChoiceWidget = Cast<ULCODialogueChoiceWidget>(ChoicesPanel->GetChildAt(Index));
		if (ChoiceWidget && ChoiceWidget->GetChoiceButton())
		{
			ChoiceWidgets.Add(ChoiceWidget);
		}
	}
	if (ChoiceWidgets.IsEmpty())
	{
		return;
	}

	// 위아래 끝에서 반대쪽 끝으로 순환, 좌우는 이동 없음 (방향키 / W S는 FLCONavigationConfig가 위아래 이동으로 바꿔 줌)
	const int32 Count = ChoiceWidgets.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UButton* Button = ChoiceWidgets[Index]->GetChoiceButton();
		if (Count > 1)
		{
			Button->SetNavigationRuleExplicit(EUINavigation::Up, ChoiceWidgets[(Index - 1 + Count) % Count]->GetChoiceButton());
			Button->SetNavigationRuleExplicit(EUINavigation::Down, ChoiceWidgets[(Index + 1) % Count]->GetChoiceButton());
		}
		else
		{
			Button->SetNavigationRuleBase(EUINavigation::Up, EUINavigationRule::Stop);
			Button->SetNavigationRuleBase(EUINavigation::Down, EUINavigationRule::Stop);
		}
		Button->SetNavigationRuleBase(EUINavigation::Left, EUINavigationRule::Stop);
		Button->SetNavigationRuleBase(EUINavigation::Right, EUINavigationRule::Stop);
	}

	// 첫 선택지에 포커스 (처음 자동 포커스는 소리 없음)
	ULCODialogueChoiceWidget* FirstChoice = ChoiceWidgets[0];
	FirstChoice->FocusChoice(/*bPlaySound*/ false);

	// 새로 만든 버튼은 이번 프레임에 Slate 위젯이 아직 없을 수 있어 다음 프레임에 한 번 더 (이미 선택지에 포커스가 있으면 건드리지 않음)
	if (UWorld* World = GetWorld())
	{
		TWeakObjectPtr<ULCODialogueChoiceWidget> WeakFirstChoice = FirstChoice;
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakFirstChoice]()
		{
			ULCODialogueChoiceWidget* Choice = WeakFirstChoice.Get();
			if (Choice && ChoicesPanel && Choice->GetParent() == ChoicesPanel && AreChoicesVisible()
				&& !ChoicesPanel->HasFocusedDescendants())
			{
				Choice->FocusChoice(/*bPlaySound*/ false);
			}
		}));
	}
}

void ULCODialogueWidget::SetChoicesVisible(bool bVisible)
{
	if (!bVisible)
	{
		ReclaimFocusFromChoices();
	}

	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (Border_Choices)
	{
		Border_Choices->SetVisibility(NewVisibility);
	}
	if (ChoicesPanel)
	{
		ChoicesPanel->SetVisibility(NewVisibility);
	}
}

bool ULCODialogueWidget::IsEndNode(FName NodeID) const
{
	return NodeID == EndNodeID;
}

bool ULCODialogueWidget::IsNotebookConfiscated() const
{
	const ULCODialogueSubsystem* Dialogue = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	return Dialogue && Dialogue->IsNotebookConfiscated();
}

bool ULCODialogueWidget::TryStartNotebookConfiscatedDialogue(const FLCODialogueNode& Node)
{
	if (!ActiveNPC.IsValid() || Node.RowType != RowTypeChoice || !IsNotebookConfiscated()) return false;
	SetChoicesVisible(false);
	VisibleChoiceTargets.Empty();
	if (ChoicesPanel) ChoicesPanel->ClearChildren();
	StartNode(NotebookConfiscatedNodeID);
	return true;
}

void ULCODialogueWidget::RefreshNotebookConfiscationState()
{
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (ActiveNPC.IsValid() && Node && Node->RowType == RowTypeChoice) RefreshChoices();
}

void ULCODialogueWidget::RefreshSeniorCleanerChoices()
{
	const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
	if (ActiveDialogueID == FName(TEXT("SeniorCleaner")) && Node && Node->RowType == RowTypeChoice)
		RefreshChoices();
}

bool ULCODialogueWidget::IsConditionMet(FName Condition) const
{
	static const TSet<FName> ExtendedConditionDialogueIDs = { TEXT("SeniorCleaner"), TEXT("Bartender"), TEXT("WorkSenior"), TEXT("Bellboy") };
	if (!ExtendedConditionDialogueIDs.Contains(ActiveDialogueID)) return IsSingleConditionMet(Condition);
	if (Condition.IsNone()) return true;
	TArray<FString> Terms;
	Condition.ToString().ParseIntoArray(Terms, TEXT("&"), false);
	for (FString Term : Terms)
	{
		Term.TrimStartAndEndInline();
		const bool bNegated = Term.RemoveFromStart(TEXT("!"));
		Term.TrimStartAndEndInline();
		if (Term.IsEmpty() || Term.Contains(TEXT("!"))) return false;
		const FName Token(*Term);
		bool bMet = false;
		if (ActiveDialogueID == FName(TEXT("SeniorCleaner"))
			&& (Token == FName(TEXT("NOTEBOOK_CONFISCATED")) || Term.StartsWith(TEXT("SC_"))))
		{
			const ULCODialogueSubsystem* Dialogue = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
			bMet = Dialogue && Dialogue->HasSeniorCleanerState(Token);
		}
		else bMet = IsSingleConditionMet(Token);
		if (bMet == bNegated) return false;
	}
	return !Terms.IsEmpty();
}

bool ULCODialogueWidget::IsSingleConditionMet(FName Condition) const
{
	if (Condition == FName(TEXT("C2_NotebookConfiscated")) || Condition == FName(TEXT("NOTEBOOK_CONFISCATED")))
		return IsNotebookConfiscated();
	if (Condition.IsNone())
	{
		return true;
	}

	// 현재 목표 ID (예: C2_FollowCaretaker)
	if (ActiveDialogueID == FName(TEXT("Bellboy")))
	{
		if (Condition == FName(TEXT("CARETAKER_MET")))
		{
			const ULocalPlayer* LP = GetOwningLocalPlayer();
			const ULCODialogueSubsystem* Dialogue = LP ? LP->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
			return Dialogue && Dialogue->GetCompletedFirstConversations().Contains(FName(TEXT("Caretaker")));
		}
		if (Condition == FName(TEXT("BELLBOY_OFFICE_KEY")))
		{
			const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
			return HasEvidenceToken(TEXT("Key_Office")) || (Story && Story->HasStateFlag(TEXT("OUT_BellboyChaseDone")));
		}
		if (Condition == LCOStoryIDs::BasementOutageSeen && HasEvidenceToken(TEXT("Flashlight"))) return true;
		if (Condition == FName(TEXT("C1_BellboyBasementHint")) || Condition == FName(TEXT("C1_BellboyBasementDiscussed"))
			|| Condition == FName(TEXT("C1_BellboyKeyAskedAfterOutage")))
		{
			if (PendingDeferredEvents.Contains(FName(*(FString(TEXT("FLAG_")) + Condition.ToString())))) return true;
		}
	}

	if (const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		if (Story->IsCurrentObjective(Condition)) return true;

		// 선배 통화 / 바텐더: 상태 플래그도 조건으로 사용.
		if ((ActiveDialogueID == FName(TEXT("WorkSenior")) || ActiveDialogueID == FName(TEXT("Bartender"))
			|| ActiveDialogueID == FName(TEXT("Bellboy"))) && Story->HasStateFlag(Condition)) return true;
	}

	if (UsesActOneNotebookConditions())
	{
		// T/K entries come from the persistent notebook used by deduction and save/restore.
		if (const ULCONotebookSubsystem* Notebook = GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
		{
			if (Notebook->HasEntry(Condition)) return true;
		}
		// Evidence can also be physically held. Do not treat inventory items as testimony/deductions.
		return Condition.ToString().StartsWith(TEXT("E")) && HasEvidenceToken(Condition);
	}
	return HasEvidenceToken(Condition);
}

bool ULCODialogueWidget::UsesActOneNotebookConditions() const
{
	static const TSet<FName> DialogueIDs =
	{
		TEXT("Bellboy"), TEXT("Caretaker"), TEXT("Cleaner"),
		TEXT("FrontDesk"), TEXT("Manager"), TEXT("OldProfessor"),
		TEXT("SeniorCleaner")
	};
	// Preserve the existing SigolYouth and WorkSenior condition policies.
	return DialogueIDs.Contains(ActiveDialogueID);
}

bool ULCODialogueWidget::ValidateDialogueTextKey(FName TextKey, const FString& Context) const
{
	if (TextKey.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Missing text key in %s"), *Context);
		return false;
	}

	const FText LocalizedText = ResolveDialogueText(TextKey);
	if (LocalizedText.IsEmpty() || LocalizedText.ToString() == TextKey.ToString())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCODialogue] Text key '%s' is missing or unresolved in %s"),
			*TextKey.ToString(),
			*Context);
		return false;
	}

	return true;
}

void ULCODialogueWidget::PlayDialogueCharacterSound(const FString& RevealedCharacter)
{
	if (!ShouldPlayDialogueCharacterSound(RevealedCharacter))
	{
		return;
	}

	const FLCODialogueVoiceSettings* VoiceSettings = GetActiveVoiceSettings();
	if (!VoiceSettings || !VoiceSettings->Sound)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float CurrentTime = World->GetTimeSeconds();
	if (CurrentTime - LastVoicePlaybackTime < VoiceSettings->MinPlaybackInterval)
	{
		return;
	}

	const float PitchMin = FMath::Min(VoiceSettings->PitchRandomMin, VoiceSettings->PitchRandomMax);
	const float PitchMax = FMath::Max(VoiceSettings->PitchRandomMin, VoiceSettings->PitchRandomMax);
	const float PitchMultiplier = VoiceSettings->BasePitch * FMath::FRandRange(PitchMin, PitchMax);

	LCOAudio::PlayGameplaySound2D(this, VoiceSettings->Sound, VoiceSettings->VolumeMultiplier, PitchMultiplier);
	LastVoicePlaybackTime = CurrentTime;
}

bool ULCODialogueWidget::ShouldPlayDialogueCharacterSound(const FString& RevealedCharacter) const
{
	if (RevealedCharacter.IsEmpty() || ActiveDialogueID.IsNone())
	{
		return false;
	}

	for (int32 Index = 0; Index < RevealedCharacter.Len(); ++Index)
	{
		if (!IsDialogueSilentCharacter(RevealedCharacter[Index]))
		{
			return true;
		}
	}

	return false;
}

const FLCODialogueVoiceSettings* ULCODialogueWidget::GetActiveVoiceSettings() const
{
	// Narration stays silent regardless of speaker or dialogue voice overrides.
	if (const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID))
	{
		if (Node->SpeakerID == NarratorSpeakerID) return nullptr;
	}

	if (ActiveDialogueID == WorkSeniorDialogueID)
	{
		const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID);
		if (!Node || Node->RowType != RowTypeLine || Node->SpeakerID == SystemSpeakerID
			|| Node->AutoAdvanceSeconds > 0.f)
		{
			return nullptr;
		}

		// Keep phone voices separate from the existing per-dialogue NPC settings.
		return WorkSeniorVoiceSettingsBySpeakerID.Find(Node->SpeakerID);
	}

	if (const FLCODialogueNode* Node = ActiveFlow.Nodes.Find(ActiveNodeID))
	{
		if (Node->RowType == RowTypeLine)
		{
			if (const FLCODialogueVoiceSettings* SpeakerSettings = VoiceSettingsBySpeakerID.Find(Node->SpeakerID))
			{
				// Return the entry even without Sound: an explicit silent override must not fall back.
				return SpeakerSettings;
			}
		}
	}
	return VoiceSettingsByDialogueID.Find(ActiveDialogueID);
}

void ULCODialogueWidget::BindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCODialogueWidget::UnbindLocalizationEvents()
{
	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCODialogueWidget::ApplyDialogueInputMode()
{
	APlayerController* PC = GetOwningPlayer();
	if (bDialogueInputModeApplied && InputModePlayerController.Get() != PC)
	{
		RestoreGameInputMode();
	}
	if (!PC || !PC->IsLocalPlayerController())
	{
		return;
	}

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetWidgetToFocus(TakeWidget());

	if (!bDialogueInputModeApplied)
	{
		InputModePlayerController = PC;
		bPreviousShowMouseCursor = PC->bShowMouseCursor;

		// 입력 차단은 누적된다. 기존 차단과 별개로 한 번 추가하고 종료 시 한 번만 해제한다.
		PC->SetIgnoreMoveInput(true);
		bMoveInputBlockedByThisWidget = true;
		PC->SetIgnoreLookInput(true);
		bLookInputBlockedByThisWidget = true;
	}

	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(true);
	bDialogueInputModeApplied = true;
}

void ULCODialogueWidget::RestoreGameInputMode()
{
	// OwningPlayer가 바뀌어도 실제 차단을 적용한 컨트롤러에서 해제한다.
	if (APlayerController* PC = InputModePlayerController.Get())
	{
		if (bMoveInputBlockedByThisWidget) PC->SetIgnoreMoveInput(false);
		if (bLookInputBlockedByThisWidget) PC->SetIgnoreLookInput(false);
		if (ALCOPlayerController* LCOController = Cast<ALCOPlayerController>(PC); bActionInputBlockedByThisWidget && LCOController)
		{
			LCOController->SetActionRestricted(false, this);
		}

		// 커서/모드 복구 옵션과 무관하게 위의 이동/시점 차단은 항상 정리한다.
		if (bDialogueInputModeApplied && bRestoreGameInputOnClose
			&& !(bClosingFromOptionsRequest && UGameplayStatics::IsGamePaused(this))
			&& ShouldRestoreGameOnlyInputMode(PC))
		{
			UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
			PC->SetShowMouseCursor(false);
		}
	}

	bMoveInputBlockedByThisWidget = false;
	bLookInputBlockedByThisWidget = false;
	bActionInputBlockedByThisWidget = false;
	InputModePlayerController.Reset();
	bDialogueInputModeApplied = false;
}

bool ULCODialogueWidget::ShouldRestoreGameOnlyInputMode(APlayerController* PC) const
{
	if (!PC || UGameplayStatics::IsGamePaused(this)) return false;
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC);
	return !(LCOPC && (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsDialogueLogOpen()));
}

bool ULCODialogueWidget::HasEvidenceToken(FName EvidenceID) const
{
	const AActor* InteractorActor = Interactor.Get();

	if (!IsValid(InteractorActor))
	{
		return false;
	}

	if (const UInventoryComponent* Inventory =
		InteractorActor->FindComponentByClass<UInventoryComponent>())
	{
		if (Inventory->HasItem(EvidenceID))
		{
			return true;
		}
	}

	if (const ULCONotebookSubsystem* Notebook =
		GetGameInstance()->GetSubsystem<ULCONotebookSubsystem>())
	{
		if (Notebook->HasEntry(EvidenceID))
		{
			return true;
		}
	}

	// 인벤토리와 수첩 어디에도 증거가 없으면 false 반환
	return false;
}

FText ULCODialogueWidget::ResolveDialogueText(FName Key) const
{
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		return LocalizationSubsystem->GetDialogueText(Key);
	}

	return FText::FromName(Key);
}

FText ULCODialogueWidget::ReplaceDialogueKeyPlaceholders(const FText& LocalizedText)
{
	struct FKeyPlaceholder
	{
		const TCHAR* Token;
		FName BindingName;
	};
	const FKeyPlaceholder Placeholders[] =
	{
		{ TEXT("{퀵슬롯키}"), FName(TEXT("QuickSlot")) },
		{ TEXT("{능력키}"), FName(TEXT("Sense")) },
		{ TEXT("{수첩키}"), FName(TEXT("Notebook")) }
	};
	FString DisplayString = LocalizedText.ToString();
	bool bReplaced = false;
	for (const FKeyPlaceholder& Placeholder : Placeholders)
	{
		if (DisplayString.Contains(Placeholder.Token, ESearchCase::CaseSensitive))
		{
			DisplayString.ReplaceInline(Placeholder.Token, *ResolveDialogueKeyBinding(Placeholder.BindingName), ESearchCase::CaseSensitive);
			bReplaced = true;
		}
	}
	// Preserve the original FText, including its localization history, when no token is present.
	return bReplaced ? FText::FromString(DisplayString) : LocalizedText;
}

FString ULCODialogueWidget::ResolveDialogueKeyBinding(FName BindingName)
{
	// Future Enhanced Input lookup belongs here, using the owning local player's mappings.
	// Keep these defaults as the fallback when no runtime mapping is available.
	if (BindingName == FName(TEXT("QuickSlot"))) return TEXT("Q");
	if (BindingName == FName(TEXT("Sense"))) return TEXT("Tab");
	if (BindingName == FName(TEXT("Notebook"))) return TEXT("J");
	return BindingName.ToString();
}

void ULCODialogueWidget::SetHiddenByDialogueLog(bool bHidden)
{
	if (bHidden == bHiddenByDialogueLog)
	{
		return;
	}
	bHiddenByDialogueLog = bHidden;

	if (bHidden)
	{
		VisibilityBeforeDialogueLog = GetVisibility();
		SetVisibility(ESlateVisibility::Collapsed);
		if (DialogueLogButton)
		{
			DialogueLogButton->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else
	{
		SetVisibility(VisibilityBeforeDialogueLog);
		if (DialogueLogButton)
		{
			DialogueLogButton->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
}

void ULCODialogueWidget::ShowDialogueLogButton()
{
	if (!DialogueLogButton)
	{
		DialogueLogButton = CreateWidget<ULCODialogueLogButtonWidget>(GetOwningPlayer(), ULCODialogueLogButtonWidget::StaticClass());
	}
	if (DialogueLogButton && !DialogueLogButton->IsInViewport())
	{
		// 대화창(20) / 휴대폰 튜토리얼(21) 위, 로그 창(25) 아래
		DialogueLogButton->AddToViewport(ViewportZOrder + 2);
	}
}

void ULCODialogueWidget::HideDialogueLogButton()
{
	if (DialogueLogButton && DialogueLogButton->IsInViewport())
	{
		DialogueLogButton->RemoveFromParent();
	}
}

FText ULCODialogueWidget::ResolveSpeakerName(FName SpeakerID) const
{
	if (SpeakerID == NarratorSpeakerID) return FText::GetEmpty();

	const FName LocalSpeakerNameKey = SpeakerID.IsNone() ? NAME_None : FName(*(SpeakerID.ToString() + TEXT("_NAME")));
	if (const ULCOLocalizationSubsystem* LocalizationSubsystem = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText LocalizedName = LocalizationSubsystem->GetDialogueText(LocalSpeakerNameKey);
		if (!LocalSpeakerNameKey.IsNone() && !LocalizedName.IsEmpty() && LocalizedName.ToString() != LocalSpeakerNameKey.ToString())
		{
			return LocalizedName;
		}
	}

	return FallbackSpeakerName;
}
