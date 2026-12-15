#include "UI/LCONotebookWidget.h"
#include "UI/LCOTutorialSubsystem.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SWidget.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "UI/LCOControlHints.h"

#include "UI/LCONotebookListItemWidget.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/Overlay.h"
#include "Components/Border.h"
#include "Components/OverlaySlot.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "UObject/UnrealType.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "UI/LCOContainerWidget.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCOObjectiveGuideSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Sound/SoundBase.h"
#include "InputCoreTypes.h"
#include "Internationalization/BreakIterator.h"
#include "Misc/ScopeExit.h"
#include "Layout/WidgetPath.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"

namespace LCONotebookWidgetPrivate
{
	// 글자 한 줄이 실제로 차지하는 높이 (글꼴 최대 높이 × 줄 높이 배율)
	// 페이지 나누기와 종이 줄 간격을 같은 값으로 맞추기 위해 사용
	float GetTextLineSpacing(const UTextBlock* TextWidget)
	{
		if (!TextWidget || !FSlateApplication::IsInitialized())
		{
			return 0.f;
		}
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const float MaxHeight = FontMeasure->GetMaxCharacterHeight(TextWidget->GetFont());
		// LineHeightPercentage는 getter가 없어 리플렉션으로 읽음 (protected UPROPERTY)
		float LineHeightPercentage = 1.f;
		if (const FFloatProperty* LineHeightProp = FindFProperty<FFloatProperty>(TextWidget->GetClass(), TEXT("LineHeightPercentage")))
		{
			LineHeightPercentage = LineHeightProp->GetPropertyValue_InContainer(TextWidget);
		}
		return MaxHeight * LineHeightPercentage;
	}

	// 실제 줄 간격에서 이 이상 커진 측정값은 레이아웃 중 오차로 보고 무시
	constexpr float MaxMeasuredLineScale = 1.08f;

	// 페이지 나눌 때 쓸 한 줄 높이
	// - 글꼴로 계산한 실제 줄 간격을 기준으로 함 (Slate가 그리는 줄 간격과 같음)
	// - 넘침 보정값(Measured)은 실제 간격의 8%까지만 반영 → 페이지가 3~4줄씩 일찍 끊기지 않고 마지막 줄까지 채움
	// - 글꼴 정보를 못 얻을 때만 위젯 기본값(Fallback) 사용
	float ResolvePageLineHeight(float Fallback, float Measured, const UTextBlock* TextWidget)
	{
		const float Spacing = GetTextLineSpacing(TextWidget);
		if (Spacing > 1.f)
		{
			return FMath::Max(Spacing, FMath::Min(Measured, Spacing * MaxMeasuredLineScale));
		}
		return FMath::Max(Fallback, Measured);
	}
}

namespace LCONotebookPage
{
	constexpr int32 EntryPage = 0;
}

// ======================================================================
// 초기화
// ======================================================================

void ULCONotebookWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 키보드: 수첩 자체도 포커스를 받을 수 있게 (목록이 비었을 때도 Tab 전환·닫기 키가 동작)
	SetIsFocusable(true);

	if (Btn_Tab_Objective)
	{
		Btn_Tab_Objective->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabObjectiveClicked);
	}
	if (Btn_Tab_Clue)
	{
		Btn_Tab_Clue->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabClueClicked);
	}
	if (Btn_Tab_Testimony)
	{
		Btn_Tab_Testimony->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabTestimonyClicked);
	}
	if (Btn_Tab_Photo)
	{
		Btn_Tab_Photo->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabPhotoClicked);
	}
	if (Btn_Close)
	{
		Btn_Close->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	}

	// 추리 탭 (선택)
	if (Btn_Tab_Deduction)
	{
		Btn_Tab_Deduction->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabDeductionClicked);
	}

	// 조합 탭 (선택)
	if (Btn_Tab_Combine)
	{
		Btn_Tab_Combine->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTabCombineClicked);
	}

	// 상세 본문 페이지 넘김 (선택)
	if (Btn_DetailPrev)
	{
		Btn_DetailPrev->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDetailPrevClicked);
	}
	if (Btn_DetailNext)
	{
		Btn_DetailNext->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDetailNextClicked);
	}
	if (Btn_ResultPrev)
	{
		Btn_ResultPrev->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResultPrevClicked);
	}
	if (Btn_ResultNext)
	{
		Btn_ResultNext->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResultNextClicked);
	}
	if (Btn_DeductionSlot1)
	{
		Btn_DeductionSlot1->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDeductionSlot1Clicked);
	}
	if (Btn_DeductionSlot2)
	{
		Btn_DeductionSlot2->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDeductionSlot2Clicked);
	}
	if (Btn_DeductionCombine)
	{
		Btn_DeductionCombine->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDeductionCombineClicked);
	}
	if (Btn_DeductionClear)
	{
		Btn_DeductionClear->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDeductionClearClicked);
	}

	// 버튼 포커스 테두리: 마우스가 올라가 있으면 숨김 (인벤토리 칸과 같은 규칙)
	{
		UButton* FrameButtons[NumFocusFrames];
		UImage* FrameImages[NumFocusFrames];
		GetFocusFrameWidgets(FrameButtons, FrameImages);
		for (UButton* Button : FrameButtons)
		{
			if (Button)
			{
				Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);
				Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);
			}
		}
		ApplyFocusFrames();
	}

	BuildCombinePage();
	BuildSearchControl(Input_EntrySearch, EntrySearchButton, EntrySearchLabel, EntrySearchFocus);
	BuildSearchControl(Input_DeductionSearch, DeductionSearchButton, DeductionSearchLabel, DeductionSearchFocus);
	if (EntrySearchButton) EntrySearchButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateEntrySearch);
	if (DeductionSearchButton) DeductionSearchButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateDeductionSearch);

	BuildEntryReader();
	BuildObjectivePage();

	if (Input_EntrySearch)
	{
		Input_EntrySearch->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleSearchTextChanged);
	}
	if (Input_DeductionSearch)
	{
		Input_DeductionSearch->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleSearchTextChanged);
	}
	SyncSearchInputs();
	ApplySearchHintText();
	RefreshStaticLabels();

	// J 키 → 수첩 토글
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnNotebookRequested.AddUniqueDynamic(this, &ThisClass::HandleNotebookRequested);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotebook] Owning Player가 LCOPlayerController가 아님 - J 키 바인딩 안 됨"));
	}

	// 수첩 내용 변경 감지
	if (ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
	{
		Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::HandleNotebookChanged);
	}
}

void ULCONotebookWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ULocalPlayer* LP = GetOwningLocalPlayer())
		if (ULCOObjectiveGuideSubsystem* Guide = LP->GetSubsystem<ULCOObjectiveGuideSubsystem>()) Guide->OnTrackedTrackChanged.AddUniqueDynamic(this, &ThisClass::HandleTrackedTrackChanged);

	// 키보드 이동이 이 창 밖(뒤에 있는 다른 위젯·게임 화면)으로 나가지 않게 네 방향 모두 막음
	// (Stop 경계: 다음 포커스 후보를 이 위젯 안쪽으로만 찾음. 안쪽에 더 갈 곳이 없으면 제자리)
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);
}

void ULCONotebookWidget::NativeDestruct()
{
	SetEditingSearch(nullptr);
	CancelReadDwell();

	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
		FocusTickerHandle.Reset();
	}

	if (ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
	{
		Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::HandleNotebookChanged);
	}

	if (ULocalPlayer* LP = GetOwningLocalPlayer())
		if (ULCOObjectiveGuideSubsystem* Guide = LP->GetSubsystem<ULCOObjectiveGuideSubsystem>()) Guide->OnTrackedTrackChanged.RemoveDynamic(this, &ThisClass::HandleTrackedTrackChanged);
	Super::NativeDestruct();
}

void ULCONotebookWidget::UnbindFromNotebookInput()
{
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		LCOPC->OnNotebookRequested.RemoveDynamic(this, &ThisClass::HandleNotebookRequested);
	}
}

ULCONotebookSubsystem* ULCONotebookWidget::GetNotebookSubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
}

// ======================================================================
// 열기 / 닫기
// ======================================================================

bool ULCONotebookWidget::IsAnyNotebookOpen(const UObject* WorldContextObject)
{
	TArray<UUserWidget*> Notebooks;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(const_cast<UObject*>(WorldContextObject), Notebooks, ULCONotebookWidget::StaticClass(), true);
	for (const UUserWidget* Widget : Notebooks)
	{
		const ULCONotebookWidget* Notebook = Cast<ULCONotebookWidget>(Widget);
		if (Notebook && Notebook->IsNotebookOpen())
		{
			return true;
		}
	}
	return false;
}

void ULCONotebookWidget::OpenNotebook()
{
	if (IsInViewport())
	{
		return;
	}

	// 다른 메뉴(일시정지, 인벤토리 등)가 열려 있으면 열지 않음
	if (UGameplayStatics::IsGamePaused(this))
	{
		return;
	}

	// 관리인에게 수첩을 압수당한 상태면 열지 않음 (관리인 방에서 되찾으면 다시 열림)
	if (const ULCOStorySubsystem* StorySubsystem = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		if (StorySubsystem->HasStateFlag(TEXT("C2_NotebookConfiscated")))
		{
			UE_LOG(LogTemp, Log, TEXT("[LCONotebookWidget] OpenNotebook ignored: notebook confiscated"));
			return;
		}
	}

	if (const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
	{
		if (LCOPC->IsInUIMode())
		{
			return;
		}
	}

	// 상자 창이 열려 있으면 먼저 닫음 (닫은 뒤 일시정지 + UI 모드 적용)
	ULCOContainerWidget::CloseAllOpenContainers(this);

	AddDebugEntriesOnce();

	AddToViewport(ViewportZOrder);
	if (bPauseGameWhileOpen)
	{
		UGameplayStatics::SetGamePaused(this, true);
	}
	SetPlayerUIMode(true);
	StartOpenAnim();

	RefreshStaticLabels();

	// 마지막으로 보던 탭으로 열기 (힌트 독백은 추리 탭에서만 - SelectTab 참고)
	SelectTab(CurrentTab);
	OnNotebookOpened();

	// 단서 조합 연습 중이면 조합 튜토 카드
	if (ULCOTutorialSubsystem* Tutorials = GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>())
	{
		Tutorials->NotifyNotebookOpened(GetOwningPlayer());
	}

	// 위의 열기 조건을 모두 통과해 실제로 열렸을 때만 소리
	PlayNotebookSound(NotebookOpenSound);
}

void ULCONotebookWidget::CloseNotebook()
{
	if (!IsInViewport())
	{
		return;
	}

	// 닫는 연출 상태만 끝냄 (모양은 건드리지 않음: 펼친 모양으로 되돌리면 지워지기 전 한 프레임 보임.
	// 다음에 열 때 StartOpenAnim에서 다시 잡음)
	BookAnimState = EBookAnimState::None;

	RemoveFromParent();

	// 닫힌 뒤에 첫 포커스·읽음 처리가 실행되지 않게
	CancelReadDwell();
	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
		FocusTickerHandle.Reset();
	}

	if (bPauseGameWhileOpen)
	{
		UGameplayStatics::SetGamePaused(this, false);
	}
	SetPlayerUIMode(false);

	// 다시 열면 빈 검색창으로 시작
	SetSearchQuery(FString(), NAME_None, false);

	OnNotebookClosed();

	// 단서 조합 연습: 조합한 뒤 닫았으면 연습 끝
	if (ULCOTutorialSubsystem* Tutorials = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>() : nullptr)
	{
		Tutorials->NotifyNotebookClosed();
	}
}

void ULCONotebookWidget::RestoreInputAfterOverlay()
{
	if (!IsInViewport()) return;
	SetPlayerUIMode(true);
	FocusInitialNextTick();
}

void ULCONotebookWidget::ToggleNotebook()
{
	if (IsInViewport())
	{
		// 토글(J 키)로 닫는 건 플레이어가 직접 닫는 경우 → 닫는 소리
		CloseNotebookByPlayer();
	}
	else
	{
		OpenNotebook();
	}
}

void ULCONotebookWidget::HandleNotebookRequested()
{
	ToggleNotebook();
}

void ULCONotebookWidget::HandleCloseClicked()
{
	CloseNotebookByPlayer();
}

void ULCONotebookWidget::CloseNotebookByPlayer()
{
	if (!IsInViewport())
	{
		return;
	}

	// 이미 닫는 연출 중이면 무시
	if (BookAnimState == EBookAnimState::Closing)
	{
		return;
	}

	// 단서 조합 연습 중 조합 전에는 닫히지 않음 (안내 독백)
	if (ULCOTutorialSubsystem* Tutorials = GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>();
		Tutorials && Tutorials->BlockNotebookCloseWithHint(this))
	{
		return;
	}

	// 표지를 덮는 연출 뒤에 닫음 (TickBookAnim에서 CloseNotebook 호출)
	if (HasBookAnim() && CloseAnimDuration > 0.f)
	{
		BookAnimState = EBookAnimState::Closing;
		PlayNotebookSound(NotebookCloseSound);
		return;
	}

	// CloseNotebook 자체는 소리 없음 (ESC 메뉴 / 압수 / 서브시스템 정리 등 다른 호출부 동작 유지)
	CloseNotebook();
	PlayNotebookSound(NotebookCloseSound);
}

// ======================================================================
// 열기 / 닫기 연출 (표지 넘김)
// ======================================================================

bool ULCONotebookWidget::HasBookAnim() const
{
	return Canvas_BookClip && Overlay_Book && Img_CoverFlap;
}

void ULCONotebookWidget::StartOpenAnim()
{
	if (!HasBookAnim() || OpenAnimDuration <= 0.f)
	{
		BookAnimState = EBookAnimState::None;
		ApplyBookAnimPose(1.f);
		return;
	}

	BookAnimState = EBookAnimState::Opening;
	BookOpenAlpha = 0.f;
	ApplyBookAnimPose(0.f);
}

void ULCONotebookWidget::TickBookAnim(float DeltaTime)
{
	if (BookAnimState == EBookAnimState::None)
	{
		return;
	}

	// 일시정지 중에도 연출은 진행 (실제 경과 시간 기준)
	DeltaTime = FMath::Min(DeltaTime, 0.05f);

	if (BookAnimState == EBookAnimState::Opening)
	{
		BookOpenAlpha = FMath::Min(1.f, BookOpenAlpha + DeltaTime / FMath::Max(OpenAnimDuration, KINDA_SMALL_NUMBER));
		ApplyBookAnimPose(BookOpenAlpha);
		if (BookOpenAlpha >= 1.f)
		{
			BookAnimState = EBookAnimState::None;
		}
		return;
	}

	BookOpenAlpha = FMath::Max(0.f, BookOpenAlpha - DeltaTime / FMath::Max(CloseAnimDuration, KINDA_SMALL_NUMBER));
	ApplyBookAnimPose(BookOpenAlpha);
	if (BookOpenAlpha <= 0.f)
	{
		CloseNotebook();
	}
}

void ULCONotebookWidget::ApplyBookAnimPose(float OpenAlpha)
{
	if (!HasBookAnim())
	{
		return;
	}

	UCanvasPanelSlot* ClipSlot = Cast<UCanvasPanelSlot>(Canvas_BookClip->Slot);
	UCanvasPanelSlot* BookSlot = Cast<UCanvasPanelSlot>(Overlay_Book->Slot);
	UCanvasPanelSlot* FlapSlot = Cast<UCanvasPanelSlot>(Img_CoverFlap->Slot);
	UCanvasPanelSlot* InnerSlot = Overlay_InnerFlap ? Cast<UCanvasPanelSlot>(Overlay_InnerFlap->Slot) : nullptr;
	if (!ClipSlot || !BookSlot || !FlapSlot)
	{
		return;
	}

	const float A = FMath::Clamp(OpenAlpha, 0.f, 1.f);
	const float HalfW = BookSize.X * 0.5f;

	// 1) 등장: 살짝 작고 투명한 상태에서 커지며 나타남
	const float Appear = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(A / 0.15f, 0.f, 1.f));

	// 2) 앞표지가 책등을 축으로 0도 → 90도 들림 (A 0.10 ~ 0.48)
	const float Lift = FMath::InterpEaseIn(0.f, 1.f, FMath::Clamp((A - 0.1f) / 0.38f, 0.f, 1.f), 1.6f);
	const float FrontWidth = FMath::Cos(Lift * UE_HALF_PI);

	// 3) 90도 → 180도: 표지 안쪽(왼쪽 페이지 붙은 면)이 왼쪽으로 내려앉음 (A 0.48 ~ 0.86)
	const float Land = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp((A - 0.48f) / 0.38f, 0.f, 1.f), 1.6f);
	const float InnerWidth = FMath::Sin(Land * UE_HALF_PI);

	// 4) 다 내려앉은 뒤 책 밖으로 튀어나온 탭이 밀려 나옴 (A 0.86 ~ 1)
	const float TabReveal = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((A - 0.86f) / 0.14f, 0.f, 1.f));

	// 5) 닫힌 책(오른쪽 절반)이 화면 가운데 → 펼치면서 책 전체가 가운데로
	const float Move = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((A - 0.1f) / 0.8f, 0.f, 1.f), 2.f);

	// 잘라 보일 왼쪽 경계: 내려앉는 표지 왼쪽 끝을 따라감 → 실제 왼쪽 내용은 표지가 다 덮은 뒤에만 보임
	float ClipLeft = HalfW * (1.f - InnerWidth);
	if (Land >= 1.f)
	{
		ClipLeft = -OpenExtraLeft * TabReveal;
	}
	if (!InnerSlot)
	{
		ClipLeft = (Land >= 1.f) ? ClipLeft : HalfW;
	}
	const float ClipWidth = BookSize.X - ClipLeft;

	ClipSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	ClipSlot->SetAlignment(FVector2D(0.f, 0.5f));
	ClipSlot->SetPosition(FVector2D(-HalfW + ClipLeft, 0.f));
	ClipSlot->SetSize(FVector2D(ClipWidth, BookSize.Y));

	BookSlot->SetAnchors(FAnchors(0.f, 0.f));
	BookSlot->SetAlignment(FVector2D::ZeroVector);
	BookSlot->SetPosition(FVector2D(-ClipLeft, 0.f));
	BookSlot->SetSize(BookSize);

	FWidgetTransform ClipTransform;
	ClipTransform.Translation = FVector2D(-HalfW * 0.5f * (1.f - Move), 0.f);
	ClipTransform.Scale = FVector2D(FMath::Lerp(0.94f, 1.f, Appear));
	Canvas_BookClip->SetRenderTransform(ClipTransform);
	Canvas_BookClip->SetRenderOpacity(Appear);

	// 표지가 들리기 전(닫힌 책)에는 앞표지만 그림 → 반투명할 때 안쪽 페이지가 비쳐 보이지 않게
	Overlay_Book->SetRenderOpacity(A > 0.1f ? 1.f : 0.f);

	// 배경 어둡게 하는 막도 같이 서서히 (닫힐 때 화면이 확 밝아지지 않게)
	if (Img_Dim)
	{
		Img_Dim->SetRenderOpacity(FMath::SmoothStep(0.f, 1.f, FMath::Clamp(A / 0.5f, 0.f, 1.f)));
	}

	// 넘어가는 면: 가로는 cos/sin 으로 줄고, 세워질수록 세로가 살짝 커져 원근감
	auto PoseFlap = [this](UWidget* Flap, float Width, const FVector2D& Pivot)
	{
		if (Width <= 0.002f)
		{
			Flap->SetVisibility(ESlateVisibility::Collapsed);
			return;
		}
		Flap->SetVisibility(ESlateVisibility::HitTestInvisible);
		Flap->SetRenderTransformPivot(Pivot);
		Flap->SetRenderScale(FVector2D(Width, 1.f + CoverFlapPerspective * (1.f - Width)));
		const float Brightness = FMath::Lerp(CoverFlapMinBrightness, 1.f, Width);
		const FLinearColor Tint(Brightness, Brightness, Brightness, 1.f);
		if (UImage* FlapImage = Cast<UImage>(Flap))
		{
			FlapImage->SetColorAndOpacity(Tint);
		}
		else if (UPanelWidget* FlapPanel = Cast<UPanelWidget>(Flap))
		{
			for (UWidget* Child : FlapPanel->GetAllChildren())
			{
				if (UImage* ChildImage = Cast<UImage>(Child))
				{
					ChildImage->SetColorAndOpacity(Tint);
				}
			}
		}
	};

	// 앞표지 (책등 = 왼쪽 끝 기준)
	FlapSlot->SetAnchors(FAnchors(0.f, 0.f));
	FlapSlot->SetAlignment(FVector2D::ZeroVector);
	FlapSlot->SetPosition(FVector2D(HalfW - ClipLeft, 0.f));
	FlapSlot->SetSize(FVector2D(HalfW, BookSize.Y));
	if (A <= 0.f)
	{
		Img_CoverFlap->SetVisibility(ESlateVisibility::HitTestInvisible);
		Img_CoverFlap->SetRenderScale(FVector2D(1.f, 1.f));
		Img_CoverFlap->SetColorAndOpacity(FLinearColor::White);
	}
	else
	{
		PoseFlap(Img_CoverFlap, Lift < 1.f ? FMath::Max(FrontWidth, 0.003f) : 0.f, FVector2D(0.f, 0.5f));
	}

	// 표지 안쪽 + 왼쪽 페이지 (책등 = 오른쪽 끝 기준)
	if (InnerSlot)
	{
		InnerSlot->SetAnchors(FAnchors(0.f, 0.f));
		InnerSlot->SetAlignment(FVector2D::ZeroVector);
		InnerSlot->SetPosition(FVector2D(-ClipLeft, 0.f));
		InnerSlot->SetSize(FVector2D(HalfW, BookSize.Y));
		PoseFlap(Overlay_InnerFlap, (Lift >= 1.f && Land < 1.f) ? FMath::Max(InnerWidth, 0.003f) : 0.f, FVector2D(1.f, 0.5f));
	}

	// 연출 중에는 탭/버튼 클릭 막음
	Canvas_BookClip->SetVisibility(A >= 1.f ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
}

