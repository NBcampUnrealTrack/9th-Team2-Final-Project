#include "UI/LCODialogueLogWidget.h"
#include "UI/LCOControlHints.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "UI/LCODialogueLogSubsystem.h"
#include "UI/LCODialogueWidget.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"

namespace
{
	// Localization/DialogueLog.csv 문구 (현재 언어). 못 찾으면 경고 로그를 남기고 Fallback
	FText GetLogUIText(const UUserWidget* Widget, const TCHAR* Key, const TCHAR* Fallback)
	{
		const UGameInstance* GameInstance = Widget ? Widget->GetGameInstance() : nullptr;
		if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
		{
			const FText Text = Localization->GetDialogueLogText(FName(Key));
			if (!Text.IsEmpty() && Text.ToString() != Key)
			{
				return Text;
			}
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogueLog] Missing text '%s' in Localization/DialogueLog.csv (language = %s) -> fallback '%s'"),
				Key, *Localization->GetLanguage().ToString(), Fallback);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogueLog] Localization subsystem not found for '%s' -> fallback '%s'"), Key, Fallback);
		}
		return FText::FromString(Fallback);
	}
}

ULCODialogueLogWidget::ULCODialogueLogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	BodyFontObject = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font")));
	BoldFontObject = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font")));
	SetIsFocusable(true);
}

// ======================================================================
// 열기 / 닫기
// ======================================================================

bool ULCODialogueLogWidget::CanOpenFor(APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->IsLocalController())
	{
		return false;
	}

	// 일시정지 메뉴 / 다른 로그 창 등으로 이미 멈춰 있으면 열지 않음
	if (UGameplayStatics::IsGamePaused(PlayerController))
	{
		return false;
	}

	// 인벤토리 / 수첩 / 퍼즐 등 다른 UI 창이 열려 있으면 열지 않음 (대화는 UI 모드를 쓰지 않으므로 대화 중에는 열림)
	if (const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController))
	{
		if (LCOPC->IsDialogueLogBlocked() || LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView()
			|| LCOPC->IsPhoneMenuVisible() || LCOPC->IsContainerOpen())
		{
			return false;
		}
	}

	// 로딩 중에는 열지 않음
	if (const UGameInstance* GameInstance = PlayerController->GetGameInstance())
	{
		if (const ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			if (Loading->IsLoading())
			{
				return false;
			}
		}
	}

	return true;
}

void ULCODialogueLogWidget::OpenLog()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || IsInViewport())
	{
		return;
	}

	// 열 때마다 현재 언어로 제목 / 빈 로그 문구를 다시 읽음 (닫혀 있는 동안 언어를 바꿔도 반영)
	RefreshStaticTexts();
	RebuildEntries();
	AddToViewport(ViewportZOrder);

	// 로그 창 아래로 대화창 / "[F] 다음" / 로그 버튼이 비치지 않게 숨김 (닫으면 원래대로)
	SetDialogueHidden(true);

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPrompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPrompt->NotifyBlockingWidgetVisibilityChanged(this, true);
		}
	}

	// 일시정지: 월드 타이머(글자 효과 / 자동 넘김)가 멈추고, 대화 위젯은 일시정지 중 입력(F / 클릭 / Enter / 선택지 / Ctrl)을 막음
	UGameplayStatics::SetGamePaused(this, true);

	// 메뉴와 같은 UI 모드 (커서, 이동·시점 차단 한 개 추가, 닫을 때 그 한 개만 해제)
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(true);
	}
	else
	{
		UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(PC, this, EMouseLockMode::DoNotLock, false);
		PC->SetShowMouseCursor(true);
	}

	SetKeyboardFocus();
	PendingScrollToEndFrames = 3;

	UE_LOG(LogTemp, Log, TEXT("[LCODialogueLog] Open (%d entries)"), EntryBox ? EntryBox->GetChildrenCount() : 0);
}

void ULCODialogueLogWidget::CloseLog()
{
	if (!IsInViewport())
	{
		return;
	}

	RemoveFromParent();
	PendingScrollToEndFrames = 0;
	RestoreInputAfterClose();

	UE_LOG(LogTemp, Log, TEXT("[LCODialogueLog] Close"));
}