// ======================================================================
// 본문 줄 맞춤: 종이 줄을 Txt_DetailDescription 글자 줄에 맞춤
// ======================================================================

void ULCONotebookWidget::UpdatePaperLineAlignment()
{
	if (CurrentTab == ELCONotebookTab::Objective)
	{
		if (!Txt_DetailDescription || !ObjectiveLeftScroll || !ObjectiveRightScroll || !FSlateApplication::IsInitialized()) return;
		const FSlateFontInfo Font = Txt_DetailDescription->GetFont();
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto AlignPage = [&](UImage* Paper, UScrollBox* Scroll, float Pitch, float FirstOffset)
		{
			if (!Paper) return;
			const FGeometry& PageGeo = Paper->GetCachedGeometry();
			const FGeometry& TextGeo = Scroll->GetCachedGeometry();
			if (PageGeo.GetLocalSize().Y <= 1.f || TextGeo.GetLocalSize().Y <= 1.f) return;
			const float Scale = FMath::Max(TextGeo.Scale, 0.01f);
			const float Baseline = (Measure->GetMaxCharacterHeight(Font, Scale) + Measure->GetBaseline(Font, Scale)) / Scale;
			const float Offset = PageGeo.AbsoluteToLocal(TextGeo.GetAbsolutePosition()).Y + FirstOffset + Baseline + PaperLineBaselineNudge
				- FMath::Fmod(Scroll->GetScrollOffset(), Pitch);
			if (UMaterialInstanceDynamic* Material = Paper->GetDynamicMaterial())
			{
				if (!ObjectiveSavedPaperLines.Contains(Paper))
					ObjectiveSavedPaperLines.Add(Paper, FVector4(
						Material->K2_GetScalarParameterValue(TEXT("LineSpacing")), Material->K2_GetScalarParameterValue(TEXT("LineOffset")),
						Material->K2_GetScalarParameterValue(TEXT("LineStart")), Material->K2_GetScalarParameterValue(TEXT("PageHeight"))));
				Material->SetScalarParameterValue(TEXT("LineSpacing"), Pitch);
				Material->SetScalarParameterValue(TEXT("LineOffset"), Offset);
				Material->SetScalarParameterValue(TEXT("LineStart"), Offset - Pitch * 0.5f);
				Material->SetScalarParameterValue(TEXT("PageHeight"), PageGeo.GetLocalSize().Y);
			}
		};
		AlignPage(Img_BookPaper, ObjectiveLeftScroll, FMath::Max(1.f, ObjectiveLeftLinePitch), ObjectiveLeftFirstLineOffset);
		AlignPage(Img_InnerFlapPage, ObjectiveLeftScroll, FMath::Max(1.f, ObjectiveLeftLinePitch), ObjectiveLeftFirstLineOffset);
		AlignPage(Img_PageRight, ObjectiveRightScroll, FMath::Max(1.f, ObjectiveRightLinePitch), ObjectiveRightFirstLineOffset);
		bObjectivePaperLinesApplied = true;
		return;
	}
	if (bObjectivePaperLinesApplied)
	{
		// Restore even if the next tab has no visible body text to realign against yet.
		for (const auto& Saved : ObjectiveSavedPaperLines)
			if (UImage* Paper = Saved.Key.Get())
				if (UMaterialInstanceDynamic* Material = Paper->GetDynamicMaterial())
				{
					Material->SetScalarParameterValue(TEXT("LineSpacing"), Saved.Value.X);
					Material->SetScalarParameterValue(TEXT("LineOffset"), Saved.Value.Y);
					Material->SetScalarParameterValue(TEXT("LineStart"), Saved.Value.Z);
					Material->SetScalarParameterValue(TEXT("PageHeight"), Saved.Value.W);
				}
		ObjectiveSavedPaperLines.Reset();
		AppliedPaperLineOffset = AppliedPaperLineSpacing = -1.f;
		bObjectivePaperLinesApplied = false;
	}

	const bool bCombineTab = CurrentTab == ELCONotebookTab::Combine;
	const bool bShowFullPageLines = bCombineTab && bCombineSummaryOnLeft;
	const UTextBlock* BodyText = bCombineTab ? Txt_DeductionResult.Get() : Txt_DetailDescription.Get();
	// The combine hint stays in place when a clue preview or a deduction result appears.
	const UTextBlock* LineAnchor = bShowFullPageLines
		? Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_CombineHint"))) : BodyText;
	if (!BodyText || !LineAnchor || !Img_PageRight || (!bEntryReaderOpen && !LineAnchor->IsVisible()))
	{
		return;
	}

	const FGeometry& TextGeo = bEntryReaderOpen ? ReaderRightBody->GetCachedGeometry() : LineAnchor->GetCachedGeometry();
	const FGeometry& PageGeo = Img_PageRight->GetCachedGeometry();
	if (TextGeo.GetLocalSize().Y <= 1.f || PageGeo.GetLocalSize().Y <= 1.f)
	{
		return;
	}

	// 글꼴 실제 줄 높이와 기준선 (Slate 단위)
	const FSlateFontInfo Font = LineAnchor->GetFont();
	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	// 화면 배율에서 픽셀 단위로 반올림된 값이 실제로 쓰이므로 배율을 넣어 재고 다시 나눔
	const float FontScale = FMath::Max(TextGeo.Scale, 0.01f);
	const float MaxHeight = FontMeasure->GetMaxCharacterHeight(Font, FontScale) / FontScale;
	const float Baseline = FontMeasure->GetBaseline(Font, FontScale) / FontScale; // 음수 (아래로 내려간 글자 길이)
	float Spacing = bEntryReaderOpen ? DetailLineHeight : LCONotebookWidgetPrivate::GetTextLineSpacing(BodyText);

	// 실제 그려진 높이 / 줄 수로 다시 잼 (페이지 나누기에서 줄마다 \n 으로 끊어 두므로 줄 수가 정확함)
	if (!bShowFullPageLines && !bEntryReaderOpen && Spacing > 1.f)
	{
		int32 LineCount = 1;
		for (const TCHAR Ch : BodyText->GetText().ToString())
		{
			if (Ch == TEXT('\n'))
			{
				++LineCount;
			}
		}
		if (LineCount >= 2)
		{
			const float Measured = TextGeo.GetLocalSize().Y / LineCount;
			if (FMath::Abs(Measured - Spacing) < Spacing * 0.08f)
			{
				Spacing = Measured;
			}
		}
	}
	if (Spacing <= 1.f)
	{
		return;
	}

	// 페이지 이미지 기준 본문 첫 줄 위치 → 첫 줄 기준선 + 보정
	// (줄 높이 배율로 늘어난 여백은 글자 아래쪽에 붙음 → 기준선 = 줄 윗변 + 글꼴 높이 + Baseline)
	const float TextTop = PageGeo.AbsoluteToLocal(TextGeo.GetAbsolutePosition()).Y;
	const float Offset = TextTop + MaxHeight + Baseline + PaperLineBaselineNudge;
	// 줄은 본문 첫 줄부터 그음 (그 위 제목 / 사진 영역은 빈 종이)
	const float LineStart = bShowFullPageLines ? 0.f : Offset - Spacing * (bEntryReaderOpen ? 1.5f : 0.5f);

	if (FMath::Abs(Offset - AppliedPaperLineOffset) < 0.25f && FMath::Abs(Spacing - AppliedPaperLineSpacing) < 0.01f
		&& FMath::Abs(LineStart - AppliedPaperLineStart) < 0.25f)
	{
		return;
	}
	AppliedPaperLineOffset = Offset;
	AppliedPaperLineSpacing = Spacing;
	AppliedPaperLineStart = LineStart;

	// 왼쪽/오른쪽 페이지는 위치·높이가 같아서 같은 값 사용
	for (UImage* Page : { Img_BookPaper.Get(), Img_PageRight.Get(), Img_InnerFlapPage.Get() })
	{
		if (!Page)
		{
			continue;
		}
		if (UMaterialInstanceDynamic* MID = Page->GetDynamicMaterial())
		{
			MID->SetScalarParameterValue(TEXT("LineSpacing"), Spacing);
			MID->SetScalarParameterValue(TEXT("LineOffset"), Offset);
			MID->SetScalarParameterValue(TEXT("LineStart"), LineStart);
			MID->SetScalarParameterValue(TEXT("PageHeight"), PageGeo.GetLocalSize().Y);
		}
	}
}

void ULCONotebookWidget::PlayNotebookSound(const TSoftObjectPtr<USoundBase>& Sound, float VolumeMultiplier)
{
	if (Sound.IsNull())
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now - LastNotebookSoundTime < NotebookSoundMinInterval)
	{
		return;
	}

	if (USoundBase* LoadedSound = Sound.LoadSynchronous())
	{
		LastNotebookSoundTime = Now;
		UGameplayStatics::PlaySound2D(this, LoadedSound, VolumeMultiplier, 1.0f, 0.0f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}

void ULCONotebookWidget::SetPlayerUIMode(bool bEnable)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}

	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PC))
	{
		LCOPC->SetUIMode(bEnable);
		return;
	}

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

void ULCONotebookWidget::AddDebugEntriesOnce()
{
	if (!bAddDebugEntries || bDebugEntriesAdded)
	{
		return;
	}

	bDebugEntriesAdded = true;

	if (ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
	{
		for (const FLCONotebookEntry& Entry : DebugEntries)
		{
			Notebook->AddEntry(Entry);
		}
	}
}

// ======================================================================
// 탭
// ======================================================================

void ULCONotebookWidget::HandleTabObjectiveClicked() { SelectTabByPlayer(ELCONotebookTab::Objective); }
void ULCONotebookWidget::HandleTabClueClicked()      { SelectTabByPlayer(ELCONotebookTab::Clue); }
void ULCONotebookWidget::HandleTabTestimonyClicked() { SelectTabByPlayer(ELCONotebookTab::Testimony); }
void ULCONotebookWidget::HandleTabPhotoClicked()     { SelectTabByPlayer(ELCONotebookTab::Photo); }
void ULCONotebookWidget::HandleTabDeductionClicked() { SelectTabByPlayer(ELCONotebookTab::Deduction); }
void ULCONotebookWidget::HandleTabCombineClicked()   { SelectTabByPlayer(ELCONotebookTab::Combine); }

void ULCONotebookWidget::SelectTabByPlayer(ELCONotebookTab NewTab)
{
	if (NewTab != CurrentTab)
	{
		PlayNotebookSound(TabChangeSound.IsNull() ? NotebookOpenSound : TabChangeSound, TabChangeSoundVolume);
	}

	SelectTab(NewTab);
}

void ULCONotebookWidget::SelectTab(ELCONotebookTab NewTab)
{
	SetEditingSearch(nullptr);
	bEntryReaderOpen = false;
	CurrentTab = NewTab;
	if (OriginalEntryDetail)
	{
		OriginalEntryDetail->SetVisibility(UsesEntryReader() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (RightEntryList)
	{
		RightEntryList->SetVisibility(UsesEntryReader() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (Panel_ObjectiveCategoryList) Panel_ObjectiveCategoryList->SetVisibility(ESlateVisibility::Collapsed);
	bObjectiveCategoryFilterActive = false;
	if (CurrentTab == ELCONotebookTab::Objective)
	{
		const ULocalPlayer* LP = GetOwningLocalPlayer();
		const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
		SelectedObjectiveTrack = Guide ? Guide->GetTrackedTrack() : ELCOObjectiveTrack::Main;
		bPreferTrackedObjectiveSelection = true;
	}
	UpdateSearchInputVisibility();

	if (CurrentTab == ELCONotebookTab::Combine)
	{
		if (Switcher_Pages)
		{
			Switcher_Pages->SetActiveWidgetIndex(DeductionPageIndex);
		}
		RebuildDeductionCandidates();
		RefreshDeductionSlots();
		ShowDeductionHintOrClear();
	}
	else
	{
		if (Switcher_Pages)
		{
			Switcher_Pages->SetActiveWidgetIndex(CurrentTab == ELCONotebookTab::Objective && ObjectivePageIndex != INDEX_NONE
				? ObjectivePageIndex : LCONotebookPage::EntryPage);
		}
		SelectedEntryIndex = INDEX_NONE;
		RebuildEntryList();
	}

	UpdatePageTitle();
	RefreshTabVisuals();
	OnTabChanged(CurrentTab);

	// 열 때·탭을 바꿀 때 첫 포커스 (선택된 항목, 없으면 첫 항목)
	FocusInitialNextTick();
}

void ULCONotebookWidget::RefreshTabVisuals()
{
	const TPair<UButton*, ELCONotebookTab> Tabs[] =
	{
		{ Btn_Tab_Objective, ELCONotebookTab::Objective },
		{ Btn_Tab_Clue,      ELCONotebookTab::Clue },
		{ Btn_Tab_Testimony, ELCONotebookTab::Testimony },
		{ Btn_Tab_Photo,     ELCONotebookTab::Photo },
		{ Btn_Tab_Deduction, ELCONotebookTab::Deduction },
		{ Btn_Tab_Combine,   ELCONotebookTab::Combine },
	};

	for (const TPair<UButton*, ELCONotebookTab>& Tab : Tabs)
	{
		UButton* Button = Tab.Key;
		if (!Button)
		{
			continue;
		}

		const bool bSelected = (Tab.Value == CurrentTab);
		// 앞면 복사본이 있으면 뒤쪽 탭은 전부 일반 모양 (선택 탭은 앞면이 덮음)
		const bool bShowSelectedOnBack = bSelected && !VerticalBox_TabsFront;
		UTexture2D* Texture = bShowSelectedOnBack ? TabSelectedTexture.Get() : TabNormalTexture.Get();
		if (Texture)
		{
			FButtonStyle Style = Button->GetStyle();
			Style.Normal.SetResourceObject(Texture);
			Style.Hovered.SetResourceObject(Texture);
			Style.Pressed.SetResourceObject(Texture);
			Button->SetStyle(Style);
		}

		Button->SetRenderTranslation(FVector2D(bShowSelectedOnBack ? SelectedTabOffsetX : 0.f, 0.f));
	}

	if (VerticalBox_TabsFront)
	{
		// 앞면 복사본 순서 (VerticalBox_TabsFront 자식 순서와 같음. 지도 탭을 없애서 enum 값과 순서가 다름)
		static const ELCONotebookTab FrontTabOrder[] =
		{
			ELCONotebookTab::Objective, ELCONotebookTab::Clue, ELCONotebookTab::Testimony, ELCONotebookTab::Photo,
			ELCONotebookTab::Deduction, ELCONotebookTab::Combine,
		};
		int32 SelectedIndex = INDEX_NONE;
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(FrontTabOrder)); ++i)
		{
			if (FrontTabOrder[i] == CurrentTab)
			{
				SelectedIndex = i;
				break;
			}
		}
		for (int32 i = 0; i < VerticalBox_TabsFront->GetChildrenCount(); ++i)
		{
			if (UWidget* Front = VerticalBox_TabsFront->GetChildAt(i))
			{
				const bool bSelected = (i == SelectedIndex);
				Front->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
				Front->SetRenderTranslation(FVector2D(bSelected ? SelectedTabOffsetX : 0.f, 0.f));
			}
		}
	}
}

void ULCONotebookWidget::SetDetailPhotoVisible(bool bVisible)
{
	if (Overlay_DetailPhoto)
	{
		Overlay_DetailPhoto->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULCONotebookWidget::HandleDetailPrevClicked()
{
	ShowDetailPage(CurrentDetailPage - 1);
}

void ULCONotebookWidget::HandleDetailNextClicked()
{
	ShowDetailPage(CurrentDetailPage + 1);
}

void ULCONotebookWidget::HandleResultPrevClicked()
{
	ShowResultPage(CurrentResultPage - 1);
}

void ULCONotebookWidget::HandleResultNextClicked()
{
	ShowResultPage(CurrentResultPage + 1);
}

TArray<FString> ULCONotebookWidget::WrapTextLines(const FString& Source, float MaxWidth, const FSlateFontInfo& Font) const
{
	TArray<FString> Lines;
	if (!FSlateApplication::IsInitialized())
	{
		Source.ParseIntoArrayLines(Lines, false);
		return Lines;
	}

	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto MeasureWidth = [&FontMeasure, &Font](const FString& Text)
	{
		return static_cast<float>(FontMeasure->Measure(Text, Font).X);
	};

	TArray<FString> Paragraphs;
	Source.ParseIntoArrayLines(Paragraphs, false);

	for (const FString& Paragraph : Paragraphs)
	{
		if (Paragraph.IsEmpty())
		{
			Lines.Add(FString());
			continue;
		}

		FString Current;
		int32 Index = 0;
		while (Index < Paragraph.Len())
		{
			// 다음 단어 (뒤 공백 포함)
			int32 End = Index;
			while (End < Paragraph.Len() && Paragraph[End] != TEXT(' '))
			{
				++End;
			}
			if (End < Paragraph.Len())
			{
				++End;
			}

			const FString Word = Paragraph.Mid(Index, End - Index);
			const FString Candidate = Current + Word;
			if (MeasureWidth(Candidate.TrimEnd()) <= MaxWidth)
			{
				Current = Candidate;
				Index = End;
				continue;
			}

			if (!Current.IsEmpty())
			{
				// 이번 단어는 다음 줄로
				Lines.Add(Current.TrimEnd());
				Current.Reset();
				continue;
			}

			// 한 단어가 한 줄보다 길면 글자 단위로 자름
			FString Piece;
			while (Index < End && (Piece.IsEmpty() || MeasureWidth(Piece + FString::Chr(Paragraph[Index])) <= MaxWidth))
			{
				Piece.AppendChar(Paragraph[Index]);
				++Index;
			}
			Lines.Add(Piece.TrimEnd());
		}

		if (!Current.IsEmpty())
		{
			Lines.Add(Current.TrimEnd());
		}
	}

	return Lines;
}

TArray<FText> ULCONotebookWidget::PaginateText(const FText& InText, UTextBlock* TextWidget, UScrollBox* Area, float LineHeight, bool& bOutUsedFallback) const
{
	TArray<FText> Pages;
	bOutUsedFallback = false;

	const FString Source = InText.ToString();
	if (!TextWidget || Source.IsEmpty())
	{
		Pages.Add(InText);
		return Pages;
	}

	// 본문 폭 / 한 페이지 줄 수 (레이아웃이 잡히기 전이면 기본값 → 다음 Tick에 다시 계산)
	float Width = DetailTextWidthFallback;
	int32 LinesPerPage = DetailLinesPerPageFallback;
	bool bHasWidth = false;
	bool bHasHeight = false;
	if (Area)
	{
		const FVector2D AreaSize = Area->GetCachedGeometry().GetLocalSize();
		if (AreaSize.X > 10.f)
		{
			Width = AreaSize.X;
			bHasWidth = true;
		}
		if (LineHeight > 1.f && AreaSize.Y >= LineHeight)
		{
			// 마지막 줄이 걸치지 않게 살짝 여유
			LinesPerPage = FMath::Max(1, FMath::FloorToInt((AreaSize.Y - 4.f) / LineHeight));
			bHasHeight = true;
		}
	}
	bOutUsedFallback = !(bHasWidth && bHasHeight);

	// 자동 줄바꿈 오차로 한 줄이 더 생기지 않게 살짝 여유
	Width *= 0.97f;

	const FSlateFontInfo Font = TextWidget->GetFont();
	auto CountLines = [this, Width, &Font](const FString& Text)
	{
		return WrapTextLines(Text.TrimEnd(), Width, Font).Num();
	};

	// 문장 단위로 쪽을 나눔 → 쪽 끝에서 문장이 중간에 끊기지 않게
	// 1) 본문을 문장 조각으로 자름 (마침표·물음표·느낌표 + 닫는 따옴표 뒤가 공백/줄바꿈/끝이면 문장 끝, 줄바꿈도 조각 경계)
	TArray<FString> Segments;
	{
		FString Current;
		const int32 Len = Source.Len();
		for (int32 i = 0; i < Len; ++i)
		{
			const TCHAR Ch = Source[i];
			Current.AppendChar(Ch);
			if (Ch == TEXT('\n'))
			{
				Segments.Add(Current);
				Current.Reset();
				continue;
			}
			if (Ch == TEXT('.') || Ch == TEXT('?') || Ch == TEXT('!'))
			{
				// 이어지는 마침표(...)와 닫는 따옴표·괄호는 같은 문장에 붙임
				while (i + 1 < Len)
				{
					const TCHAR Next = Source[i + 1];
					if (Next == TEXT('.') || Next == TEXT('\'') || Next == TEXT('"') || Next == TEXT(')')
						|| Next == 0x2019 || Next == 0x201D || Next == 0x300D || Next == 0x300F)
					{
						Current.AppendChar(Next);
						++i;
					}
					else
					{
						break;
					}
				}
				const bool bEnd = (i + 1 >= Len) || FChar::IsWhitespace(Source[i + 1]);
				if (bEnd)
				{
					Segments.Add(Current);
					Current.Reset();
				}
			}
		}
		if (!Current.IsEmpty())
		{
			Segments.Add(Current);
		}
	}

	// 2) 쪽이 넘칠 때까지 문장을 채우고, 넘치면 그 문장부터 다음 쪽으로
	//    - 쪽 첫머리의 공백·빈 줄은 지움 (쪽마다 위쪽이 비지 않게)
	//    - 한 문장이 한 쪽보다 길면 그 문장만 줄 단위로 나눔
	FString PageText;
	auto PushPage = [&Pages](const FString& Text)
	{
		const FString Trimmed = Text.TrimEnd();
		if (!Trimmed.IsEmpty())
		{
			Pages.Add(FText::FromString(Trimmed));
		}
	};
	auto StartPage = [&](const FString& Segment)
	{
		FString Head = Segment.TrimStart();
		if (Head.IsEmpty())
		{
			PageText.Reset();
			return;
		}
		// 문장 하나가 한 쪽에 안 들어가면 줄 단위로 잘라 앞부분을 쪽으로 넘김
		TArray<FString> SegLines = WrapTextLines(Head.TrimEnd(), Width, Font);
		while (SegLines.Num() > LinesPerPage)
		{
			TArray<FString> Chunk(SegLines.GetData(), LinesPerPage);
			PushPage(FString::Join(Chunk, TEXT("\n")));
			SegLines.RemoveAt(0, LinesPerPage);
		}
		PageText = FString::Join(SegLines, TEXT("\n"));
		if (Head.EndsWith(TEXT("\n")))
		{
			PageText.AppendChar(TEXT('\n'));
		}
	};
	for (const FString& Segment : Segments)
	{
		if (PageText.TrimStartAndEnd().IsEmpty())
		{
			StartPage(Segment);
			continue;
		}
		const FString Candidate = PageText + Segment;
		if (CountLines(Candidate) <= LinesPerPage)
		{
			PageText = Candidate;
		}
		else
		{
			PushPage(PageText);
			StartPage(Segment);
		}
	}
	PushPage(PageText);

	if (Pages.Num() == 0)
	{
		Pages.Add(FText::GetEmpty());
	}
	return Pages;
}

void ULCONotebookWidget::ApplyTextPage(UTextBlock* TextWidget, UWidget* Pager, UButton* PrevButton, UButton* NextButton, UTextBlock* PageLabel, const TArray<FText>& Pages, int32 PageIndex) const
{
	if (!Pages.IsValidIndex(PageIndex))
	{
		return;
	}

	if (TextWidget)
	{
		TextWidget->SetText(Pages[PageIndex]);
	}

	const bool bMultiPage = Pages.Num() > 1;
	if (Pager)
	{
		// Hidden: 자리 유지 (본문 영역 높이가 바뀌지 않게)
		Pager->SetVisibility(bMultiPage ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	}
	if (PageLabel)
	{
		PageLabel->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), PageIndex + 1, Pages.Num())));
	}
	if (PrevButton)
	{
		PrevButton->SetIsEnabled(PageIndex > 0);
		PrevButton->SetRenderOpacity(PageIndex > 0 ? 1.f : 0.35f);
	}
	if (NextButton)
	{
		NextButton->SetIsEnabled(PageIndex < Pages.Num() - 1);
		NextButton->SetRenderOpacity(PageIndex < Pages.Num() - 1 ? 1.f : 0.35f);
	}
}

void ULCONotebookWidget::SetDetailText(const FText& InText)
{
	DetailSource = InText;
	DetailPages = PaginateText(InText, Txt_DetailDescription, Scroll_Detail, LCONotebookWidgetPrivate::ResolvePageLineHeight(DetailLineHeight, DetailMeasuredLineHeight, Txt_DetailDescription), bDetailNeedsRepaginate);
	DetailPaginatedAreaHeight = Scroll_Detail ? Scroll_Detail->GetCachedGeometry().GetLocalSize().Y : 0.f;
	CurrentDetailPage = 0;
	ShowDetailPage(0);
}

void ULCONotebookWidget::ShowDetailPage(int32 PageIndex)
{
	if (DetailPages.Num() == 0)
	{
		return;
	}

	CurrentDetailPage = FMath::Clamp(PageIndex, 0, DetailPages.Num() - 1);
	ApplyTextPage(Txt_DetailDescription, HBox_DetailPager, Btn_DetailPrev, Btn_DetailNext, Txt_DetailPage, DetailPages, CurrentDetailPage);
}

bool ULCONotebookWidget::FixPageOverflow(UTextBlock* TextWidget, UScrollBox* Area, const TArray<FText>& Pages, int32 PageIndex, float& InOutMeasuredLineHeight) const
{
	if (!TextWidget || !Area || !Pages.IsValidIndex(PageIndex))
	{
		return false;
	}

	const float AreaHeight = Area->GetCachedGeometry().GetLocalSize().Y;
	const float TextHeight = TextWidget->GetDesiredSize().Y;
	if (AreaHeight < 10.f || TextHeight <= AreaHeight + 0.5f)
	{
		return false;
	}

	// 이 페이지가 지금 글자 칸 폭에서 실제로 몇 줄로 그려지는지 (자동 줄바꿈 포함)
	// - 줄바꿈 문자 수로 세면, 레이아웃이 잡히는 중(수첩 펼침 애니메이션 등) 폭이 좁을 때
	//   늘어난 높이를 줄 높이로 착각해 줄 높이가 계속 커지고 페이지가 잘게 쪼개짐 (1/12 등)
	const float WrapWidth = TextWidget->GetCachedGeometry().GetLocalSize().X;
	if (WrapWidth < 10.f)
	{
		return false;
	}
	const int32 LineCount = FMath::Max(1, WrapTextLines(Pages[PageIndex].ToString(), WrapWidth, TextWidget->GetFont()).Num());

	float NewLineHeight = TextHeight / LineCount;
	// 글꼴 기준 줄 간격보다 크게 벗어난 값은 일시적인 레이아웃 오차로 보고 제한
	const float FontLineSpacing = LCONotebookWidgetPrivate::GetTextLineSpacing(TextWidget);
	if (FontLineSpacing > 1.f)
	{
		NewLineHeight = FMath::Min(NewLineHeight, FontLineSpacing * LCONotebookWidgetPrivate::MaxMeasuredLineScale);
	}
	if (NewLineHeight <= InOutMeasuredLineHeight + 0.1f)
	{
		return false;
	}

	InOutMeasuredLineHeight = NewLineHeight;
	return true;
}

float ULCONotebookWidget::GetResultLineHeight() const
{
	if (ResultLineHeight > 0.f)
	{
		return ResultLineHeight;
	}
	if (Txt_DeductionResult && FSlateApplication::IsInitialized())
	{
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		return static_cast<float>(FontMeasure->GetMaxCharacterHeight(Txt_DeductionResult->GetFont()));
	}
	return 0.f;
}

void ULCONotebookWidget::SetResultBodyText(const FText& InText)
{
	ResultSource = InText;
	ResultPages = PaginateText(InText, Txt_DeductionResult, Scroll_DeductionResult, LCONotebookWidgetPrivate::ResolvePageLineHeight(GetResultLineHeight(), ResultMeasuredLineHeight, Txt_DeductionResult), bResultNeedsRepaginate);
	ResultPaginatedAreaHeight = Scroll_DeductionResult ? Scroll_DeductionResult->GetCachedGeometry().GetLocalSize().Y : 0.f;
	CurrentResultPage = 0;
	ShowResultPage(0);
}

void ULCONotebookWidget::ShowResultPage(int32 PageIndex)
{
	if (ResultPages.Num() == 0)
	{
		return;
	}

	CurrentResultPage = FMath::Clamp(PageIndex, 0, ResultPages.Num() - 1);
	ApplyTextPage(Txt_DeductionResult, HBox_ResultPager, Btn_ResultPrev, Btn_ResultNext, Txt_ResultPage, ResultPages, CurrentResultPage);
}

FText ULCONotebookWidget::BuildDetailMetaText(const FLCONotebookEntry& Entry) const
{
	TArray<FString> Parts;

	// 묶음 (증거 = 발견 장소, 증언 = 말한 사람)
	if (!Entry.GroupID.IsNone())
	{
		Parts.Add(GetEntryGroupHeaderText(Entry.GroupID).ToString());
	}

	// 태그 (#지배인 #실족사)
	TArray<FString> Tags;
	for (const FName TagKey : GetEntryTagKeys(Entry.EntryID))
	{
		const FText TagName = GetTagDisplayName(TagKey);
		if (!TagName.IsEmpty())
		{
			Tags.Add(TEXT("#") + TagName.ToString());
		}
	}
	if (Tags.Num() > 0)
	{
		Parts.Add(FString::Join(Tags, TEXT("  ")));
	}

	return FText::FromString(FString::Join(Parts, TEXT("   ·   ")));
}

void ULCONotebookWidget::UpdatePageTitle()
{
	if (!Txt_PageTitle)
	{
		return;
	}

	// 탭 이름 번역을 우선 사용 (없으면 TabTitles 값)
	const FText Localized = GetTabLabelText(CurrentTab);
	const FText* Title = TabTitles.Find(CurrentTab);
	Txt_PageTitle->SetText(!Localized.IsEmpty() ? Localized : (Title ? *Title : FText::GetEmpty()));
	if (ObjectivePageTitle)
	{
		ObjectivePageTitle->SetText(Txt_PageTitle->GetText());
	}
}

ELCONotebookCategory ULCONotebookWidget::TabToCategory(ELCONotebookTab Tab)
{
	switch (Tab)
	{
	case ELCONotebookTab::Objective: return ELCONotebookCategory::Objective;
	case ELCONotebookTab::Clue:      return ELCONotebookCategory::Clue;
	case ELCONotebookTab::Testimony: return ELCONotebookCategory::Testimony;
	case ELCONotebookTab::Photo:     return ELCONotebookCategory::Photo;
	case ELCONotebookTab::Deduction: return ELCONotebookCategory::Deduction;
	case ELCONotebookTab::Combine:   return ELCONotebookCategory::Deduction;
	default:                         return ELCONotebookCategory::Clue;
	}
}

// ======================================================================
// 목록 / 상세 (목표, 단서, 증언, 사진)
// ======================================================================

void ULCONotebookWidget::RebuildEntryList()
{
	if (!Panel_EntryList)
	{
		return;
	}

	// 항목에 포커스가 있었으면 다시 그린 뒤 포커스를 되돌림 (검색창에서 입력 중이면 그대로)
	const bool bRefocusAfterRebuild = HasFocusedItem(EntryItemWidgets);
	CancelReadDwell();   // 목록 인덱스가 바뀌므로
	ON_SCOPE_EXIT
	{
		if (bRefocusAfterRebuild)
		{
			FocusInitialNextTick();
		}
	};

	// 갱신 전 선택 항목 기억 (내용이 바뀌어도 같은 항목 유지)
	const bool bSelectTrackedObjective = bPreferTrackedObjectiveSelection && CurrentTab == ELCONotebookTab::Objective;
	bPreferTrackedObjectiveSelection = false;
	const FName PrevSelectedID = CurrentEntries.IsValidIndex(SelectedEntryIndex)
		? CurrentEntries[SelectedEntryIndex].EntryID
		: NAME_None;

	Panel_EntryList->ClearChildren();
	if (RightEntryList) RightEntryList->ClearChildren();
	EntryItemWidgets.Reset();
	CurrentEntries.Reset();
	SelectedEntryIndex = INDEX_NONE;

	const ELCONotebookCategory TabCategory = TabToCategory(CurrentTab);
	const bool bUseGroups = GroupedCategories.Contains(TabCategory);

	if (const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
	{
		CurrentEntries = Notebook->GetEntriesByCategory(TabCategory);
	}

	if (CurrentTab == ELCONotebookTab::Objective)
	{
		RebuildObjectiveCategoryList(CurrentEntries);
		RefreshObjectiveTrackDetail();
		return;
	}

	// 태그 검색 (목표 탭 제외)
	if (IsSearchAppliedToCurrentTab() && !SearchQuery.IsEmpty())
	{
		CurrentEntries.RemoveAll([this](const FLCONotebookEntry& Entry) { return !PassesSearch(Entry); });
	}

	// 묶음 순서대로 정렬 (목록 인덱스 = CurrentEntries 인덱스 유지)
	if (bUseGroups)
	{
		SortEntriesByGroup(CurrentEntries);
	}

	if (Txt_EmptyList)
	{
		// 검색 결과 0개 → "일치하는 기록이 없습니다" / 기록 자체가 없음 → 기존 문구
		const bool bSearchActive = IsSearchAppliedToCurrentTab() && !SearchQuery.TrimStartAndEnd().IsEmpty();
		Txt_EmptyList->SetText(GetUIText(bSearchActive ? SearchNoResultTextKey : EmptyListTextKey));
		Txt_EmptyList->SetVisibility(CurrentEntries.Num() == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden); // Hidden: 자리를 유지해서 목록이 수첩 줄에서 어긋나지 않게
	}

	if (CurrentEntries.Num() == 0)
	{
		ClearDetail();
		return;
	}

	if (!ListItemWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotebook] ListItemWidgetClass가 비어 있음"));
		return;
	}

	// 카드형 탭이면 묶음마다 줄바꿈 상자(WrapBox) 안에 카드를 채움
	const bool bUseCards = CardItemWidgetClass && CardCategories.Contains(TabCategory);
	TSubclassOf<ULCONotebookListItemWidget> ItemClass = bUseCards ? CardItemWidgetClass : ListItemWidgetClass;
	UWrapBox* CardRow = nullptr;

	const int32 ColumnBreak = UsesEntryReader() && RightEntryList && CurrentEntries.Num() > 4
		? FMath::DivideAndRoundUp(CurrentEntries.Num(), 2) : INDEX_NONE;
	int32 IndexToSelect = 0;
	for (int32 i = 0; i < CurrentEntries.Num(); ++i)
	{
		UPanelWidget* EntryColumn = ColumnBreak != INDEX_NONE && i >= ColumnBreak
			? static_cast<UPanelWidget*>(RightEntryList.Get()) : Panel_EntryList.Get();
		// Repeat the group name if a group continues onto the right page.
		bool bNewGroup = i == 0 || i == ColumnBreak;
		if (bUseGroups)
		{
			const FName GroupID = CurrentEntries[i].GroupID;
			bNewGroup = bNewGroup || CurrentEntries[i - 1].GroupID != GroupID;
			if (bNewGroup && !GroupID.IsNone())
			{
				AddListHeader(EntryColumn, GetEntryGroupHeaderText(GroupID));
			}
		}

		if (bUseCards && (bNewGroup || !CardRow) && WidgetTree)
		{
			CardRow = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass());
			EntryColumn->AddChild(CardRow);
		}

		ULCONotebookListItemWidget* Item = CreateWidget<ULCONotebookListItemWidget>(GetOwningPlayer(), ItemClass);
		if (!Item)
		{
			// 인덱스 맞추기용 빈 칸
			EntryItemWidgets.Add(nullptr);
			continue;
		}

		Item->SetItemData(i, GetEntryTitle(CurrentEntries[i]), CurrentEntries[i].bIsNew);
		Item->OnItemClicked.AddUniqueDynamic(this, &ThisClass::HandleEntryClicked);
		Item->OnItemFocused.AddUniqueDynamic(this, &ThisClass::HandleEntryFocused);
		Item->OnItemUnfocused.AddUniqueDynamic(this, &ThisClass::HandleReadDwellItemUnfocused);
		if (bShowTagsInList && TabCategory != ELCONotebookCategory::Objective)
		{
			ApplyEntryTags(Item, CurrentEntries[i]);
		}
		// 카메라로 찍은 실사진이 있으면 실사진, 없으면 DT 이미지
		UTexture2D* EntryImage = ULCOPhotoSubsystem::ResolveEntryImage(this, CurrentEntries[i]);
		Item->SetThumbnail(EntryImage);
		const bool bHasSubtitle = (TabCategory == ELCONotebookCategory::Deduction);
		Item->SetSubtitle(bHasSubtitle
			? FText::FromString(FString::Printf(TEXT("No.%d"), i + 1))
			: FText::GetEmpty());
		// 사진이 없으면 분류 아이콘 (추리 카드는 No.N 글자가 대신함)
		Item->SetPlaceholderIcon((!EntryImage && !bHasSubtitle) ? CategoryIcons.FindRef(TabCategory).Get() : nullptr);
		Item->SetCheckboxVisible(TabCategory == ELCONotebookCategory::Objective);
		const bool bDone = IsEntryDone(CurrentEntries[i]);
		Item->SetDone(bDone);
		// 목표 탭의 완료 항목만 제목에 취소선 (다른 탭 / 지도 버튼은 기존 모양 그대로)
		Item->SetStrikethrough(bDone && TabCategory == ELCONotebookCategory::Objective);
		if (bUseCards && CardRow)
		{
			if (UWrapBoxSlot* CardSlot = Cast<UWrapBoxSlot>(CardRow->AddChild(Item)))
			{
				CardSlot->SetPadding(CardPadding);
			}
		}
		else
		{
			EntryColumn->AddChild(Item);
		}
		EntryItemWidgets.Add(Item);

		if (CurrentEntries[i].EntryID == PrevSelectedID)
		{
			IndexToSelect = i;
		}
	}

	if (bSelectTrackedObjective)
	{
		const ULocalPlayer* LP = GetOwningLocalPlayer();
		const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
		if (Guide)
		{
			for (const FLCOActiveObjective& Objective : Guide->GetActiveObjectives())
			{
				if (Objective.Track != Guide->GetTrackedTrack()) continue;
				const int32 TrackedIndex = CurrentEntries.IndexOfByPredicate([&Objective](const FLCONotebookEntry& Entry)
				{
					return Entry.EntryID == Objective.ObjectiveKey;
				});
				if (TrackedIndex != INDEX_NONE) IndexToSelect = TrackedIndex;
				break;
			}
		}
	}
	SelectEntry(IndexToSelect, !UsesEntryReader());
	RefreshObjectiveTrackingLabels();
}

void ULCONotebookWidget::HandleEntryClicked(int32 ItemIndex)
{
	if (UsesEntryReader())
	{
		OpenEntryReader(ItemIndex);
		return;
	}
	if (CurrentTab == ELCONotebookTab::Objective && CurrentEntries.IsValidIndex(ItemIndex))
	{
		if (ULocalPlayer* LP = GetOwningLocalPlayer())
		{
			if (ULCOObjectiveGuideSubsystem* Guide = LP->GetSubsystem<ULCOObjectiveGuideSubsystem>())
			{
				const FName Key = CurrentEntries[ItemIndex].EntryID;
				for (const FLCOActiveObjective& Active : Guide->GetActiveObjectives())
					if (Active.ObjectiveKey == Key && !Guide->IsGuideObjectiveCompleted(Key)) { Guide->SetTrackedTrack(Active.Track); break; }
			}
		}
	}
	SelectEntry(ItemIndex);
}

void ULCONotebookWidget::SelectEntry(int32 ItemIndex, bool bMarkRead)
{
	if (!CurrentEntries.IsValidIndex(ItemIndex))
	{
		ClearDetail();
		return;
	}

	SelectedEntryIndex = ItemIndex;

	for (int32 i = 0; i < EntryItemWidgets.Num(); ++i)
	{
		if (EntryItemWidgets[i])
		{
			EntryItemWidgets[i]->SetSelected(i == SelectedEntryIndex);
		}
	}

	FLCONotebookEntry& Entry = CurrentEntries[ItemIndex];
	RefreshDetailChecklist(CurrentTab == ELCONotebookTab::Objective ? Entry.EntryID : NAME_None);

	if (Txt_DetailTitle)
	{
		Txt_DetailTitle->SetText(GetEntryTitle(Entry));
	}

	if (Txt_DetailDescription)
	{
		SetDetailText(GetEntryDescription(Entry));
	}

	if (Txt_DetailMeta)
	{
		const FText Meta = BuildDetailMetaText(Entry);
		Txt_DetailMeta->SetText(Meta);
		Txt_DetailMeta->SetVisibility(Meta.IsEmpty() ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}

	if (Img_DetailImage)
	{
		if (UTexture2D* EntryImage = ULCOPhotoSubsystem::ResolveEntryImage(this, Entry))
		{
			ULCONotebookListItemWidget::SetFittedTexture(Img_DetailImage, EntryImage, 0.96f);
			Img_DetailImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			SetDetailPhotoVisible(true);
		}
		else
		{
			Img_DetailImage->SetVisibility(ESlateVisibility::Collapsed);
			SetDetailPhotoVisible(false);
		}
	}

	// 다른 항목을 열면 본문 스크롤을 맨 위로
	if (Scroll_Detail)
	{
		Scroll_Detail->ScrollToStart();
	}

	// 읽음 처리 (선택할 때만. 키보드 포커스로 지나갈 때는 머문 시간 뒤에 - StartReadDwell)
	if (bMarkRead)
	{
		MarkEntryReadAt(ItemIndex);
	}
}

void ULCONotebookWidget::MarkEntryReadAt(int32 ItemIndex)
{
	if (!CurrentEntries.IsValidIndex(ItemIndex))
	{
		return;
	}

	FLCONotebookEntry& Entry = CurrentEntries[ItemIndex];

	// 갱신 이벤트로 목록이 다시 그려지지 않도록 막고 처리
	if (Entry.bIsNew)
	{
		Entry.bIsNew = false;

		if (EntryItemWidgets.IsValidIndex(ItemIndex) && EntryItemWidgets[ItemIndex])
		{
			EntryItemWidgets[ItemIndex]->SetIsNew(false);
		}

		if (ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
		{
			TGuardValue<bool> Guard(bIsRefreshing, true);
			Notebook->MarkEntryAsRead(Entry.EntryID);
		}
	}
}

void ULCONotebookWidget::ClearDetail()
{
	RefreshDetailChecklist(NAME_None);
	SelectedEntryIndex = INDEX_NONE;

	if (Txt_DetailTitle)
	{
		Txt_DetailTitle->SetText(FText::GetEmpty());
	}

	if (Txt_DetailDescription)
	{
		SetDetailText(FText::GetEmpty());
	}

	if (Txt_DetailMeta)
	{
		Txt_DetailMeta->SetText(FText::GetEmpty());
		Txt_DetailMeta->SetVisibility(ESlateVisibility::Hidden);
	}

	if (Img_DetailImage)
	{
		Img_DetailImage->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetDetailPhotoVisible(false);

	if (Scroll_Detail)
	{
		Scroll_Detail->ScrollToStart();
	}
}

void ULCONotebookWidget::HandleNotebookChanged()
{
	if (bIsRefreshing || !IsInViewport())
	{
		return;
	}

	TGuardValue<bool> Guard(bIsRefreshing, true);
	if (CurrentTab == ELCONotebookTab::Combine)
	{
		RebuildDeductionCandidates();
		RefreshDeductionSlots();
	}
	else
	{
		RebuildEntryList();
	}
}

// ======================================================================
// 지도 (구역 → 층 → 현재 위치 마커)
// ======================================================================

void ULCONotebookWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (CurrentTab == ELCONotebookTab::Objective)
	{
		UpdateObjectiveDescriptionLayout();
		TickBookAnim(InDeltaTime);
		UpdatePaperLineAlignment();
		UpdateRedMarginPadding();
		return;
	}
	if (bEntryReaderOpen) UpdateReaderPages();

	// 레이아웃이 잡히기 전에 기본값으로 나눈 페이지는 실제 크기로 한 번 다시 나눔
	if (bDetailNeedsRepaginate && Scroll_Detail && Scroll_Detail->GetCachedGeometry().GetLocalSize().Y > 10.f)
	{
		bool bUnused = false;
		DetailPages = PaginateText(DetailSource, Txt_DetailDescription, Scroll_Detail, LCONotebookWidgetPrivate::ResolvePageLineHeight(DetailLineHeight, DetailMeasuredLineHeight, Txt_DetailDescription), bUnused);
		bDetailNeedsRepaginate = false;
		ShowDetailPage(0);
	}
	if (bResultNeedsRepaginate && Scroll_DeductionResult && Scroll_DeductionResult->GetCachedGeometry().GetLocalSize().Y > 10.f)
	{
		bool bUnused = false;
		ResultPages = PaginateText(ResultSource, Txt_DeductionResult, Scroll_DeductionResult, LCONotebookWidgetPrivate::ResolvePageLineHeight(GetResultLineHeight(), ResultMeasuredLineHeight, Txt_DeductionResult), bUnused);
		bResultNeedsRepaginate = false;
		ShowResultPage(0);
	}

	// 페이지를 나눈 뒤 본문 영역 높이가 바뀌었으면 (사진이 늦게 들어와 본문 칸이 줄어드는 경우 등) 새 높이로 다시 나눔
	// → 마지막 줄이 칸 아래로 잘리던 문제 수정
	if (!bDetailNeedsRepaginate && Scroll_Detail && !DetailSource.IsEmpty())
	{
		const float AreaHeight = Scroll_Detail->GetCachedGeometry().GetLocalSize().Y;
		if (AreaHeight > 10.f && FMath::Abs(AreaHeight - DetailPaginatedAreaHeight) > 1.f)
		{
			bool bUnused = false;
			DetailPages = PaginateText(DetailSource, Txt_DetailDescription, Scroll_Detail, LCONotebookWidgetPrivate::ResolvePageLineHeight(DetailLineHeight, DetailMeasuredLineHeight, Txt_DetailDescription), bUnused);
			DetailPaginatedAreaHeight = AreaHeight;
			ShowDetailPage(FMath::Min(CurrentDetailPage, DetailPages.Num() - 1));
		}
	}
	if (!bResultNeedsRepaginate && Scroll_DeductionResult && !ResultSource.IsEmpty())
	{
		const float AreaHeight = Scroll_DeductionResult->GetCachedGeometry().GetLocalSize().Y;
		if (AreaHeight > 10.f && FMath::Abs(AreaHeight - ResultPaginatedAreaHeight) > 1.f)
		{
			bool bUnused = false;
			ResultPages = PaginateText(ResultSource, Txt_DeductionResult, Scroll_DeductionResult, LCONotebookWidgetPrivate::ResolvePageLineHeight(GetResultLineHeight(), ResultMeasuredLineHeight, Txt_DeductionResult), bUnused);
			ResultPaginatedAreaHeight = AreaHeight;
			ShowResultPage(FMath::Min(CurrentResultPage, ResultPages.Num() - 1));
		}
	}

	// 글꼴 줄 높이가 예상보다 커서 마지막 줄이 걸치면 실제 높이로 다시 나눔
	if (FixPageOverflow(Txt_DetailDescription, Scroll_Detail, DetailPages, CurrentDetailPage, DetailMeasuredLineHeight))
	{
		bool bUnused = false;
		DetailPages = PaginateText(DetailSource, Txt_DetailDescription, Scroll_Detail, LCONotebookWidgetPrivate::ResolvePageLineHeight(DetailLineHeight, DetailMeasuredLineHeight, Txt_DetailDescription), bUnused);
		ShowDetailPage(0);
	}
	if (FixPageOverflow(Txt_DeductionResult, Scroll_DeductionResult, ResultPages, CurrentResultPage, ResultMeasuredLineHeight))
	{
		bool bUnused = false;
		ResultPages = PaginateText(ResultSource, Txt_DeductionResult, Scroll_DeductionResult, LCONotebookWidgetPrivate::ResolvePageLineHeight(GetResultLineHeight(), ResultMeasuredLineHeight, Txt_DeductionResult), bUnused);
		ShowResultPage(0);
	}

	TickBookAnim(InDeltaTime);
	UpdatePaperLineAlignment();
	UpdateRedMarginPadding();
}

void ULCONotebookWidget::UpdateRedMarginPadding()
{
	if (BookAnimState != EBookAnimState::None || !Img_BookPaper || !Img_PageRight) return;
	constexpr float Gap = 12.f;

	// bRightPage: 오른쪽 페이지는 빨간 선이 오른쪽 끝에서 MarginX (Flip), 왼쪽 페이지는 왼쪽 끝에서 MarginX
	auto Fix = [Gap](UWidget* Column, UImage* Paper, bool bRightPage)
	{
		if (!Column || !Paper) return;
		UHorizontalBoxSlot* ColumnSlot = Cast<UHorizontalBoxSlot>(Column->Slot);
		if (!ColumnSlot) return;
		const FGeometry& PaperGeo = Paper->GetCachedGeometry();
		const FGeometry& ColumnGeo = Column->GetCachedGeometry();
		const float PaperWidth = PaperGeo.GetAbsoluteSize().X;
		const float ColumnWidth = ColumnGeo.GetAbsoluteSize().X;
		if (PaperWidth <= 1.f || ColumnWidth <= 1.f) return;
		float MarginX = 0.1f;
		if (UMaterialInstanceDynamic* MID = Paper->GetDynamicMaterial())
		{
			MarginX = MID->K2_GetScalarParameterValue(TEXT("MarginX"));
		}
		const float Scale = FMath::Max(0.01f, ColumnGeo.GetAccumulatedLayoutTransform().GetScale());
		const float PaperLeft = PaperGeo.GetAbsolutePosition().X;
		const float ColumnLeft = ColumnGeo.GetAbsolutePosition().X;
		FMargin Padding = ColumnSlot->GetPadding();
		if (bRightPage)
		{
			const float LineX = PaperLeft + PaperWidth * (1.f - MarginX);
			const float Deficit = ((ColumnLeft + ColumnWidth) - (LineX - Gap * Scale)) / Scale;
			if (Deficit <= 0.5f) return;
			Padding.Right += Deficit;
		}
		else
		{
			const float LineX = PaperLeft + PaperWidth * MarginX;
			const float Deficit = ((LineX + Gap * Scale) - ColumnLeft) / Scale;
			if (Deficit <= 0.5f) return;
			Padding.Left += Deficit;
		}
		ColumnSlot->SetPadding(Padding);
	};

	if (CurrentTab == ELCONotebookTab::Objective)
	{
		Fix(ObjectiveLeftScroll ? ObjectiveLeftScroll->GetParent() : nullptr, Img_BookPaper, false);
		Fix(ObjectiveRightScroll ? ObjectiveRightScroll->GetParent() : nullptr, Img_PageRight, true);
	}
	else
	{
		Fix(GetWidgetFromName(TEXT("VBox_Left")), Img_BookPaper, false);
		Fix(GetWidgetFromName(TEXT("VBox_Right")), Img_PageRight, true);
	}
}

// ======================================================================
// 추리 (단서·증언·추리 항목을 2~3개 골라 연결)
// ======================================================================

FText ULCONotebookWidget::GetUIText(FName Key) const
{
	if (Key.IsNone())
	{
		return FText::GetEmpty();
	}

	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		return Localization->GetUIText(Key);
	}

	return FText::FromName(Key);
}

FText ULCONotebookWidget::GetTabLabelText(ELCONotebookTab Tab) const
{
	FName Key;
	switch (Tab)
	{
	case ELCONotebookTab::Objective: Key = TEXT("NOTEBOOK_OBJECTIVES"); break;
	case ELCONotebookTab::Clue:      Key = TEXT("NOTEBOOK_CLUES"); break;
	case ELCONotebookTab::Testimony: Key = TEXT("NOTEBOOK_TESTIMONIES"); break;
	case ELCONotebookTab::Photo:     Key = TEXT("NOTEBOOK_PHOTOS"); break;
	case ELCONotebookTab::Deduction: Key = TEXT("NOTEBOOK_DEDUCTIONS"); break;
	case ELCONotebookTab::Combine:   Key = TEXT("NOTEBOOK_COMBINE"); break;
	default: return FText::GetEmpty();
	}
	return GetUITextOrDefault(Key, FText::GetEmpty());
}

void ULCONotebookWidget::RefreshStaticLabels()
{
	if (UTextBlock* SelectKeycap = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_Keycap_Enter"))))
	{
		SelectKeycap->SetText(LCOControlHints::GetConfirmKeyDisplayText(this));
	}
	if (UTextBlock* TabKeycap = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_Keycap_Tab"))))
	{
		TabKeycap->SetText(LCOControlHints::GetTabKeyDisplayText(this));
	}
	LCOControlHints::RefreshBackKeycaps(this, Txt_Keycap_Cancel);

	if (!WidgetTree)
	{
		return;
	}

	auto SetLabel = [this](const TCHAR* WidgetName, const FText& Text)
	{
		if (Text.IsEmpty())
		{
			return;
		}
		if (UTextBlock* TextWidget = Cast<UTextBlock>(WidgetTree->FindWidget(FName(WidgetName))))
		{
			TextWidget->SetText(Text);
		}
	};

	// 탭 이름: 뒤쪽 탭 / 선택 시 앞에 그려지는 탭 복사본 모두
	struct FTabLabelWidgets { ELCONotebookTab Tab; const TCHAR* Back; const TCHAR* Front; };
	const FTabLabelWidgets TabLabels[] =
	{
		{ ELCONotebookTab::Objective, TEXT("TextBlock_131"),    TEXT("Txt_TF_Objective") },
		{ ELCONotebookTab::Clue,      TEXT("TextBlock"),        TEXT("Txt_TF_Clue") },
		{ ELCONotebookTab::Testimony, TEXT("TextBlock_1"),      TEXT("Txt_TF_Testimony") },
		{ ELCONotebookTab::Photo,     TEXT("TextBlock_2"),      TEXT("Txt_TF_Photo") },
		{ ELCONotebookTab::Deduction, TEXT("TextBlock_5"),      TEXT("Txt_TF_Deduction") },
		{ ELCONotebookTab::Combine,   TEXT("TextBlock_Combine"), TEXT("Txt_TF_Combine") },
	};
	for (const FTabLabelWidgets& Label : TabLabels)
	{
		const FText Text = GetTabLabelText(Label.Tab);
		SetLabel(Label.Back, Text);
		SetLabel(Label.Front, Text);
	}

	// Key captions follow the current bindings while keeping Enter and Escape available.
	if (Txt_KeyHint_Tab)
	{
		Txt_KeyHint_Tab->SetText(GetUIText(TEXT("KEYHINT_TAB_SWITCH")));
	}
	if (Txt_KeyHint_Select)
	{
		Txt_KeyHint_Select->SetText(GetUIText(TEXT("KEYHINT_SELECT")));
	}
	if (Txt_KeyHint_Close)
	{
		Txt_KeyHint_Close->SetText(GetUIText(TEXT("KEYHINT_CLOSE")));
	}

	// 조합 탭
	SetLabel(TEXT("Txt_CombineTitle"), GetTabLabelText(ELCONotebookTab::Combine));
	SetLabel(TEXT("Txt_CombineHint"), GetUITextOrDefault(TEXT("NOTEBOOK_COMBINE_HINT"), FText::GetEmpty()));

	// 이전 / 다음 페이지
	const FText Prev = GetUITextOrDefault(TEXT("NOTEBOOK_PAGE_PREV"), FText::GetEmpty());
	const FText Next = GetUITextOrDefault(TEXT("NOTEBOOK_PAGE_NEXT"), FText::GetEmpty());
	if (!Prev.IsEmpty())
	{
		const FText PrevLabel = FText::Format(FText::FromString(TEXT("\u2039 {0}")), Prev);
		SetLabel(TEXT("Txt_DetailPrevLabel"), PrevLabel);
		SetLabel(TEXT("Txt_ResultPrevLabel"), PrevLabel);
	}
	if (!Next.IsEmpty())
	{
		const FText NextLabel = FText::Format(FText::FromString(TEXT("{0} \u203A")), Next);
		SetLabel(TEXT("Txt_DetailNextLabel"), NextLabel);
		SetLabel(TEXT("Txt_ResultNextLabel"), NextLabel);
	}

	UpdatePageTitle();
}

FText ULCONotebookWidget::GetUITextOrDefault(FName Key, const FText& DefaultText) const
{
	// UI.csv에 키가 없으면 키 이름이 그대로 오므로 기본 문구로 대체
	const FText Text = GetUIText(Key);
	if (Text.IsEmpty() || Text.ToString() == Key.ToString())
	{
		return DefaultText;
	}
	return Text;
}

FText ULCONotebookWidget::GetEntryTitle(const FLCONotebookEntry& Entry) const
{
	const FText Fallback = Entry.Category == ELCONotebookCategory::Objective ? GetUIText(Entry.EntryID) : Entry.Title;
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		return Localization->GetNotebookEntryTitle(Entry.EntryID, Fallback);
	}
	return Fallback;
}

FText ULCONotebookWidget::GetEntryDescription(const FLCONotebookEntry& Entry) const
{
	const FText Fallback = Entry.Category == ELCONotebookCategory::Objective ? FText::GetEmpty() : Entry.Description;
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		return Localization->GetNotebookEntryDescription(Entry.EntryID, Fallback);
	}
	return Fallback;
}

void ULCONotebookWidget::RefreshLocalizedEntries()
{
	// 태그 클릭으로 정한 검색어는 새 언어의 태그 이름으로 바꿈 (직접 입력한 검색어는 그대로, 새 언어 태그 이름과 다시 비교)
	if (!SearchTagKey.IsNone())
	{
		SearchQuery = GetTagDisplayName(SearchTagKey).ToString();
		SyncSearchInputs();
	}

	// 검색창 안내 문구 (수첩이 닫혀 있어도 갱신. 결과 없음 문구는 목록을 다시 그릴 때 갱신)
	ApplySearchHintText();
	RefreshStaticLabels();

	if (IsInViewport())
	{
		SelectTab(CurrentTab);
	}
}

// ======================================================================
// 태그 / 태그 검색
// ======================================================================

TArray<FName> ULCONotebookWidget::GetEntryTagKeys(FName EntryID) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		return Localization->GetNotebookEntryTags(EntryID);
	}
	return TArray<FName>();
}