void ULCODialogueLogWidget::RestoreInputAfterClose()
{
	APlayerController* PC = GetOwningPlayer();

	UGameplayStatics::SetGamePaused(this, false);

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(false);
	}
	else if (PC)
	{
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
		PC->SetShowMouseCursor(false);
	}

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPrompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPrompt->NotifyBlockingWidgetVisibilityChanged(this, false);
		}
	}

	// 숨긴 대화창을 먼저 다시 보이게 (보이지 않는 위젯에는 포커스를 줄 수 없음)
	SetDialogueHidden(false);

	// 대화 중에 열었으면 대화 입력 복구 (일시정지 메뉴를 닫을 때와 같은 함수)
	if (PC)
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
}

// ======================================================================
// 위젯 수명
// ======================================================================

void ULCODialogueLogWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	BuildWidgetTree();
}

void ULCODialogueLogWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 화면에 올라갈 때마다 연결 (NativeDestruct는 닫을 때마다 불려서 거기서 해제)
	if (ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this))
	{
		if (!LogChangedHandle.IsValid())
		{
			LogChangedHandle = DialogueLog->OnLogChanged.AddUObject(this, &ThisClass::HandleLogChanged);
		}
	}
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCODialogueLogWidget::NativeDestruct()
{
	PendingScrollToEndFrames = 0;

	if (ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this))
	{
		DialogueLog->OnLogChanged.Remove(LogChangedHandle);
	}
	LogChangedHandle.Reset();
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}

	Super::NativeDestruct();
}

void ULCODialogueLogWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (PendingScrollToEndFrames > 0 && LogScrollBox)
	{
		LogScrollBox->ScrollToEnd();
		--PendingScrollToEndFrames;
	}
}

FReply ULCODialogueLogWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// L / ESC: 로그 창만 닫음 (여기서 처리하므로 ESC가 일시정지 메뉴로 넘어가지 않음)
	if (Key == EKeys::L || Key == LCOControlHints::GetDialogueLogGamepadKey(this) || Key == EKeys::Escape
		|| ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
	{
		if (!InKeyEvent.IsRepeat())
		{
			CloseLog();
		}
		return FReply::Handled();
	}

	if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up
		|| Key == EKeys::Gamepad_LeftStick_Up)
	{
		ScrollBy(-KeyboardScrollStep);
		return FReply::Handled();
	}
	if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down
		|| Key == EKeys::Gamepad_LeftStick_Down)
	{
		ScrollBy(KeyboardScrollStep);
		return FReply::Handled();
	}
	if (Key == EKeys::PageUp)
	{
		ScrollBy(-KeyboardScrollStep * 5.f);
		return FReply::Handled();
	}
	if (Key == EKeys::PageDown)
	{
		ScrollBy(KeyboardScrollStep * 5.f);
		return FReply::Handled();
	}
	if (Key == EKeys::Home && LogScrollBox)
	{
		LogScrollBox->ScrollToStart();
		return FReply::Handled();
	}
	if (Key == EKeys::End && LogScrollBox)
	{
		LogScrollBox->ScrollToEnd();
		return FReply::Handled();
	}

	// 나머지 키(F / Enter / Space 등)는 로그 창이 먹어서 뒤의 대화나 게임으로 넘어가지 않게
	// 단, 닫기 버튼에 포커스가 있을 때 Enter / Space는 버튼이 먼저 처리함
	return FReply::Handled();
}

FReply ULCODialogueLogWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton())))
	{
		CloseLog();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCODialogueLogWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		CloseLog();
		return FReply::Handled();
	}
	// 창 밖 / 빈 곳 클릭이 뒤의 대화창으로 넘어가지 않게 먹고, 키보드 포커스는 로그 창에 유지
	SetKeyboardFocus();
	return FReply::Handled();
}

void ULCODialogueLogWidget::SetDialogueHidden(bool bHidden)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	TArray<UUserWidget*> DialogueWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, DialogueWidgets, ULCODialogueWidget::StaticClass(), false);
	for (UUserWidget* Widget : DialogueWidgets)
	{
		ULCODialogueWidget* Dialogue = Cast<ULCODialogueWidget>(Widget);
		if (Dialogue && Dialogue->GetOwningPlayer() == PC)
		{
			Dialogue->SetHiddenByDialogueLog(bHidden && Dialogue->IsInViewport());
		}
	}
}