FText ULCONotebookWidget::GetTagDisplayName(FName TagKey) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		return Localization->GetNotebookTagText(TagKey);
	}
	return FText::GetEmpty();
}

void ULCONotebookWidget::ApplyEntryTags(ULCONotebookListItemWidget* Item, const FLCONotebookEntry& Entry)
{
	if (!Item)
	{
		return;
	}

	TArray<FName> TagKeys;
	TArray<FText> TagNames;
	for (const FName TagKey : GetEntryTagKeys(Entry.EntryID))
	{
		const FText TagName = GetTagDisplayName(TagKey);
		if (!TagName.IsEmpty())
		{
			TagKeys.Add(TagKey);
			TagNames.Add(TagName);
		}
	}

	Item->SetTags(TagKeys, TagNames);
	Item->OnTagClicked.AddUniqueDynamic(this, &ThisClass::HandleEntryTagClicked);
}

bool ULCONotebookWidget::IsEntryDone(const FLCONotebookEntry& Entry) const
{
	if (Entry.Category == ELCONotebookCategory::Objective)
	{
		const ULocalPlayer* LP = GetOwningLocalPlayer();
		const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
		if (Guide && Guide->IsGuideObjectiveCompleted(Entry.EntryID)) return true;
	}
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (!Localization || Entry.EntryID.IsNone())
	{
		return false;
	}

	const FString DoneWhen = Localization->GetNotebookEntryDoneWhen(Entry.EntryID).TrimStartAndEnd();
	if (DoneWhen.IsEmpty())
	{
		return false;
	}

	auto IsDigits = [](const FString& Str)
	{
		if (Str.IsEmpty()) { return false; }
		for (const TCHAR Ch : Str)
		{
			if (!FChar::IsDigit(Ch)) { return false; }
		}
		return true;
	};
	auto IsIdentifier = [](const FString& Str)
	{
		if (Str.IsEmpty()) { return false; }
		for (const TCHAR Ch : Str)
		{
			if (!FChar::IsAlnum(Ch) && Ch != TEXT('_')) { return false; }
		}
		return true;
	};
	auto WarnInvalid = [this, &Entry, &DoneWhen]()
	{
		if (!WarnedInvalidDoneWhenIDs.Contains(Entry.EntryID))
		{
			WarnedInvalidDoneWhenIDs.Add(Entry.EntryID);
			UE_LOG(LogTemp, Warning, TEXT("[LCONotebook] NotebookTags.csv DoneWhen 형식 오류: %s = \"%s\" (회색 처리 안 함)"),
				*Entry.EntryID.ToString(), *DoneWhen);
		}
		return false;
	};

	const FString ActPrefix(TEXT("ACT:"));
	const FString EventPrefix(TEXT("EVENT:"));
	const FString GuidePrefix(TEXT("GUIDE:"));

	// GUIDE:목표문구키 → 이정표 목표를 달성함 (LCOObjectiveGuideSubsystem 달성 기록, 세이브에 저장됨)
	if (DoneWhen.StartsWith(GuidePrefix, ESearchCase::CaseSensitive))
	{
		const FString ObjectiveKey = DoneWhen.RightChop(GuidePrefix.Len()).TrimStartAndEnd();
		if (!IsIdentifier(ObjectiveKey))
		{
			return WarnInvalid();
		}

		const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
		const ULCOObjectiveGuideSubsystem* Guide = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
		return Guide && Guide->IsGuideObjectiveCompleted(FName(*ObjectiveKey));
	}

	// ACT:n → 현재 챕터 번호가 n 이상
	if (DoneWhen.StartsWith(ActPrefix, ESearchCase::CaseSensitive))
	{
		const FString ActNumber = DoneWhen.RightChop(ActPrefix.Len()).TrimStartAndEnd();
		if (!IsDigits(ActNumber))
		{
			return WarnInvalid();
		}

		const ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>();
		const FName CurrentChapter = Story ? Story->GetCurrentChapterID() : NAME_None;
		if (CurrentChapter.IsNone())
		{
			return false;
		}

		// "Chapter" + n 형식의 챕터 ID에서 번호를 꺼내 비교 (다른 형식의 챕터 ID면 회색 아님)
		const FString ChapterPrefix(TEXT("Chapter"));
		const FString ChapterString = CurrentChapter.ToString();
		const FString CurrentNumber = ChapterString.StartsWith(ChapterPrefix, ESearchCase::CaseSensitive)
			? ChapterString.RightChop(ChapterPrefix.Len())
			: FString();
		if (!IsDigits(CurrentNumber))
		{
			return false;
		}

		return FCString::Atoi(*CurrentNumber) >= FCString::Atoi(*ActNumber);
	}

	// EVENT:이름 → 그 대화 이벤트를 받은 적이 있음
	if (DoneWhen.StartsWith(EventPrefix, ESearchCase::CaseSensitive))
	{
		const FString EventName = DoneWhen.RightChop(EventPrefix.Len()).TrimStartAndEnd();
		if (!IsIdentifier(EventName))
		{
			return WarnInvalid();
		}

		const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem();
		return Notebook && Notebook->HasReceivedDialogueEvent(FName(*EventName));
	}

	// 항목 ID → 수첩에 그 항목이 있음
	if (!IsIdentifier(DoneWhen))
	{
		return WarnInvalid();
	}

	const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem();
	return Notebook && Notebook->HasEntry(FName(*DoneWhen));
}