void ULCODialogueLogWidget::RecalculateNameColumnWidth()
{
	// 현재 언어의 화자 이름 중 가장 긴 이름의 실제 글꼴 너비 (최소 ~ 최대 사이)
	float Widest = 0.f;
	const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Localization && FSlateApplication::IsInitialized())
	{
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		TArray<FText> SpeakerNames;
		Localization->GetAllSpeakerNames(SpeakerNames);
		for (const FText& Name : SpeakerNames)
		{
			Widest = FMath::Max(Widest, static_cast<float>(FontMeasure->Measure(Name, NameFont).X));
		}
	}
	NameColumnWidth = FMath::Clamp(FMath::CeilToFloat(Widest) + 2.f, NameColumnMinWidth, NameColumnMaxWidth);
}

void ULCODialogueLogWidget::ScrollBy(float Delta)
{
	if (!LogScrollBox)
	{
		return;
	}
	const float NewOffset = FMath::Clamp(LogScrollBox->GetScrollOffset() + Delta, 0.f, LogScrollBox->GetScrollOffsetOfEnd());
	LogScrollBox->SetScrollOffset(NewOffset);
}

void ULCODialogueLogWidget::HandleCloseClicked()
{
	CloseLog();
}

void ULCODialogueLogWidget::HandleLogChanged()
{
	// 열려 있는 동안은 게임이 멈춰 있어 거의 안 바뀌지만, 바뀌면(새 게임 등으로 비움) 다시 그림
	if (IsInViewport())
	{
		RebuildEntries();
	}
}

void ULCODialogueLogWidget::RefreshStaticTexts()
{
	if (TitleText)
	{
		TitleText->SetText(GetLogUIText(this, TEXT("DIALOGUE_LOG_TITLE"), TEXT("대화 기록")));
	}
	if (EmptyText)
	{
		EmptyText->SetText(GetLogUIText(this, TEXT("DIALOGUE_LOG_EMPTY"), TEXT("아직 기록된 대화가 없습니다.")));
	}
}

void ULCODialogueLogWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshStaticTexts();
	if (IsInViewport())
	{
		RebuildEntries();
	}
}

// ======================================================================
// 위젯 구성
// ======================================================================

UTextBlock* ULCODialogueLogWidget::MakeText(const FSlateFontInfo& Font, const FLinearColor& Color, bool bWrap)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetAutoWrapText(bWrap);
	return Text;
}

void ULCODialogueLogWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas)
	{
		return;
	}

	UObject* BodyFontAsset = BodyFontObject.LoadSynchronous();
	UObject* BoldFontAsset = BoldFontObject.LoadSynchronous();
	BodyFont = FSlateFontInfo(BodyFontAsset, 20);
	NameFont = FSlateFontInfo(BoldFontAsset ? BoldFontAsset : BodyFontAsset, 18);
	TitleFont = FSlateFontInfo(BoldFontAsset ? BoldFontAsset : BodyFontAsset, 26);

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("LogRoot"));
	WidgetTree->RootWidget = RootCanvas;

	// 화면 전체를 어둡게 덮는 반투명 배경 (뒤 화면 클릭도 막음)
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LogBackdrop"));
	Backdrop->SetBrushColor(BackdropColor);
	if (UCanvasPanelSlot* BackdropSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		BackdropSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		BackdropSlot->SetOffsets(FMargin(0.f));
	}

	// 가운데 창 (뒤로 게임 화면이 비치게 반투명)
	UBorder* Window = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LogWindow"));
	Window->SetBrushColor(WindowColor);
	Window->SetPadding(FMargin(32.f, 24.f, 24.f, 24.f));
	if (UCanvasPanelSlot* WindowSlot = RootCanvas->AddChildToCanvas(Window))
	{
		WindowSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		WindowSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		WindowSlot->SetAutoSize(false);
		WindowSlot->SetSize(WindowSize);
	}

	UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LogLayout"));
	Window->SetContent(Layout);

	// 머리글: 제목 + X 버튼 (오른쪽 위)
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LogHeader"));
	if (UVerticalBoxSlot* HeaderSlot = Layout->AddChildToVerticalBox(Header))
	{
		HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
	}

	TitleText = MakeText(TitleFont, LineTextColor, false); // 문구는 RefreshStaticTexts (열 때마다)
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(TitleText))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}

	CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("LogCloseButton"));
	CloseButton->SetBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.08f));
	// 닫기 X: 대사 본문과 같은 나눔명조
	UTextBlock* CloseLabel = MakeText(FSlateFontInfo(LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font")), 18), LineTextColor, false);
	CloseLabel->SetText(FText::FromString(TEXT("X")));
	CloseLabel->SetJustification(ETextJustify::Center);
	CloseButton->AddChild(CloseLabel);
	USizeBox* CloseSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("LogCloseSize"));
	CloseSize->SetWidthOverride(32.f);
	CloseSize->SetHeightOverride(32.f);
	CloseSize->AddChild(CloseButton);
	if (UHorizontalBoxSlot* CloseSlot = Header->AddChildToHorizontalBox(CloseSize))
	{
		CloseSlot->SetVerticalAlignment(VAlign_Center);
	}
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);

	// 본문: 세로 스크롤 (마우스 휠 / 스크롤바 드래그 / 방향키)
	LogScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("LogScrollBox"));
	LogScrollBox->SetScrollBarVisibility(ESlateVisibility::Visible);
	LogScrollBox->SetAlwaysShowScrollbar(true);
	LogScrollBox->SetScrollbarThickness(FVector2D(10.f, 10.f));
	LogScrollBox->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
	if (UVerticalBoxSlot* ScrollSlot = Layout->AddChildToVerticalBox(LogScrollBox))
	{
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	EntryBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LogEntries"));
	LogScrollBox->AddChild(EntryBox);

	EmptyText = MakeText(BodyFont, NarrationTextColor, true); // 문구는 RefreshStaticTexts (열 때마다)
	Layout->AddChildToVerticalBox(EmptyText);
}