bool ULCONotebookWidget::PassesSearch(const FLCONotebookEntry& Entry) const
{
	const FString Query = SearchQuery.TrimStartAndEnd();
	if (Query.IsEmpty())
	{
		return true;
	}

	for (const FName TagKey : GetEntryTagKeys(Entry.EntryID))
	{
		if (GetTagDisplayName(TagKey).ToString().Contains(Query, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}

bool ULCONotebookWidget::IsSearchAppliedToCurrentTab() const
{
	return CurrentTab != ELCONotebookTab::Objective;
}

void ULCONotebookWidget::UpdateSearchInputVisibility()
{
	if (Input_EntrySearch)
	{
		// 검색창을 감싼 박스(돋보기 아이콘 포함)째로 숨김
		UWidget* SearchControl = EntrySearchButton ? static_cast<UWidget*>(Input_EntrySearch->GetParent()) : Input_EntrySearch.Get();
		UWidget* SearchRow = SearchControl->GetParent() ? static_cast<UWidget*>(SearchControl->GetParent()) : SearchControl;
		SearchRow->SetVisibility(CurrentTab == ELCONotebookTab::Objective ? ESlateVisibility::Hidden : ESlateVisibility::Visible); // Hidden: 목록 줄 맞춤 유지
	}
}

void ULCONotebookWidget::ApplySearchHintText()
{
	const FText HintText = GetUIText(SearchHintTextKey);
	if (Input_EntrySearch)
	{
		Input_EntrySearch->SetHintText(HintText);
	}
	if (Input_DeductionSearch)
	{
		Input_DeductionSearch->SetHintText(HintText);
	}
	RefreshSearchLabels();
}

void ULCONotebookWidget::SyncSearchInputs()
{
	TGuardValue<bool> Guard(bSyncingSearchInputs, true);
	const FText QueryText = FText::FromString(SearchQuery);

	if (Input_EntrySearch && !Input_EntrySearch->GetText().ToString().Equals(SearchQuery, ESearchCase::CaseSensitive))
	{
		Input_EntrySearch->SetText(QueryText);
	}
	if (Input_DeductionSearch && !Input_DeductionSearch->GetText().ToString().Equals(SearchQuery, ESearchCase::CaseSensitive))
	{
		Input_DeductionSearch->SetText(QueryText);
	}
	RefreshSearchLabels();
}

void ULCONotebookWidget::SetSearchQuery(const FString& NewQuery, FName TagKey, bool bRebuildList)
{
	SearchQuery = NewQuery;
	SearchTagKey = TagKey;
	SyncSearchInputs();

	if (!bRebuildList || !IsInViewport())
	{
		return;
	}

	if (CurrentTab == ELCONotebookTab::Combine)
	{
		RebuildDeductionCandidates();
		RefreshDeductionSlots();
	}
	else if (IsSearchAppliedToCurrentTab())
	{
		RebuildEntryList();
	}
}

void ULCONotebookWidget::HandleSearchTextChanged(const FText& NewText)
{
	if (bSyncingSearchInputs)
	{
		return;
	}

	// 직접 입력 → 태그 클릭 검색 해제
	SetSearchQuery(NewText.ToString(), NAME_None, true);
}

void ULCONotebookWidget::HandleEntryTagClicked(FName TagKey)
{
	const FText TagName = GetTagDisplayName(TagKey);
	if (TagName.IsEmpty())
	{
		return;
	}

	SetSearchQuery(TagName.ToString(), TagKey, true);
}

FText ULCONotebookWidget::GetDeductionHeaderText(ELCONotebookCategory Category) const
{
	FText DefaultText;
	switch (Category)
	{
	case ELCONotebookCategory::Clue:      DefaultText = FText::FromString(TEXT("증거")); break;
	case ELCONotebookCategory::Photo:     DefaultText = FText::FromString(TEXT("사진")); break;
	case ELCONotebookCategory::Testimony: DefaultText = FText::FromString(TEXT("증언")); break;
	case ELCONotebookCategory::Deduction: DefaultText = FText::FromString(TEXT("추리")); break;
	default:                              DefaultText = StaticEnum<ELCONotebookCategory>()->GetDisplayNameTextByValue(static_cast<int64>(Category)); break;
	}

	const FName* Key = DeductionHeaderTextKeys.Find(Category);
	return Key ? GetUITextOrDefault(*Key, DefaultText) : DefaultText;
}

void ULCONotebookWidget::AddListHeader(UPanelWidget* Panel, const FText& HeaderText)
{
	if (!Panel || !WidgetTree)
	{
		return;
	}

	UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Header)
	{
		return;
	}

	Header->SetText(HeaderText);
	Header->SetColorAndOpacity(DeductionHeaderColor);
	if (DeductionHeaderFont.HasValidFont())
	{
		Header->SetFont(DeductionHeaderFont);
	}
	Header->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 머리말 오른쪽 점선 (브러시가 있을 때만: [글자][- - - - -])
	UWidget* HeaderWidget = Header;
	if (ListHeaderLineBrush.GetResourceObject())
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (Row && Line)
		{
			Line->SetBrush(ListHeaderLineBrush);
			Line->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(Header))
			{
				TextSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UHorizontalBoxSlot* LineSlot = Row->AddChildToHorizontalBox(Line))
			{
				LineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				LineSlot->SetVerticalAlignment(VAlign_Center);
				LineSlot->SetPadding(FMargin(12.f, 4.f, 0.f, 0.f));
			}
			Row->SetVisibility(ESlateVisibility::HitTestInvisible);
			HeaderWidget = Row;
		}
	}

	UPanelSlot* HeaderSlot = Panel->AddChild(HeaderWidget);
	if (UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(HeaderSlot))
	{
		ScrollSlot->SetPadding(DeductionHeaderPadding);
	}
	else if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(HeaderSlot))
	{
		VerticalSlot->SetPadding(DeductionHeaderPadding);
	}
}

void ULCONotebookWidget::SortEntriesByGroup(TArray<FLCONotebookEntry>& InOutEntries) const
{
	// 묶음 순위: EntryGroupOrder 순서 → 그 외는 처음 나온 순서 → GroupID 없음은 맨 아래
	TMap<FName, int32> GroupRanks;
	for (int32 i = 0; i < EntryGroupOrder.Num(); ++i)
	{
		if (!EntryGroupOrder[i].IsNone() && !GroupRanks.Contains(EntryGroupOrder[i]))
		{
			GroupRanks.Add(EntryGroupOrder[i], GroupRanks.Num());
		}
	}

	for (const FLCONotebookEntry& Entry : InOutEntries)
	{
		if (!Entry.GroupID.IsNone() && !GroupRanks.Contains(Entry.GroupID))
		{
			GroupRanks.Add(Entry.GroupID, GroupRanks.Num());
		}
	}

	InOutEntries.StableSort([&GroupRanks](const FLCONotebookEntry& A, const FLCONotebookEntry& B)
	{
		const int32* RankA = A.GroupID.IsNone() ? nullptr : GroupRanks.Find(A.GroupID);
		const int32* RankB = B.GroupID.IsNone() ? nullptr : GroupRanks.Find(B.GroupID);
		return (RankA ? *RankA : MAX_int32) < (RankB ? *RankB : MAX_int32);
	});
}

FText ULCONotebookWidget::GetEntryGroupHeaderText(FName GroupID) const
{
	const FName Key(*(EntryGroupHeaderKeyPrefix + GroupID.ToString()));
	return GetUITextOrDefault(Key, FText::FromName(GroupID));
}

void ULCONotebookWidget::BuildCombinePage()
{
	UWidget* SearchRow = Input_DeductionSearch ? Input_DeductionSearch->GetParent() : nullptr;
	UVerticalBox* LeftPage = Panel_DeductionCandidates ? Cast<UVerticalBox>(Panel_DeductionCandidates->GetParent()) : nullptr;
	UVerticalBox* RightPage = Scroll_DeductionResult ? Cast<UVerticalBox>(Scroll_DeductionResult->GetParent()) : nullptr;
	if (!LeftPage || !RightPage || LeftPage == RightPage || LeftPage->GetParent() != RightPage->GetParent()
		|| (SearchRow && SearchRow->GetParent() != LeftPage)
		|| (Txt_DeductionResultTitle && Txt_DeductionResultTitle->GetParent() != RightPage)
		|| (HBox_ResultPager && HBox_ResultPager->GetParent() != RightPage))
	{
		return;
	}

	constexpr float LeftTextInset = 28.f;
	for (const FName Name : { FName(TEXT("Ov_CombineTitle")), FName(TEXT("Txt_CombineHint")) })
	{
		if (UWidget* TextWidget = GetWidgetFromName(Name); TextWidget && TextWidget->GetParent() == LeftPage)
		{
			UVerticalBoxSlot* TextSlot = CastChecked<UVerticalBoxSlot>(TextWidget->Slot);
			FMargin TextPadding = TextSlot->GetPadding();
			TextPadding.Left += LeftTextInset;
			TextSlot->SetPadding(TextPadding);
		}
	}

	if (SearchRow)
	{
		RightPage->AddChildToVerticalBox(SearchRow)->SetPadding(FMargin(0.f, 14.f, 0.f, 8.f));
	}
	RightPage->AddChildToVerticalBox(Panel_DeductionCandidates)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	if (UScrollBox* CandidateScroll = Cast<UScrollBox>(Panel_DeductionCandidates))
	{
		CandidateScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
	}

	if (Txt_DeductionResultTitle)
	{
		const float MeasuredLineSpacing = LCONotebookWidgetPrivate::GetTextLineSpacing(Txt_DeductionResult);
		const float LineSpacing = MeasuredLineSpacing > 1.f ? MeasuredLineSpacing : DetailLineHeight;
		LeftPage->AddChildToVerticalBox(Txt_DeductionResultTitle)->SetPadding(FMargin(LeftTextInset, 12.f, 0.f, 8.f + LineSpacing));
	}
	if (WidgetTree && Txt_DeductionResult && Txt_DeductionResultTitle)
	{
		DeductionComparisonText = WidgetTree->ConstructWidget<URichTextBlock>();
		DeductionComparisonText->SetTextStyleSet(CreateDeductionComparisonStyles(*Txt_DeductionResult, *Txt_DeductionResultTitle));
		DeductionComparisonText->SetAutoWrapText(true);
		DeductionComparisonText->SetLineHeightPercentage(1.3f);
		DeductionComparisonText->SetVisibility(ESlateVisibility::Collapsed);
		LeftPage->AddChildToVerticalBox(DeductionComparisonText)->SetPadding(FMargin(LeftTextInset, 0.f, 12.f, 8.f));
	}
	UVerticalBoxSlot* BodySlot = LeftPage->AddChildToVerticalBox(Scroll_DeductionResult);
	BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BodySlot->SetPadding(FMargin(LeftTextInset, 0.f, 12.f, 0.f));
	if (HBox_ResultPager)
	{
		HBox_ResultPager->SetRenderTranslation(FVector2D::ZeroVector);
		UVerticalBoxSlot* PagerSlot = LeftPage->AddChildToVerticalBox(HBox_ResultPager);
		PagerSlot->SetHorizontalAlignment(HAlign_Center);
		PagerSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}
	bCombineSummaryOnLeft = true;
}

UDataTable* ULCONotebookWidget::CreateDeductionComparisonStyles(const UTextBlock& Body, const UTextBlock& Title)
{
	FRichTextStyleRow DefaultRow;
	DefaultRow.TextStyle.SetFont(Body.GetFont());
	DefaultRow.TextStyle.SetColorAndOpacity(Body.GetColorAndOpacity());

	FRichTextStyleRow EvidenceRow = DefaultRow;
	FSlateFontInfo BoldFont = Title.GetFont();
	BoldFont.Size = Body.GetFont().Size;
	EvidenceRow.TextStyle.SetFont(BoldFont);

	UDataTable* Styles = NewObject<UDataTable>(this, NAME_None, RF_Transient);
	Styles->RowStruct = FRichTextStyleRow::StaticStruct();
	Styles->AddRow(TEXT("Default"), DefaultRow);
	Styles->AddRow(TEXT("Evidence"), EvidenceRow);
	return Styles;
}

FText ULCONotebookWidget::GetDeductionComparison(const FLCONotebookEntry& Entry, const FString& Description, int32& OutLength) const
{
	OutLength = 0;
	if (Entry.Category != ELCONotebookCategory::Deduction)
	{
		return FText::GetEmpty();
	}
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		const FText Comparison = Localization->GetNotebookText(FName(*(Entry.EntryID.ToString() + TEXT("_COMPARISON"))));
		const FString Opening = Comparison.ToString().Replace(TEXT("<Evidence>"), TEXT("")).Replace(TEXT("</>"), TEXT(""));
		if (!Opening.IsEmpty() && Description.StartsWith(Opening, ESearchCase::CaseSensitive))
		{
			OutLength = Opening.Len();
			return Comparison;
		}
	}
	return FText::GetEmpty();
}

FText ULCONotebookWidget::GetDeductionSummary(const FLCONotebookEntry& Entry, FText& OutComparison) const
{
	OutComparison = FText::GetEmpty();
	const FText FullDescription = GetEntryDescription(Entry);
	if (!bCombineSummaryOnLeft)
	{
		return FullDescription;
	}

	FString DescriptionBody = FullDescription.ToString().TrimStartAndEnd();
	const UGameInstance* GameInstance = GetGameInstance();
	if (const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		const FString EntryKey = Entry.EntryID.ToString();
		FText Summary = Localization->GetNotebookText(FName(*(EntryKey + TEXT("_SUMMARY"))));
		if (DeductionComparisonText)
		{
			int32 OpeningLength = 0;
			OutComparison = GetDeductionComparison(Entry, DescriptionBody, OpeningLength);
			if (OpeningLength > 0)
			{
				const FString Opening = DescriptionBody.Left(OpeningLength);
				DescriptionBody.RightChopInline(OpeningLength);
				FString SummaryBody = Summary.ToString().TrimStartAndEnd();
				if (SummaryBody.RemoveFromStart(Opening, ESearchCase::CaseSensitive))
				{
					Summary = FText::FromString(SummaryBody.TrimStartAndEnd());
				}
			}
		}
		if (!Summary.IsEmpty())
		{
			return Summary;
		}
	}

	// Keep the conclusion to one sentence when the opening is shown separately.
	const int32 SentenceLimit = OutComparison.IsEmpty() ? 2 : 1;
	TArray<FString> Words;
	DescriptionBody.ParseIntoArrayWS(Words);
	const FString Description = FString::Join(Words, TEXT(" "));
	constexpr int32 MaxExcerptLength = 180;
	int32 End = FMath::Min(Description.Len(), MaxExcerptLength);
	int32 LastSentenceEnd = 0;
	int32 SentenceCount = 0;
	for (int32 Index = 0; Index < End; ++Index)
	{
		const TCHAR Ch = Description[Index];
		const bool bEastAsianEnd = Ch == TEXT('。') || Ch == TEXT('！') || Ch == TEXT('？');
		if (!bEastAsianEnd && Ch != TEXT('.') && Ch != TEXT('?') && Ch != TEXT('!'))
		{
			continue;
		}
		int32 Next = Index + 1;
		while (Next < End && FCString::Strchr(TEXT(".'\"’”」』)"), Description[Next]) != nullptr)
		{
			++Next;
		}
		if (bEastAsianEnd || Next == Description.Len() || FChar::IsWhitespace(Description[Next]))
		{
			LastSentenceEnd = Next;
			Index = Next - 1;
			if (++SentenceCount == SentenceLimit)
			{
				break;
			}
		}
	}

	if (SentenceCount == SentenceLimit || (Description.Len() > End && LastSentenceEnd > 0))
	{
		End = LastSentenceEnd;
	}
	else if (Description.Len() > End)
	{
		const TSharedRef<IBreakIterator> Break = FBreakIterator::CreateLineBreakIterator();
		Break->SetStringRef(Description);
		const int32 Wrap = Break->MoveToCandidateBefore(End + 1);
		if (Wrap > 0)
		{
			End = Wrap;
		}
		else
		{
			const TSharedRef<IBreakIterator> CharacterBreak = FBreakIterator::CreateCharacterBoundaryIterator();
			CharacterBreak->SetStringRef(Description);
			End = FMath::Max(0, CharacterBreak->MoveToCandidateBefore(End + 1));
		}
	}
	FString Excerpt = Description.Left(End).TrimEnd();
	if (LastSentenceEnd == 0 && End < Description.Len())
	{
		Excerpt += TEXT("…");
	}
	return FText::FromString(Excerpt);
}

void ULCONotebookWidget::SetDeductionResultText(const FText& InText, const FText& InTitle, const FText& Comparison)
{
	if (DeductionComparisonText)
	{
		DeductionComparisonText->SetText(Comparison);
		DeductionComparisonText->SetVisibility(Comparison.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	const FVector2D TextOffset = bCombineSummaryOnLeft ? FVector2D::ZeroVector : FVector2D(-20.f, 0.f);
	if (Scroll_DeductionResult)
	{
		Scroll_DeductionResult->SetRenderTranslation(TextOffset);
	}
	else if (Txt_DeductionResult)
	{
		Txt_DeductionResult->SetRenderTranslation(TextOffset);
	}

	const bool bHasTitle = !InTitle.IsEmpty();

	if (Txt_DeductionResultTitle)
	{
		Txt_DeductionResultTitle->SetRenderTranslation(TextOffset);
		Txt_DeductionResultTitle->SetText(InTitle);
		Txt_DeductionResultTitle->SetVisibility(bHasTitle ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (Txt_DeductionResult)
	{
		// 제목 위젯이 없으면 본문 맨 위에 제목을 붙임
		if (!Txt_DeductionResultTitle && bHasTitle && !InText.IsEmpty())
		{
			SetResultBodyText(FText::Format(FText::FromString(TEXT("{0}\n\n{1}")), InTitle, InText));
		}
		else
		{
			SetResultBodyText(InText);
		}
	}

	if (Scroll_DeductionResult)
	{
		Scroll_DeductionResult->ScrollToStart();
	}
}

void ULCONotebookWidget::RebuildDeductionCandidates()
{
	// 후보에 포커스가 있었으면 다시 그린 뒤 포커스를 되돌림
	const bool bRefocusAfterRebuild = HasFocusedItem(DeductionItemWidgets);
	CancelReadDwell();   // 후보 인덱스가 바뀌므로
	ON_SCOPE_EXIT
	{
		if (bRefocusAfterRebuild)
		{
			FocusInitialNextTick();
		}
	};

	DeductionCandidates.Reset();
	AllDeductionCandidates.Reset();
	DeductionItemWidgets.Reset();

	// 분류별 묶음 (머리말 표시용)
	struct FCandidateGroup
	{
		ELCONotebookCategory Category;
		int32 StartIndex;
		int32 Count;
	};
	TArray<FCandidateGroup> Groups;
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;

	if (const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
	{
		for (const ELCONotebookCategory Category : DeductionCandidateCategories)
		{
			TArray<FLCONotebookEntry> Entries = Notebook->GetEntriesByCategory(Category);
			if (Story && Category == ELCONotebookCategory::Deduction)
			{
				Entries.RemoveAll([Story](const FLCONotebookEntry& Entry)
				{
					return Story->HasCompletedAllDeductionUses(Entry.EntryID);
				});
			}
			// The hidden wall number (6974) is a door code, not deduction evidence.
			Entries.RemoveAll([](const FLCONotebookEntry& Entry) { return Entry.EntryID == FName(TEXT("E18")); });
			// 분수대 벨보이 사진(???)은 기록용이라 조합 후보에서 제외
			Entries.RemoveAll([](const FLCONotebookEntry& Entry) { return Entry.EntryID == FName(TEXT("PHOTO_BELLBOY_FOUNTAIN")); });
			if (const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this))
			{
				Entries.RemoveAll([PhotoQuest](const FLCONotebookEntry& Entry)
				{
					return PhotoQuest->IsCommissionPhoto(Entry.EntryID);
				});
			}
			if (Entries.Num() == 0)
			{
				continue;
			}

			// 단서·증언은 수첩 탭과 같은 묶음 순서로 정렬 (머리말은 분류 단위만)
			TArray<FLCONotebookEntry> SortedEntries = Entries;
			if (GroupedCategories.Contains(Category))
			{
				SortEntriesByGroup(SortedEntries);
			}

			AllDeductionCandidates.Append(SortedEntries);

			// 태그 검색 (화면 목록만 거름, 슬롯은 전체 기준)
			if (!SearchQuery.IsEmpty())
			{
				SortedEntries.RemoveAll([this](const FLCONotebookEntry& Entry) { return !PassesSearch(Entry); });
			}
			if (SortedEntries.Num() == 0)
			{
				continue;
			}

			Groups.Add({ Category, DeductionCandidates.Num(), SortedEntries.Num() });
			DeductionCandidates.Append(SortedEntries);
		}
	}

	// 수첩에서 사라진 항목은 슬롯에서도 제거 (불러오기 등). 검색으로 가려진 항목은 유지
	SelectedDeductionIDs.RemoveAll([this](const FName& ID)
	{
		return !AllDeductionCandidates.ContainsByPredicate([ID](const FLCONotebookEntry& Entry) { return Entry.EntryID == ID; });
	});

	if (!Panel_DeductionCandidates)
	{
		return;
	}

	Panel_DeductionCandidates->ClearChildren();

	// 검색 결과 0개 → 후보 목록 자리에 "일치하는 기록이 없습니다" 한 줄 (검색어가 없으면 기존처럼 빈 목록)
	if (Groups.Num() == 0 && !SearchQuery.TrimStartAndEnd().IsEmpty())
	{
		AddListHeader(Panel_DeductionCandidates, GetUIText(SearchNoResultTextKey));
	}

	if (!ListItemWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCONotebook] ListItemWidgetClass가 비어 있음"));
		return;
	}

	const ULCOTutorialSubsystem* Tutorials = GameInstance ? GameInstance->GetSubsystem<ULCOTutorialSubsystem>() : nullptr;
	const UImage* PracticePin = Cast<UImage>(GetWidgetFromName(TEXT("Img_Pin1")));
	const bool bShowPracticePins = PracticePin && Tutorials && AllDeductionCandidates.ContainsByPredicate(
		[Tutorials](const FLCONotebookEntry& Entry) { return Tutorials->IsCombinePracticeEntry(Entry.EntryID); });
	if (UTextBlock* Hint = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_CombineHint"))))
	{
		Hint->SetText(GetUIText(bShowPracticePins ? TEXT("NOTEBOOK_COMBINE_PRACTICE_HINT") : TEXT("NOTEBOOK_COMBINE_HINT")));
	}

	for (const FCandidateGroup& Group : Groups)
	{
		// 분류 머리말
		AddListHeader(Panel_DeductionCandidates, GetDeductionHeaderText(Group.Category));

		// 항목 (DeductionItemWidgets 인덱스 = DeductionCandidates 인덱스)
		for (int32 i = Group.StartIndex; i < Group.StartIndex + Group.Count; ++i)
		{
			ULCONotebookListItemWidget* Item = CreateWidget<ULCONotebookListItemWidget>(GetOwningPlayer(), ListItemWidgetClass);
			if (!Item)
			{
				DeductionItemWidgets.Add(nullptr);
				continue;
			}

			Item->SetItemData(i, GetEntryTitle(DeductionCandidates[i]), DeductionCandidates[i].bIsNew);
			Item->SetSelected(SelectedDeductionIDs.Contains(DeductionCandidates[i].EntryID));
			Item->OnItemClicked.AddUniqueDynamic(this, &ThisClass::HandleDeductionCandidateClicked);
			Item->OnItemFocused.AddUniqueDynamic(this, &ThisClass::HandleDeductionCandidateFocused);
			Item->OnItemUnfocused.AddUniqueDynamic(this, &ThisClass::HandleReadDwellItemUnfocused);
			ApplyEntryTags(Item, DeductionCandidates[i]);
			const bool bPracticeTarget = bShowPracticePins && Tutorials->IsCombinePracticeEntry(DeductionCandidates[i].EntryID);
			Item->SetDone(!bPracticeTarget && IsEntryDone(DeductionCandidates[i]));
			if (bPracticeTarget)
			{
				Item->AddCombinePracticePin(PracticePin->GetBrush());
			}
			Panel_DeductionCandidates->AddChild(Item);
			DeductionItemWidgets.Add(Item);
		}
	}
}

void ULCONotebookWidget::RefreshDeductionSlots()
{
	UTextBlock* SlotTexts[MaxDeductionSlots] = { Txt_DeductionSlot1, Txt_DeductionSlot2 };

	const FText EmptyText = GetUIText(DeductionEmptySlotTextKey);

	for (int32 SlotIndex = 0; SlotIndex < MaxDeductionSlots; ++SlotIndex)
	{
		if (!SlotTexts[SlotIndex])
		{
			continue;
		}

		FText SlotText = EmptyText;
		if (SelectedDeductionIDs.IsValidIndex(SlotIndex))
		{
			const FName ID = SelectedDeductionIDs[SlotIndex];
			if (const FLCONotebookEntry* Entry = AllDeductionCandidates.FindByPredicate([ID](const FLCONotebookEntry& E) { return E.EntryID == ID; }))
			{
				SlotText = GetEntryTitle(*Entry);
			}
		}
		SlotTexts[SlotIndex]->SetText(SlotText);
	}

	// 슬롯 카드 모양 (사진 / 분류 아이콘 / 빈 칸)
	for (int32 SlotIndex = 0; SlotIndex < MaxDeductionSlots; ++SlotIndex)
	{
		const FLCONotebookEntry* SlotEntry = nullptr;
		if (SelectedDeductionIDs.IsValidIndex(SlotIndex))
		{
			const FName ID = SelectedDeductionIDs[SlotIndex];
			SlotEntry = AllDeductionCandidates.FindByPredicate([ID](const FLCONotebookEntry& E) { return E.EntryID == ID; });
		}
		UpdateDeductionSlotVisual(SlotIndex, SlotEntry);
	}

	// 목록 선택 표시
	for (int32 i = 0; i < DeductionItemWidgets.Num(); ++i)
	{
		if (DeductionItemWidgets[i] && DeductionCandidates.IsValidIndex(i))
		{
			DeductionItemWidgets[i]->SetSelected(SelectedDeductionIDs.Contains(DeductionCandidates[i].EntryID));
		}
	}
}

void ULCONotebookWidget::UpdateDeductionSlotVisual(int32 SlotIndex, const FLCONotebookEntry* Entry)
{
	UImage* Photos[MaxDeductionSlots] = { Img_DeductionSlot1, Img_DeductionSlot2 };
	UImage* Icons[MaxDeductionSlots] = { Img_DeductionSlotIcon1, Img_DeductionSlotIcon2 };
	UImage* Papers[MaxDeductionSlots] = { Img_SlotBG1, Img_SlotBG2 };
	UImage* Empties[MaxDeductionSlots] = { Img_SlotEmpty1, Img_SlotEmpty2 };
	if (SlotIndex < 0 || SlotIndex >= MaxDeductionSlots)
	{
		return;
	}

	UTexture2D* PhotoTexture = Entry ? ULCOPhotoSubsystem::ResolveEntryImage(this, *Entry) : nullptr;
	UTexture2D* IconTexture = (Entry && !PhotoTexture) ? CategoryIcons.FindRef(Entry->Category).Get() : nullptr;

	auto Show = [](UImage* Image, bool bShow)
	{
		if (Image)
		{
			Image->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
	};

	if (Photos[SlotIndex] && PhotoTexture)
	{
		ULCONotebookListItemWidget::SetFittedTexture(Photos[SlotIndex], PhotoTexture, 0.94f);
	}
	Show(Photos[SlotIndex], PhotoTexture != nullptr);

	if (Icons[SlotIndex] && IconTexture)
	{
		Icons[SlotIndex]->SetBrushFromTexture(IconTexture);
	}
	Show(Icons[SlotIndex], IconTexture != nullptr);

	// 빈 슬롯 = 점선, 채워진 슬롯 = 카드 종이
	Show(Papers[SlotIndex], Entry != nullptr);
	Show(Empties[SlotIndex], Entry == nullptr);
}

void ULCONotebookWidget::HandleDeductionCandidateClicked(int32 ItemIndex)
{
	if (!DeductionCandidates.IsValidIndex(ItemIndex))
	{
		return;
	}

	FLCONotebookEntry& Entry = DeductionCandidates[ItemIndex];

	// 넣기 / 빼기
	if (SelectedDeductionIDs.Contains(Entry.EntryID))
	{
		SelectedDeductionIDs.Remove(Entry.EntryID);
	}
	else if (SelectedDeductionIDs.Num() < MaxDeductionSlots)
	{
		SelectedDeductionIDs.Add(Entry.EntryID);
	}

	// 클릭한 항목 내용 보여주기 + 읽음 처리
	ShowDeductionCandidateDetail(ItemIndex, true);

	RefreshDeductionSlots();
}

void ULCONotebookWidget::ShowDeductionCandidateDetail(int32 ItemIndex, bool bMarkRead)
{
	if (!DeductionCandidates.IsValidIndex(ItemIndex))
	{
		return;
	}

	const FLCONotebookEntry& Entry = DeductionCandidates[ItemIndex];

	// 항목 내용 보여주기 (추리 항목이면 예전 독백 다시 읽기)
	FText Comparison;
	const FText Summary = GetDeductionSummary(Entry, Comparison);
	SetDeductionResultText(Summary, GetEntryTitle(Entry), Comparison);

	if (bMarkRead)
	{
		MarkDeductionCandidateReadAt(ItemIndex);
	}
}

void ULCONotebookWidget::MarkDeductionCandidateReadAt(int32 ItemIndex)
{
	if (!DeductionCandidates.IsValidIndex(ItemIndex))
	{
		return;
	}

	FLCONotebookEntry& Entry = DeductionCandidates[ItemIndex];

	// 읽음 처리
	if (Entry.bIsNew)
	{
		Entry.bIsNew = false;
		if (DeductionItemWidgets.IsValidIndex(ItemIndex) && DeductionItemWidgets[ItemIndex])
		{
			DeductionItemWidgets[ItemIndex]->SetIsNew(false);
		}

		if (ULCONotebookSubsystem* Notebook = GetNotebookSubsystem())
		{
			TGuardValue<bool> Guard(bIsRefreshing, true);
			Notebook->MarkEntryAsRead(Entry.EntryID);
		}
	}
}

void ULCONotebookWidget::RemoveDeductionSlot(int32 SlotIndex)
{
	if (SelectedDeductionIDs.IsValidIndex(SlotIndex))
	{
		SelectedDeductionIDs.RemoveAt(SlotIndex);
		RefreshDeductionSlots();
	}
}

void ULCONotebookWidget::HandleDeductionSlot1Clicked() { RemoveDeductionSlot(0); }
void ULCONotebookWidget::HandleDeductionSlot2Clicked() { RemoveDeductionSlot(1); }

void ULCONotebookWidget::HandleDeductionClearClicked()
{
	SelectedDeductionIDs.Reset();
	RefreshDeductionSlots();
	ShowDeductionHintOrClear();
}

bool ULCONotebookWidget::HasAvailableDeduction() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story)
	{
		return false;
	}

	// GetUnlockableFlags = 아직 없고 조건을 모두 갖춘 플래그 (증언은 대화로 얻으므로 추리(K)만 확인)
	for (const ELCOStoryFlag Flag : Story->GetUnlockableFlags())
	{
		if (ULCOStorySubsystem::IsDeductionFlag(Flag))
		{
			return true;
		}
	}
	return false;
}

void ULCONotebookWidget::ShowDeductionHintOrClear()
{
	// 결과 칸은 비우고, 조합 가능한 추리가 있으면 주인공 독백으로 힌트
	SetDeductionResultText(FText::GetEmpty());
	ShowDeductionHintMonologue();
}

void ULCONotebookWidget::ShowDeductionHintMonologue()
{
	if (HasAvailableDeduction())
	{
		ULCOMonologueSubsystem::ShowMonologue(this, GetUITextOrDefault(DeductionHintTextKey, FText::FromString(TEXT("흠… 뭔가 이어 볼 만한 단서가 있을 것 같은데."))));
	}
}

void ULCONotebookWidget::PlayDeductionSound(const TSoftObjectPtr<USoundBase>& Sound)
{
	if (Sound.IsNull())
	{
		return;
	}

	if (USoundBase* LoadedSound = Sound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, LoadedSound, 1.0f, 1.0f, 0.0f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}

void ULCONotebookWidget::HandleDeductionCombineClicked()
{
	const UGameInstance* GameInstance = GetGameInstance();
	ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story)
	{
		return;
	}

	ELCOStoryFlag MatchedFlag = ELCOStoryFlag::K01;
	ELCODeductionResult Result;
	{
		// 획득 → 수첩 기록 → OnNotebookChanged 로 목록이 중간에 다시 그려지지 않도록 막음
		TGuardValue<bool> Guard(bIsRefreshing, true);
		Result = Story->TryDeduce(SelectedDeductionIDs, MatchedFlag);
	}

	FText ResultText;
	FText ResultTitle;
	FText ResultComparison;
	FName NewDeductionID = NAME_None;
	switch (Result)
	{
	case ELCODeductionResult::Success:
	{
		// 방금 기록한 추리의 요약은 조합 탭에 표시
		NewDeductionID = ULCOStorySubsystem::GetFlagName(MatchedFlag);
		FLCONotebookEntry DeductionEntry;
		if (const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem();
			Notebook && Notebook->FindEntry(NewDeductionID, DeductionEntry))
		{
			ResultText = GetDeductionSummary(DeductionEntry, ResultComparison);

			// 결과 제목: "새로운 추리 — 제목"
			const FText TitleFormat = GetUITextOrDefault(DeductionSuccessTitleTextKey, FText::FromString(TEXT("새로운 추리 — {0}")));
			ResultTitle = FText::Format(TitleFormat, GetEntryTitle(DeductionEntry));
		}
		SelectedDeductionIDs.Reset();

		// 새 추리 항목이 검색에 걸려 안 보이거나 스크롤이 어긋나지 않도록 검색어 비움 (목록은 아래에서 다시 그림)
		SetSearchQuery(FString(), NAME_None, false);
		break;
	}
	case ELCODeductionResult::AlreadyKnown:
		ResultText = GetUIText(DeductionAlreadyKnownTextKey);
		// 이미 아는 추리도 조합은 맞은 것이므로 조합대를 비움
		SelectedDeductionIDs.Reset();
		break;
	case ELCODeductionResult::NotEnough:
		ResultText = GetUIText(DeductionNotEnoughTextKey);
		break;
	default:
	{
		// 실패해도 선택은 유지 (하나만 바꿔서 다시 시도할 수 있게)
		// 실패 문구는 주인공 반응이므로 독백 UI로 띄우고 결과 칸은 비움. 독백 UI를 못 쓰면 기존처럼 결과 칸에 표시
		// 연속으로 실패해도 매번 바로 반응이 보이도록 큐를 거치지 않고 즉시 교체
		if (DeductionFailTextKeys.Num() > 0)
		{
			const FText FailText = GetUIText(DeductionFailTextKeys[FMath::RandRange(0, DeductionFailTextKeys.Num() - 1)]);
			if (!ULCOMonologueSubsystem::ShowMonologueImmediate(this, FailText))
			{
				ResultText = FailText;
			}
		}
		break;
	}
	}

	RebuildDeductionCandidates();
	RefreshDeductionSlots();
	SetDeductionResultText(ResultText, ResultTitle, ResultComparison);

	// 효과음 + 성공 독백 (성공 시 결과 칸 표시는 위에서 그대로 유지)
	if (Result == ELCODeductionResult::Success)
	{
		PlayDeductionSound(DeductionSuccessSound);
		const int32 NumKeys = DeductionSuccessMonologueKeys.Num();
		if (NumKeys > 0)
		{
			// 직전 문구는 빼고 고름 (연속 성공 때 같은 문장 반복 방지). 1개뿐이면 그대로
			// 표시는 큐를 거치지 않고 즉시 교체 (쿨다운 무시)
			int32 PickIndex = FMath::RandRange(0, NumKeys - 1);
			if (NumKeys > 1 && LastSuccessMonologueIndex >= 0 && LastSuccessMonologueIndex < NumKeys)
			{
				PickIndex = FMath::RandRange(0, NumKeys - 2);
				if (PickIndex >= LastSuccessMonologueIndex)
				{
					++PickIndex;
				}
			}
			LastSuccessMonologueIndex = PickIndex;
			ULCOMonologueSubsystem::ShowMonologueImmediate(this, GetUIText(DeductionSuccessMonologueKeys[PickIndex]));
		}
	}
	else if (Result == ELCODeductionResult::NoMatch)
	{
		PlayDeductionSound(DeductionFailSound);
	}

	// 새 추리 항목이 보이도록 후보 목록 스크롤
	if (!NewDeductionID.IsNone())
	{
		if (UScrollBox* CandidateScroll = Cast<UScrollBox>(Panel_DeductionCandidates))
		{
			const int32 NewIndex = DeductionCandidates.IndexOfByPredicate([NewDeductionID](const FLCONotebookEntry& E) { return E.EntryID == NewDeductionID; });
			if (DeductionItemWidgets.IsValidIndex(NewIndex) && DeductionItemWidgets[NewIndex])
			{
				CandidateScroll->ScrollWidgetIntoView(DeductionItemWidgets[NewIndex], true);
			}
		}
	}

	OnDeductionResult(Result);
}

// ======================================================================
// 키보드 (방향키 / WASD 이동, Enter 선택, Tab 탭 전환, 포커스 테두리)
// ======================================================================

FReply ULCONotebookWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsInViewport())
	{
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	const bool bTabKey = Key == EKeys::Tab || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder;
	if (bEntryReaderOpen && (Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key)))
	{
		if (!InKeyEvent.IsRepeat()) ReturnToEntryList();
		return FReply::Handled();
	}
	if (EditingSearchInput.IsValid())
	{
		if (Key == EKeys::Enter || Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
		{
			SetEditingSearch(nullptr);
			FocusInitial();
			return FReply::Handled();
		}
		if (bTabKey)
		{
			return FReply::Handled();
		}
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}
	if (ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
	{
		if (!InKeyEvent.IsRepeat()) CloseNotebookByPlayer();
		return FReply::Handled();
	}

	// 여닫는 연출 중: 이동·선택·탭 키 무시 (J / Esc는 그대로 → 닫기)
	if (BookAnimState != EBookAnimState::None)
	{
		const bool bMenuKey = bTabKey || Key == EKeys::Enter || Key == EKeys::SpaceBar
			|| (!Key.IsMouseButton() && ULCOGameSettingsSubsystem::IsConfirmKeyForWorld(this, Key))
			|| Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Left || Key == EKeys::Right
			|| Key == EKeys::W || Key == EKeys::A || Key == EKeys::S || Key == EKeys::D;
		if (bMenuKey)
		{
			return FReply::Handled();
		}
	}

	// Tab / Shift+Tab: 큰 탭 전환 (인벤토리와 같음). Slate Tab 이동과 IA_Sense(Tab)로 안 넘어가게 항상 소비
	if (bTabKey)
	{
		if (!InKeyEvent.IsRepeat())
		{
			const bool bPreviousTab = Key == EKeys::Gamepad_LeftShoulder || (Key == EKeys::Tab && InKeyEvent.IsShiftDown());
			CycleTab(bPreviousTab ? -1 : 1);
		}
		return FReply::Handled();
	}

	// Objective tracks: Up/Down, W/S, D-pad and left-stick vertical order.
	const int32 ArrowStep = (Key == EKeys::Up || Key == EKeys::W) ? -1 : ((Key == EKeys::Down || Key == EKeys::S) ? 1 : 0);
	const int32 CategoryStep = ArrowStep != 0 ? ArrowStep
		: ((Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) ? -1
			: ((Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) ? 1 : 0));
	if (CategoryStep != 0 && CanStepObjectiveCategory())
	{
		if (!InKeyEvent.IsRepeat())
		{
			SelectObjectiveCategory(FMath::Clamp(ObjectiveCategoryTracks.IndexOfByKey(SelectedObjectiveTrack) + CategoryStep, 0, ObjectiveCategoryTracks.Num() - 1));
			FocusInitialNextTick();
		}
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply ULCONotebookWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 검색창에 입력 중: 검색창이 처리하지 않은 키(J 토글, O 옵션, I 인벤토리 등)가 게임 입력으로 올라가지 않게 막음
	// (글자는 KeyChar로 따로 들어가므로 입력에는 영향 없음)
	if (IsInViewport() && EditingSearchInput.IsValid())
	{
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply ULCONotebookWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		if (EditingSearchInput.IsValid())
		{
			SetEditingSearch(nullptr);
			FocusInitial();
		}
		else if (bEntryReaderOpen) ReturnToEntryList();
		else CloseNotebookByPlayer();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCONotebookWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton()))
	{
		if (!EditingSearchInput.IsValid()) CloseNotebookByPlayer();
		return FReply::Handled();
	}
	// 빈 곳 클릭으로 포커스가 게임 화면으로 빠지면 방향키 조작이 끊기므로 여기서 받음 (인벤토리와 같음)
	return FReply::Handled();
}

void ULCONotebookWidget::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);
	if (UEditableTextBox* Search = EditingSearchInput.Get())
	{
		const TSharedPtr<SWidget> Cached = Search->GetCachedWidget();
		if (!Cached.IsValid() || !NewWidgetPath.ContainsWidget(Cached.Get()))
		{
			SetEditingSearch(nullptr);
		}
	}

	UButton* FrameButtons[NumFocusFrames];
	UImage* FrameImages[NumFocusFrames];
	GetFocusFrameWidgets(FrameButtons, FrameImages);

	for (int32 i = 0; i < NumFocusFrames; ++i)
	{
		const TSharedPtr<SWidget> SlateButton = FrameButtons[i] ? FrameButtons[i]->GetCachedWidget() : nullptr;
		FocusFrameFocused[i] = SlateButton.IsValid() && NewWidgetPath.ContainsWidget(SlateButton.Get());
	}

	ApplyFocusFrames();
}

void ULCONotebookWidget::HandleFocusFrameButtonHoverChanged()
{
	ApplyFocusFrames();
}

void ULCONotebookWidget::GetFocusFrameWidgets(UButton* (&OutButtons)[NumFocusFrames], UImage* (&OutImages)[NumFocusFrames]) const
{
	OutButtons[0] = Btn_DetailPrev;       OutImages[0] = Img_Focus_DetailPrev;
	OutButtons[1] = Btn_DetailNext;       OutImages[1] = Img_Focus_DetailNext;
	OutButtons[2] = Btn_ResultPrev;       OutImages[2] = Img_Focus_ResultPrev;
	OutButtons[3] = Btn_ResultNext;       OutImages[3] = Img_Focus_ResultNext;
	OutButtons[4] = Btn_DeductionSlot1;   OutImages[4] = Img_Focus_DeductionSlot1;
	OutButtons[5] = Btn_DeductionSlot2;   OutImages[5] = Img_Focus_DeductionSlot2;
	OutButtons[6] = Btn_DeductionCombine; OutImages[6] = Img_Focus_DeductionCombine;
	OutButtons[7] = Btn_DeductionClear;   OutImages[7] = Img_Focus_DeductionClear;
	OutButtons[8] = ReaderBack;          OutImages[8] = ReaderBackFocus;
	OutButtons[9] = ReaderPrev;          OutImages[9] = ReaderPrevFocus;
	OutButtons[10] = ReaderNext;         OutImages[10] = ReaderNextFocus;
	OutButtons[11] = EntrySearchButton;  OutImages[11] = EntrySearchFocus;
	OutButtons[12] = DeductionSearchButton; OutImages[12] = DeductionSearchFocus;
}

void ULCONotebookWidget::ApplyFocusFrames()
{
	UButton* FrameButtons[NumFocusFrames];
	UImage* FrameImages[NumFocusFrames];
	GetFocusFrameWidgets(FrameButtons, FrameImages);

	for (int32 i = 0; i < NumFocusFrames; ++i)
	{
		if (!FrameImages[i])
		{
			continue;
		}

		const bool bHovered = FrameButtons[i] && FrameButtons[i]->IsHovered();
		FrameImages[i]->SetVisibility((FocusFrameFocused[i] && !bHovered) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void ULCONotebookWidget::FocusInitialNextTick()
{
	if (FocusTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FocusTickerHandle);
	}

	// Core 티커: 일시정지 중에도 동작
	TWeakObjectPtr<ULCONotebookWidget> WeakThis(this);
	FocusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (ULCONotebookWidget* Self = WeakThis.Get())
		{
			Self->FocusTickerHandle.Reset();
			Self->FocusInitial();
		}
		return false;
	}));
}