void ULCODialogueLogWidget::RebuildEntries()
{
	if (!EntryBox)
	{
		return;
	}

	EntryBox->ClearChildren();
	RecalculateNameColumnWidth();

	const ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this);
	const int32 Count = DialogueLog ? DialogueLog->GetEntries().Num() : 0;
	if (DialogueLog)
	{
		for (const FLCODialogueLogEntry& Entry : DialogueLog->GetEntries())
		{
			AddEntryRow(Entry);
		}
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(Count == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	PendingScrollToEndFrames = FMath::Max(PendingScrollToEndFrames, 3);
}

void ULCODialogueLogWidget::AddEntryRow(const FLCODialogueLogEntry& Entry)
{
	const ULCODialogueLogSubsystem* DialogueLog = ULCODialogueLogSubsystem::Get(this);
	if (!DialogueLog)
	{
		return;
	}

	const FText Body = DialogueLog->ResolveEntryText(Entry);
	if (Body.IsEmpty())
	{
		return;
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* RowSlot = EntryBox->AddChildToVerticalBox(Row))
	{
		RowSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 18.f + FMath::Max(0.f, EntrySpacing)));
	}

	const bool bChoice = Entry.Type == ELCODialogueLogEntryType::Choice;
	const FText SpeakerName = DialogueLog->ResolveSpeakerName(Entry);
	// 나레이션 / 시스템 / 독백: 이름 칸 없이 왼쪽 끝에서 한 줄 전체 사용, 흐린 색
	const bool bNarration = Entry.Type == ELCODialogueLogEntryType::Monologue
		|| (Entry.Type == ELCODialogueLogEntryType::Line && SpeakerName.IsEmpty());

	// 왼쪽: 화자 이름 칸 (대사 / 선택지 줄만). 너비는 현재 언어 기준으로 맞춰 대사 시작 위치를 통일, 길면 칸 안에서 줄바꿈
	if (!bNarration)
	{
		USizeBox* NameBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		NameBox->SetWidthOverride(NameColumnWidth);
		if (!SpeakerName.IsEmpty())
		{
			UTextBlock* NameText = MakeText(NameFont, SpeakerNameColor, true);
			NameText->SetText(SpeakerName);
			NameBox->AddChild(NameText);
		}
		if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameBox))
		{
			NameSlot->SetVerticalAlignment(VAlign_Top);
			NameSlot->SetPadding(FMargin(0.f, 2.f, NameColumnGap, 0.f));
		}
	}

	FLinearColor BodyColor = LineTextColor;
	FText DisplayBody = Body;
	if (bChoice)
	{
		BodyColor = ChoiceTextColor;
		DisplayBody = FText::Format(FText::FromString(TEXT("▶ {0}")), Body);
	}
	else if (bNarration)
	{
		BodyColor = NarrationTextColor;
	}

	// 오른쪽: 대사 (대사 / 선택지는 이름 칸 오른쪽, 나레이션 / 독백은 왼쪽 끝부터)
	UTextBlock* BodyText = MakeText(BodyFont, BodyColor, true);
	BodyText->SetText(DisplayBody);
	if (UHorizontalBoxSlot* BodySlot = Row->AddChildToHorizontalBox(BodyText))
	{
		BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BodySlot->SetVerticalAlignment(VAlign_Top);
	}
}