void ULCONotebookWidget::FocusInitial()
{
	if (!IsInViewport())
	{
		return;
	}

	if (bEntryReaderOpen && ReaderBack)
	{
		ReaderBack->SetUserFocus(GetOwningPlayer());
		return;
	}
	ULCONotebookListItemWidget* Target = nullptr;
	switch (CurrentTab)
	{
	case ELCONotebookTab::Combine:
		// 조합 후보는 선택 = 칸 넣기라서 첫 후보부터
		Target = PickFocusItem(DeductionItemWidgets, INDEX_NONE);
		break;
	default:
		Target = CurrentTab == ELCONotebookTab::Objective
			? PickFocusItem(ObjectiveCategoryItemWidgets, ObjectiveCategoryTracks.IndexOfByKey(SelectedObjectiveTrack))
			: PickFocusItem(EntryItemWidgets, SelectedEntryIndex);
		break;
	}

	if (Target)
	{
		Target->FocusItem();
		return;
	}

	UButton* Search = CurrentTab == ELCONotebookTab::Combine ? DeductionSearchButton.Get()
		: (IsSearchAppliedToCurrentTab() ? EntrySearchButton.Get() : nullptr);
	if (Search && Search->IsVisible())
	{
		Search->SetUserFocus(GetOwningPlayer());
		return;
	}
	SetKeyboardFocus();
}

ULCONotebookListItemWidget* ULCONotebookWidget::PickFocusItem(const TArray<TObjectPtr<ULCONotebookListItemWidget>>& Items, int32 PreferredIndex)
{
	if (Items.IsValidIndex(PreferredIndex) && Items[PreferredIndex])
	{
		return Items[PreferredIndex];
	}

	for (ULCONotebookListItemWidget* Item : Items)
	{
		if (Item)
		{
			return Item;
		}
	}
	return nullptr;
}

bool ULCONotebookWidget::HasFocusedItem(const TArray<TObjectPtr<ULCONotebookListItemWidget>>& Items)
{
	for (const ULCONotebookListItemWidget* Item : Items)
	{
		if (Item && Item->IsItemFocused())
		{
			return true;
		}
	}
	return false;
}

void ULCONotebookWidget::CycleTab(int32 Direction)
{
	const TPair<UButton*, ELCONotebookTab> Tabs[] =
	{
		{ Btn_Tab_Objective, ELCONotebookTab::Objective },
		{ Btn_Tab_Clue,      ELCONotebookTab::Clue },
		{ Btn_Tab_Testimony, ELCONotebookTab::Testimony },
		{ Btn_Tab_Photo,     ELCONotebookTab::Photo },
		{ Btn_Tab_Deduction, ELCONotebookTab::Deduction },
		{ Btn_Tab_Combine,   ELCONotebookTab::Combine },
	};

	// 버튼이 없거나 숨긴 탭은 건너뜀
	TArray<ELCONotebookTab> Available;
	for (const TPair<UButton*, ELCONotebookTab>& Tab : Tabs)
	{
		if (Tab.Key && Tab.Key->GetVisibility() != ESlateVisibility::Collapsed && Tab.Key->GetVisibility() != ESlateVisibility::Hidden)
		{
			Available.Add(Tab.Value);
		}
	}

	if (Available.Num() == 0)
	{
		return;
	}

	const int32 Count = Available.Num();
	const int32 CurrentIndex = Available.IndexOfByKey(CurrentTab);
	const int32 NextIndex = (CurrentIndex == INDEX_NONE)
		? 0
		: (CurrentIndex + (Direction >= 0 ? 1 : Count - 1)) % Count;

	// 탭 소리 + SelectTab (SelectTab 끝에서 첫 포커스)
	SelectTabByPlayer(Available[NextIndex]);
}

void ULCONotebookWidget::BuildSearchControl(UEditableTextBox* Box, TObjectPtr<UButton>& Button,
	TObjectPtr<UTextBlock>& Label, TObjectPtr<UImage>& Focus)
{
	UPanelWidget* Parent = Box ? Box->GetParent() : nullptr;
	if (!WidgetTree || !Parent) return;

	const int32 Index = Parent->GetChildIndex(Box);
	UPanelSlot* OriginalSlot = Box->Slot;
	Parent->RemoveChildAt(Index);
	UWidgetSwitcher* Control = WidgetTree->ConstructWidget<UWidgetSwitcher>();
	Parent->InsertChildAt(Index, Control, OriginalSlot);

	Button = WidgetTree->ConstructWidget<UButton>();
	const FEditableTextBoxStyle& TextStyle = Box->GetWidgetStyle();
	FButtonStyle ButtonStyle;
	ButtonStyle.SetNormal(FSlateNoResource());
	ButtonStyle.SetHovered(FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.f,
		FLinearColor(0.38f, 0.18f, 0.10f, 0.65f), 1.f));
	ButtonStyle.SetPressed(ButtonStyle.Hovered);
	ButtonStyle.SetNormalPadding(FMargin(0.f));
	ButtonStyle.SetPressedPadding(FMargin(0.f));
	Button->SetStyle(ButtonStyle);
	Button->SetPressMethod(EButtonPressMethod::DownAndUp);
	Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);
	Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleFocusFrameButtonHoverChanged);

	UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>();
	Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetFont(TextStyle.TextStyle.Font);
	Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* LabelSlot = Content->AddChildToOverlay(Label);
	LabelSlot->SetHorizontalAlignment(HAlign_Left);
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(TextStyle.Padding);
	Focus = WidgetTree->ConstructWidget<UImage>();
	Focus->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.f,
		FLinearColor(0.38f, 0.18f, 0.10f, 0.9f), 1.f));
	Focus->SetVisibility(ESlateVisibility::Hidden);
	UOverlaySlot* FocusSlot = Content->AddChildToOverlay(Focus);
	FocusSlot->SetHorizontalAlignment(HAlign_Fill);
	FocusSlot->SetVerticalAlignment(VAlign_Fill);
	UButtonSlot* ContentSlot = CastChecked<UButtonSlot>(Button->AddChild(Content));
	ContentSlot->SetHorizontalAlignment(HAlign_Fill);
	ContentSlot->SetVerticalAlignment(VAlign_Fill);

	Control->AddChild(Button);
	Control->AddChild(Box);
	Control->SetActiveWidgetIndex(0);
}

void ULCONotebookWidget::RefreshSearchLabels()
{
	const bool bIsHint = SearchQuery.IsEmpty();
	const FText Text = bIsHint ? GetUIText(SearchHintTextKey) : FText::FromString(SearchQuery);
	const FLinearColor Color = bIsHint ? FLinearColor(0.35f, 0.29f, 0.23f, 0.65f) : FLinearColor(0.03f, 0.025f, 0.02f);
	for (UTextBlock* Label : { EntrySearchLabel.Get(), DeductionSearchLabel.Get() })
	{
		if (!Label) continue;
		Label->SetText(Text);
		Label->SetColorAndOpacity(Color);
	}
}

void ULCONotebookWidget::ActivateEntrySearch()
{
	SetEditingSearch(Input_EntrySearch);
}

void ULCONotebookWidget::ActivateDeductionSearch()
{
	SetEditingSearch(Input_DeductionSearch);
}

void ULCONotebookWidget::SetEditingSearch(UEditableTextBox* Box)
{
	if (EditingSearchInput.Get() == Box) return;
	UEditableTextBox* Previous = EditingSearchInput.Get();
	EditingSearchInput.Reset();
	if (Previous)
	{
		if (UWidgetSwitcher* Control = Cast<UWidgetSwitcher>(Previous->GetParent()))
		{
			Control->SetActiveWidgetIndex(0);
		}
	}
	if (Box)
	{
		if (UWidgetSwitcher* Control = Cast<UWidgetSwitcher>(Box->GetParent()))
		{
			EditingSearchInput = Box;
			Control->SetActiveWidget(Box);
			Box->SetUserFocus(GetOwningPlayer());
		}
	}
}

void ULCONotebookWidget::HandleEntryFocused(int32 ItemIndex)
{
	if (UsesEntryReader())
	{
		SelectedEntryIndex = ItemIndex;
		return;
	}
	// Focus previews the objective. Read it after dwelling or confirming.
	if (ItemIndex != SelectedEntryIndex)
	{
		SelectEntry(ItemIndex, /*bMarkRead=*/false);
	}
	StartReadDwell(ItemIndex, /*bDeduction=*/false);
}

void ULCONotebookWidget::HandleDeductionCandidateFocused(int32 ItemIndex)
{
	// 조합 탭: 포커스로는 설명만 바꿈. 칸에 넣고 빼기는 Enter(클릭)로만, 읽음은 1초 머물렀을 때
	ShowDeductionCandidateDetail(ItemIndex, /*bMarkRead=*/false);
	StartReadDwell(ItemIndex, /*bDeduction=*/true);
}

void ULCONotebookWidget::HandleReadDwellItemUnfocused(int32 ItemIndex)
{
	if (ItemIndex == ReadDwellIndex)
	{
		CancelReadDwell();
	}
}

void ULCONotebookWidget::StartReadDwell(int32 ItemIndex, bool bDeduction)
{
	CancelReadDwell();

	// 이미 읽은 항목이면 기다릴 필요 없음
	const TArray<FLCONotebookEntry>& Entries = bDeduction ? DeductionCandidates : CurrentEntries;
	if (!Entries.IsValidIndex(ItemIndex) || !Entries[ItemIndex].bIsNew)
	{
		return;
	}

	ReadDwellIndex = ItemIndex;
	bReadDwellDeduction = bDeduction;

	// Core 티커 (일시정지 중에도 동작). 시간이 되면 아직 같은 항목에 포커스가 있을 때만 읽음
	TWeakObjectPtr<ULCONotebookWidget> WeakThis(this);
	ReadDwellTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		ULCONotebookWidget* Self = WeakThis.Get();
		if (!Self)
		{
			return false;
		}

		Self->ReadDwellTickerHandle.Reset();
		const int32 Index = Self->ReadDwellIndex;
		const bool bIsDeduction = Self->bReadDwellDeduction;
		Self->ReadDwellIndex = INDEX_NONE;

		const TArray<TObjectPtr<ULCONotebookListItemWidget>>& Items = bIsDeduction ? Self->DeductionItemWidgets : Self->EntryItemWidgets;
		if (Self->IsInViewport() && Items.IsValidIndex(Index) && Items[Index] && Items[Index]->IsItemFocused())
		{
			if (bIsDeduction)
			{
				Self->MarkDeductionCandidateReadAt(Index);
			}
			else
			{
				Self->MarkEntryReadAt(Index);
			}
		}
		return false;
	}), FMath::Max(0.f, FocusReadDelay));
}

void ULCONotebookWidget::CancelReadDwell()
{
	if (ReadDwellTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ReadDwellTickerHandle);
		ReadDwellTickerHandle.Reset();
	}
	ReadDwellIndex = INDEX_NONE;
}

void ULCONotebookWidget::HandleTrackedTrackChanged(ELCOObjectiveTrack Track)
{
	if (CurrentTab == ELCONotebookTab::Objective) RefreshObjectiveTrackDetail();
	RefreshObjectiveTrackingLabels();
}

void ULCONotebookWidget::RefreshObjectiveTrackingLabels()
{
	if (CurrentTab != ELCONotebookTab::Objective) return;
	const ULocalPlayer* LP = GetOwningLocalPlayer();
	const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	if (!Guide) return;
	const TArray<FLCOActiveObjective> Active = Guide->GetActiveObjectives();
	for (int32 Index = 0; Index < CurrentEntries.Num(); ++Index)
	{
		if (!EntryItemWidgets.IsValidIndex(Index) || !EntryItemWidgets[Index]) continue;
		const FLCONotebookEntry& Entry = CurrentEntries[Index];
		bool bTracking = false;
		for (const FLCOActiveObjective& Objective : Active)
			if (Objective.ObjectiveKey == Entry.EntryID && Objective.Track == Guide->GetTrackedTrack()) bTracking = true;
		EntryItemWidgets[Index]->SetObjectiveStatus(Entry.ObjectiveTrack != ELCOObjectiveTrack::Main && !bObjectiveCategoryFilterActive, bTracking);
	}
}

void ULCONotebookWidget::RefreshDetailChecklist(FName ObjectiveKey)
{
	if (!VBox_DetailChecklist) return;
	PopulatePhotoChecklist(*VBox_DetailChecklist, ObjectiveKey);
	VBox_DetailChecklist->SetVisibility(VBox_DetailChecklist->GetChildrenCount() > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULCONotebookWidget::PopulatePhotoChecklist(UVerticalBox& Checklist, FName ObjectiveKey)
{
	Checklist.ClearChildren();
	if (!WidgetTree) return;
	const ULCOPhotoQuestSubsystem* PhotoQuest = ULCOPhotoQuestSubsystem::Get(this);
	if (!PhotoQuest) return;
	for (const FLCOPhotoSpotChecklistEntry& Entry : PhotoQuest->GetSpotChecklist(ObjectiveKey))
	{
		UOverlay* Row = WidgetTree->ConstructWidget<UOverlay>();
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		if (Txt_DetailDescription) Text->SetFont(Txt_DetailDescription->GetFont());
		const FName TextKey(*FString::Printf(TEXT("PHOTO_SPOT_%s"), *Entry.SpotID.ToString()));
		Text->SetText(GetUIText(TextKey));
		const FSlateColor Color = Entry.bCaptured ? FSlateColor(ChecklistDoneColor) : (Txt_DetailDescription ? Txt_DetailDescription->GetColorAndOpacity() : FSlateColor(FLinearColor::White));
		Text->SetColorAndOpacity(Color);
		UOverlaySlot* TextSlot = Row->AddChildToOverlay(Text);
		TextSlot->SetHorizontalAlignment(HAlign_Left);
		TextSlot->SetVerticalAlignment(VAlign_Center);
		if (Entry.bCaptured)
		{
			UImage* Line = WidgetTree->ConstructWidget<UImage>();
			Line->SetColorAndOpacity(ChecklistDoneColor);
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.ImageSize = FVector2D(1.f, 2.f);
			Line->SetBrush(Brush);
			UOverlaySlot* LineSlot = Row->AddChildToOverlay(Line);
			LineSlot->SetHorizontalAlignment(HAlign_Fill);
			LineSlot->SetVerticalAlignment(VAlign_Center);
		}
		UVerticalBoxSlot* ChecklistRowSlot = Checklist.AddChildToVerticalBox(Row);
		ChecklistRowSlot->SetHorizontalAlignment(HAlign_Left);
		ChecklistRowSlot->SetPadding(FMargin(0.f, 3.f));
	}
}

void ULCONotebookWidget::BuildObjectivePage()
{
	if (!WidgetTree || !Switcher_Pages || ObjectivePageIndex != INDEX_NONE) return;
	UHorizontalBox* Page = WidgetTree->ConstructWidget<UHorizontalBox>();
	ObjectivePageIndex = Switcher_Pages->AddChild(Page) ? Switcher_Pages->GetChildrenCount() - 1 : INDEX_NONE;

	// 다른 탭 페이지(HBox_EntryPage)의 제목·여백을 그대로 따라 함 → 탭마다 제목 위치·첫 줄이 같음
	const UWidget* EntryTitle = GetWidgetFromName(TEXT("Ov_PageTitle"));
	const UImage* EntryTitleStroke = Cast<UImage>(GetWidgetFromName(TEXT("Img_Ov_PageTitleStroke")));
	auto MakeTitle = [this, EntryTitle, EntryTitleStroke](UVerticalBox* Column, bool bVisible) -> UTextBlock*
	{
		UOverlay* Title = WidgetTree->ConstructWidget<UOverlay>();
		if (EntryTitleStroke)
		{
			UImage* Stroke = WidgetTree->ConstructWidget<UImage>();
			Stroke->SetBrush(EntryTitleStroke->GetBrush());
			Stroke->SetColorAndOpacity(EntryTitleStroke->GetColorAndOpacity());
			UOverlaySlot* StrokeSlot = Title->AddChildToOverlay(Stroke);
			if (const UOverlaySlot* Src = Cast<UOverlaySlot>(EntryTitleStroke->Slot))
			{
				StrokeSlot->SetPadding(Src->GetPadding());
				StrokeSlot->SetHorizontalAlignment(Src->GetHorizontalAlignment());
				StrokeSlot->SetVerticalAlignment(Src->GetVerticalAlignment());
			}
		}
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		if (Txt_PageTitle)
		{
			Text->SetFont(Txt_PageTitle->GetFont());
			Text->SetColorAndOpacity(Txt_PageTitle->GetColorAndOpacity());
			// UTextLayoutWidget exposes no getter for its protected Justification property.
			if (const FByteProperty* JustificationProp = FindFProperty<FByteProperty>(Txt_PageTitle->GetClass(), TEXT("Justification")))
			{
				Text->SetJustification(static_cast<ETextJustify::Type>(JustificationProp->GetPropertyValue_InContainer(Txt_PageTitle)));
			}
			if (const UOverlaySlot* Src = Cast<UOverlaySlot>(Txt_PageTitle->Slot))
			{
				UOverlaySlot* TextSlot = Title->AddChildToOverlay(Text);
				TextSlot->SetPadding(Src->GetPadding());
				TextSlot->SetHorizontalAlignment(Src->GetHorizontalAlignment());
				TextSlot->SetVerticalAlignment(Src->GetVerticalAlignment());
			}
			else
			{
				Title->AddChildToOverlay(Text);
			}
			Text->SetText(Txt_PageTitle->GetText());
		}
		else
		{
			Title->AddChildToOverlay(Text);
		}
		// 오른쪽 페이지는 자리만 차지 (Hidden: 높이 유지) → 양쪽 첫 줄 높이 같음
		if (bVisible)
		{
			Title->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			// 오른쪽 페이지: 제목 글자 / 붓선은 숨기고 자리만 차지. 이 자리에 '추적 중' 도장을 찍음
			for (int32 ChildIndex = 0; ChildIndex < Title->GetChildrenCount(); ++ChildIndex)
			{
				if (UWidget* Child = Title->GetChildAt(ChildIndex)) Child->SetVisibility(ESlateVisibility::Hidden);
			}
			Title->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ObjectiveRightTitleArea = Title;
		}
		UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(Title);
		if (const UVerticalBoxSlot* Src = EntryTitle ? Cast<UVerticalBoxSlot>(EntryTitle->Slot) : nullptr)
		{
			TitleSlot->SetPadding(Src->GetPadding());
			TitleSlot->SetHorizontalAlignment(Src->GetHorizontalAlignment());
		}
		return Text;
	};

	auto Column = [this, Page, &MakeTitle](UScrollBox*& OutScroll, UVerticalBox*& OutRows, const TCHAR* EntryColumnName, const FMargin& FallbackPadding, bool bTitleVisible) -> UTextBlock*
	{
		UVerticalBox* ColumnBox = WidgetTree->ConstructWidget<UVerticalBox>();
		UTextBlock* Title = MakeTitle(ColumnBox, bTitleVisible);
		OutScroll = WidgetTree->ConstructWidget<UScrollBox>();
		if (const UScrollBox* Template = Cast<UScrollBox>(Panel_EntryList)) OutScroll->SetWidgetStyle(Template->GetWidgetStyle());
		OutScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		OutScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
		OutRows = WidgetTree->ConstructWidget<UVerticalBox>();
		OutScroll->AddChild(OutRows);
		UVerticalBoxSlot* ScrollSlot = ColumnBox->AddChildToVerticalBox(OutScroll);
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		UHorizontalBoxSlot* ColumnSlot = Page->AddChildToHorizontalBox(ColumnBox);
		ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		const UWidget* EntryColumn = GetWidgetFromName(EntryColumnName);
		const UHorizontalBoxSlot* Src = EntryColumn ? Cast<UHorizontalBoxSlot>(EntryColumn->Slot) : nullptr;
		ColumnSlot->SetPadding(Src ? Src->GetPadding() : FallbackPadding);
		return Title;
	};
	UScrollBox* LeftScroll = nullptr;
	UScrollBox* RightScroll = nullptr;
	UVerticalBox* LeftRows = nullptr;
	UVerticalBox* RightRows = nullptr;
	ObjectivePageTitle = Column(LeftScroll, LeftRows, TEXT("VBox_Left"), FMargin(28.f, 0.f, 30.f, 0.f), true);
	Column(RightScroll, RightRows, TEXT("VBox_Right"), FMargin(30.f, 0.f, 28.f, 0.f), false);
	ObjectiveLeftScroll = LeftScroll;
	ObjectiveRightScroll = RightScroll;
	ObjectiveLeftRows = LeftRows;
	ObjectiveRightRows = RightRows;
}

void ULCONotebookWidget::UpdateObjectiveDescriptionLayout()
{
	if (!ObjectiveDescriptionRows || !ObjectiveRightRows || !Txt_DetailDescription || !WidgetTree || !FSlateApplication::IsInitialized()) return;
	// 설명은 체크박스 폭 + 간격만큼 들여씀 (제목 글자 시작과 맞춤)
	const float Width = ObjectiveRightRows->GetCachedGeometry().GetLocalSize().X - (FMath::Max(1.f, ObjectiveRightLinePitch) * 0.65f + 8.f);
	if (Width <= 1.f || FMath::IsNearlyEqual(Width, ObjectiveDescriptionWidth, 0.5f)) return;
	ObjectiveDescriptionWidth = Width;
	ObjectiveDescriptionRows->ClearChildren();
	const float Pitch = FMath::Max(1.f, ObjectiveRightLinePitch);
	const FSlateFontInfo Font = Txt_DetailDescription->GetFont();
	const float FontHeight = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(Font);
	// Explicit wrapping gives every physical text line its own fixed-height notebook row.
	for (const FString& Line : WrapTextLines(ObjectiveDescriptionSource, Width, Font))
	{
		USizeBox* Row = WidgetTree->ConstructWidget<USizeBox>();
		Row->SetHeightOverride(Pitch);
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetFont(Font);
		Text->SetColorAndOpacity(Txt_DetailDescription->GetColorAndOpacity());
		Text->SetAutoWrapText(false);
		Text->SetMargin(FMargin(0.f));
		Text->SetLineHeightPercentage(Pitch / FMath::Max(1.f, FontHeight));
		Text->SetApplyLineHeightToBottomLine(true);
		Text->SetText(FText::FromString(Line));
		Row->SetContent(Text);
		CastChecked<USizeBoxSlot>(Text->Slot)->SetVerticalAlignment(VAlign_Top);
		ObjectiveDescriptionRows->AddChildToVerticalBox(Row);
	}
}

void ULCONotebookWidget::RefreshObjectiveTrackDetail()
{
	if (CurrentTab != ELCONotebookTab::Objective || !ObjectiveRightRows) return;
	ObjectiveRightRows->ClearChildren();
	ShowObjectiveTrackingStamp(false);
	ObjectiveDescriptionRows = nullptr;
	ObjectiveDescriptionSource.Reset();
	ObjectiveDescriptionWidth = -1.f;
	const ULocalPlayer* LP = GetOwningLocalPlayer();
	const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	if (!Guide || !WidgetTree || !Txt_DetailDescription) return;
	USizeBox* Offset = WidgetTree->ConstructWidget<USizeBox>();
	Offset->SetHeightOverride(FMath::Max(0.f, ObjectiveRightFirstLineOffset));
	ObjectiveRightRows->AddChildToVerticalBox(Offset);

	// 현재 목표를 테이프로 붙인 메모 카드로 표시 (제목 = 손글씨, 설명 = 본문 글꼴, 추적 중이면 카드 모서리에 도장)
	auto AddCard = [this](const FText& Title, const FText& Description, bool bTracking, FName ObjectiveKey)
	{
		auto Solid = [](const FLinearColor& Color, float Radius)
		{
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.TintColor = FSlateColor(Color);
			Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			return Brush;
		};
		UOverlay* CardRoot = WidgetTree->ConstructWidget<UOverlay>();

		// 그림자 (카드보다 살짝 오른쪽 아래)
		UBorder* Shadow = WidgetTree->ConstructWidget<UBorder>();
		Shadow->SetBrush(Solid(FLinearColor(0.f, 0.f, 0.f, 0.16f), 3.f));
		UOverlaySlot* ShadowSlot = CardRoot->AddChildToOverlay(Shadow);
		ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
		ShadowSlot->SetVerticalAlignment(VAlign_Fill);
		ShadowSlot->SetPadding(FMargin(4.f, 16.f, 0.f, 0.f));

		// 카드
		UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
		Card->SetBrush(Solid(FLinearColor(0.985f, 0.962f, 0.902f, 1.f), 2.f));
		Card->SetPadding(FMargin(26.f, 22.f, 26.f, 24.f));
		UVerticalBox* CardText = WidgetTree->ConstructWidget<UVerticalBox>();
		Card->SetContent(CardText);
		UOverlaySlot* CardSlot = CardRoot->AddChildToOverlay(Card);
		CardSlot->SetHorizontalAlignment(HAlign_Fill);
		CardSlot->SetVerticalAlignment(VAlign_Fill);
		CardSlot->SetPadding(FMargin(0.f, 12.f, 4.f, 4.f));

		UTextBlock* TitleText = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo TitleFont = Txt_PageTitle ? Txt_PageTitle->GetFont() : Txt_DetailDescription->GetFont();
		if (Txt_PageTitle) TitleFont.Size = FMath::Max(14, FMath::RoundToInt(TitleFont.Size * 0.82f));
		TitleText->SetFont(TitleFont);
		TitleText->SetColorAndOpacity(Txt_PageTitle ? Txt_PageTitle->GetColorAndOpacity() : Txt_DetailDescription->GetColorAndOpacity());
		TitleText->SetAutoWrapText(true);
		TitleText->SetText(Title);
		CardText->AddChildToVerticalBox(TitleText);

		if (!Description.IsEmpty())
		{
			UTextBlock* DescText = WidgetTree->ConstructWidget<UTextBlock>();
			DescText->SetFont(Txt_DetailDescription->GetFont());
			const FLinearColor Ink = Txt_DetailDescription->GetColorAndOpacity().GetSpecifiedColor();
			DescText->SetColorAndOpacity(FSlateColor(FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * 0.8f)));
			DescText->SetAutoWrapText(true);
			DescText->SetLineHeightPercentage(1.25f);
			DescText->SetText(Description);
			if (UVerticalBoxSlot* DescSlot = CardText->AddChildToVerticalBox(DescText))
			{
				DescSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
			}
		}

		if (ObjectiveKey == FName(TEXT("OBJECTIVE_SUB_PHOTO_MAIN")))
		{
			UVerticalBox* Checklist = WidgetTree->ConstructWidget<UVerticalBox>();
			PopulatePhotoChecklist(*Checklist, ObjectiveKey);
			if (Checklist->GetChildrenCount() > 0)
			{
				UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
				Label->SetFont(Txt_DetailDescription->GetFont());
				Label->SetColorAndOpacity(Txt_DetailDescription->GetColorAndOpacity());
				Label->SetAutoWrapText(true);
				Label->SetText(GetUIText(TEXT("PHOTO_SPOT_CHECKLIST_TITLE")));
				CardText->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.f, 18.f, 0.f, 4.f));
				CardText->AddChildToVerticalBox(Checklist);
			}
		}

		// 테이프 (카드 위쪽 가운데, 살짝 기울임)
		USizeBox* TapeBox = WidgetTree->ConstructWidget<USizeBox>();
		TapeBox->SetWidthOverride(92.f);
		TapeBox->SetHeightOverride(26.f);
		UBorder* Tape = WidgetTree->ConstructWidget<UBorder>();
		Tape->SetBrush(Solid(FLinearColor(0.90f, 0.85f, 0.68f, 0.78f), 1.f));
		TapeBox->SetContent(Tape);
		TapeBox->SetRenderTransformAngle(3.f);
		UOverlaySlot* TapeSlot = CardRoot->AddChildToOverlay(TapeBox);
		TapeSlot->SetHorizontalAlignment(HAlign_Center);
		TapeSlot->SetVerticalAlignment(VAlign_Top);

		// 도장 (카드 오른쪽 위 모서리에 걸치게)
		if (bTracking)
		{
			const FLinearColor StampInk(0.60f, 0.12f, 0.09f, 0.82f);
			auto Outline = [](const FLinearColor& Color, float Width, float Radius)
			{
				FSlateBrush Brush;
				Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
				Brush.TintColor = FSlateColor(FLinearColor::Transparent);
				Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
				Brush.OutlineSettings.Width = Width;
				Brush.OutlineSettings.Color = FSlateColor(Color);
				Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
				Brush.OutlineSettings.bUseBrushTransparency = false;
				return Brush;
			};
			UBorder* StampOuter = WidgetTree->ConstructWidget<UBorder>();
			StampOuter->SetBrush(Outline(StampInk, 2.5f, 5.f));
			StampOuter->SetPadding(FMargin(3.f));
			UBorder* StampInner = WidgetTree->ConstructWidget<UBorder>();
			StampInner->SetBrush(Outline(FLinearColor(StampInk.R, StampInk.G, StampInk.B, StampInk.A * 0.6f), 1.f, 3.f));
			StampInner->SetPadding(FMargin(12.f, 1.f, 12.f, 1.f));
			UTextBlock* StampText = WidgetTree->ConstructWidget<UTextBlock>();
			FSlateFontInfo StampFont = TitleFont;
			StampFont.Size = FMath::Max(10, FMath::RoundToInt(TitleFont.Size * 0.72f));
			StampText->SetFont(StampFont);
			StampText->SetColorAndOpacity(FSlateColor(StampInk));
			StampText->SetText(GetUIText(TEXT("NOTEBOOK_OBJECTIVE_TRACKING")));
			StampInner->SetContent(StampText);
			StampOuter->SetContent(StampInner);
			StampOuter->SetRenderTransformAngle(-10.f);
			StampOuter->SetRenderTranslation(FVector2D(8.f, -4.f));
			UOverlaySlot* StampSlot = CardRoot->AddChildToOverlay(StampOuter);
			StampSlot->SetHorizontalAlignment(HAlign_Right);
			StampSlot->SetVerticalAlignment(VAlign_Top);
		}

		// 카드 전체를 살짝 기울임
		CardRoot->SetRenderTransformAngle(-1.2f);
		CardRoot->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UVerticalBoxSlot* RootSlot = ObjectiveRightRows->AddChildToVerticalBox(CardRoot))
		{
			// 위쪽 여유: 도장 / 테이프가 스크롤 영역 위로 삐져나가 잘리지 않게
			RootSlot->SetPadding(FMargin(8.f, 22.f, 18.f, 6.f));
		}
	};

	// Completion history is still recorded/saved by the guide; this page shows only the current objective.
	if (Guide->IsTrackComplete(SelectedObjectiveTrack))
	{
		AddCard(GetUIText(TEXT("NOTEBOOK_OBJECTIVE_DONE")), FText::GetEmpty(), false, NAME_None);
		return;
	}
	for (const FLCOActiveObjective& Active : Guide->GetActiveObjectives())
	{
		if (Active.Track != SelectedObjectiveTrack) continue;
		FLCONotebookEntry Entry;
		ULCONotebookSubsystem* Notebook = GetNotebookSubsystem();
		if (Notebook) Notebook->FindEntry(Active.ObjectiveKey, Entry);
		Entry.EntryID = Active.ObjectiveKey;
		Entry.Category = ELCONotebookCategory::Objective;
		AddCard(GetEntryTitle(Entry), GetEntryDescription(Entry), Guide->GetTrackedTrack() == SelectedObjectiveTrack,
			Active.ObjectiveKey);
		if (Notebook)
		{
			TGuardValue<bool> ReadGuard(bIsRefreshing, true);
			Notebook->MarkEntryAsRead(Active.ObjectiveKey);
		}
		break;
	}
}

void ULCONotebookWidget::ShowObjectiveTrackingStamp(bool bShow)
{
	if (!ObjectiveRightTitleArea || !WidgetTree) return;
	if (!ObjectiveTrackingStamp && bShow)
	{
		const FLinearColor Ink(0.58f, 0.10f, 0.08f, 0.8f);
		// 겹 테두리 도장: 바깥 테두리 + 안쪽 테두리 + 글자
		auto MakeOutline = [](const FLinearColor& Color, float Width, float Radius)
		{
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.TintColor = FSlateColor(FLinearColor::Transparent);
			Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
			Brush.OutlineSettings.Width = Width;
			Brush.OutlineSettings.Color = FSlateColor(Color);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Brush.OutlineSettings.bUseBrushTransparency = false;
			return Brush;
		};
		UBorder* Outer = WidgetTree->ConstructWidget<UBorder>();
		Outer->SetBrush(MakeOutline(Ink, 2.5f, 5.f));
		Outer->SetPadding(FMargin(3.f));
		UBorder* Inner = WidgetTree->ConstructWidget<UBorder>();
		Inner->SetBrush(MakeOutline(FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * 0.7f), 1.f, 3.f));
		Inner->SetPadding(FMargin(12.f, 2.f, 12.f, 2.f));
		Inner->SetHorizontalAlignment(HAlign_Center);
		Inner->SetVerticalAlignment(VAlign_Center);
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_ObjectiveTrackingStamp"));
		FSlateFontInfo Font = Txt_PageTitle ? Txt_PageTitle->GetFont() : (Txt_DetailDescription ? Txt_DetailDescription->GetFont() : FSlateFontInfo());
		Font.Size = FMath::Max(10, FMath::RoundToInt(Font.Size * 0.62f));
		Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(Ink));
		Inner->SetContent(Label);
		Outer->SetContent(Inner);
		// 손으로 찍은 도장처럼 기울임
		Outer->SetRenderTransformAngle(-9.f);
		UOverlaySlot* StampSlot = ObjectiveRightTitleArea->AddChildToOverlay(Outer);
		StampSlot->SetHorizontalAlignment(HAlign_Right);
		StampSlot->SetVerticalAlignment(VAlign_Center);
		StampSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		ObjectiveTrackingStamp = Outer;
	}
	if (!ObjectiveTrackingStamp) return;
	if (UTextBlock* Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("Txt_ObjectiveTrackingStamp"))))
	{
		Label->SetText(GetUIText(TEXT("NOTEBOOK_OBJECTIVE_TRACKING")));
	}
	ObjectiveTrackingStamp->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULCONotebookWidget::RebuildObjectiveCategoryList(const TArray<FLCONotebookEntry>& Objectives)
{
	const bool bCategoryHadFocus = HasFocusedItem(ObjectiveCategoryItemWidgets);
	ObjectiveCategoryItemWidgets.Reset();
	ObjectiveCategoryTracks = { ELCOObjectiveTrack::Main };
	const ULocalPlayer* LP = GetOwningLocalPlayer();
	const ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	if (Guide && Guide->IsTrackStarted(ELCOObjectiveTrack::Past)) ObjectiveCategoryTracks.Add(ELCOObjectiveTrack::Past);
	for (const FLCONotebookEntry& Entry : Objectives)
		if (Entry.ObjectiveTrack != ELCOObjectiveTrack::Main && Entry.ObjectiveTrack != ELCOObjectiveTrack::Past)
			ObjectiveCategoryTracks.AddUnique(Entry.ObjectiveTrack);
	if (!ObjectiveCategoryTracks.Contains(SelectedObjectiveTrack)) SelectedObjectiveTrack = ELCOObjectiveTrack::Main;
	UVerticalBox* Categories = ObjectiveLeftRows;
	if (!Categories) return;
	Categories->ClearChildren();
	Categories->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	USizeBox* Offset = WidgetTree->ConstructWidget<USizeBox>();
	Offset->SetHeightOverride(FMath::Max(0.f, ObjectiveLeftFirstLineOffset));
	Categories->AddChildToVerticalBox(Offset);
	TSubclassOf<ULCONotebookListItemWidget> CategoryClass = FloorItemWidgetClass.LoadSynchronous();
	if (!CategoryClass) CategoryClass = ListItemWidgetClass;
	if (!CategoryClass) return;
	for (int32 Index = 0; Index < ObjectiveCategoryTracks.Num(); ++Index)
	{
		const ELCOObjectiveTrack Track = ObjectiveCategoryTracks[Index];
		// 카드 제목 = 목표 줄 이름 (메인 / 의뢰 구분 표시 없이), 카드 아랫줄 = 그 줄의 지금 할 일
		FText Label;
		if (Track == ELCOObjectiveTrack::Main) Label = GetUIText(TEXT("NOTEBOOK_OBJECTIVE_CAT_FALL"));
		else if (Track == ELCOObjectiveTrack::Past) Label = GetUIText(TEXT("NOTEBOOK_OBJECTIVE_CAT_PAST"));
		else
		{
			const FLCONotebookEntry* Entry = Objectives.FindByPredicate([Track](const FLCONotebookEntry& E) { return E.ObjectiveTrack == Track; });
			Label = Entry ? GetEntryTitle(*Entry) : FText::GetEmpty();
		}
		FText Current;
		if (Guide && Guide->IsTrackComplete(Track))
		{
			Current = GetUIText(TEXT("NOTEBOOK_OBJECTIVE_DONE"));
		}
		else if (Guide)
		{
			for (const FLCOActiveObjective& Active : Guide->GetActiveObjectives())
			{
				if (Active.Track != Track) continue;
				FLCONotebookEntry ActiveEntry;
				if (const ULCONotebookSubsystem* Notebook = GetNotebookSubsystem()) Notebook->FindEntry(Active.ObjectiveKey, ActiveEntry);
				ActiveEntry.EntryID = Active.ObjectiveKey;
				ActiveEntry.Category = ELCONotebookCategory::Objective;
				Current = GetEntryTitle(ActiveEntry);
				break;
			}
		}
		// 의뢰는 카드 제목과 지금 할 일이 같으면 아랫줄 생략
		if (Current.EqualTo(Label)) Current = FText::GetEmpty();
		ULCONotebookListItemWidget* Item = CreateWidget<ULCONotebookListItemWidget>(GetOwningPlayer(), CategoryClass);
		if (!Item) continue;
		Item->SetItemData(Index, Label, false);
		// 인덱스 카드 (제목 = 손글씨, 아랫줄 = 지금 할 일)
		if (Txt_DetailDescription)
		{
			FSlateFontInfo TitleFont = Txt_PageTitle ? Txt_PageTitle->GetFont() : Txt_DetailDescription->GetFont();
			if (Txt_PageTitle) TitleFont.Size = FMath::Max(14, FMath::RoundToInt(TitleFont.Size * 0.7f));
			FSlateFontInfo SubFont = Txt_DetailDescription->GetFont();
			SubFont.Size = FMath::Max(10, FMath::RoundToInt(SubFont.Size * 0.85f));
			Item->ConfigureObjectiveCard(Current, TitleFont, SubFont, Txt_DetailDescription->GetColorAndOpacity());
		}
		Item->SetSelected(Track == SelectedObjectiveTrack);
		Item->OnItemClicked.AddUniqueDynamic(this, &ThisClass::HandleObjectiveCategoryClicked);
		Item->OnItemFocused.AddUniqueDynamic(this, &ThisClass::HandleObjectiveCategoryClicked);
		if (UVerticalBoxSlot* CardSlot = Categories->AddChildToVerticalBox(Item))
		{
			// 카드 사이 간격, 선택 카드가 오른쪽으로 튀어나올 자리
			CardSlot->SetPadding(FMargin(4.f, 0.f, 18.f, 12.f));
		}
		ObjectiveCategoryItemWidgets.Add(Item);
	}
	bObjectiveCategoryFilterActive = true;
	if (Txt_EmptyList) Txt_EmptyList->SetVisibility(ESlateVisibility::Hidden);
	if (bCategoryHadFocus)
	{
		const int32 Index = ObjectiveCategoryTracks.IndexOfByKey(SelectedObjectiveTrack);
		if (ObjectiveCategoryItemWidgets.IsValidIndex(Index)) ObjectiveCategoryItemWidgets[Index]->FocusItem();
	}
}

void ULCONotebookWidget::HandleObjectiveCategoryClicked(int32 CategoryIndex)
{
	SelectObjectiveCategory(CategoryIndex);
}

void ULCONotebookWidget::SelectObjectiveCategory(int32 CategoryIndex)
{
	if (!CanStepObjectiveCategory() || !ObjectiveCategoryTracks.IsValidIndex(CategoryIndex)) return;
	ULocalPlayer* LP = GetOwningLocalPlayer();
	ULCOObjectiveGuideSubsystem* Guide = LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	if (Guide && Guide->IsObjectiveTrackingLocked()) return;
	const ELCOObjectiveTrack Track = ObjectiveCategoryTracks[CategoryIndex];
	if (Guide) Guide->SetTrackedTrack(Track);
	const bool bChangedCategory = SelectedObjectiveTrack != Track;
	SelectedObjectiveTrack = Track;
	if (bChangedCategory && ObjectiveRightScroll) ObjectiveRightScroll->ScrollToStart();
	for (int32 I = 0; I < ObjectiveCategoryItemWidgets.Num(); ++I)
		if (ObjectiveCategoryItemWidgets[I]) ObjectiveCategoryItemWidgets[I]->SetSelected(I == CategoryIndex);
	RefreshObjectiveTrackDetail();
}

bool ULCONotebookWidget::CanStepObjectiveCategory() const
{
	return CurrentTab == ELCONotebookTab::Objective && BookAnimState == EBookAnimState::None
		&& bObjectiveCategoryFilterActive && !ObjectiveCategoryTracks.IsEmpty();
}
