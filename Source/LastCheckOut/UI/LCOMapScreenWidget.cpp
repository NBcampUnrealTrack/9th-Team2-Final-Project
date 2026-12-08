#include "UI/LCOMapScreenWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookTypes.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCONotebookListItemWidget.h"

namespace LCOMapScreen
{
	// 1920x1080 기준 배치 (시안 Saved/UIMock/MapScreen/MapScreen_1F_ko.png와 같은 값)
	const FVector2D ScreenSize(1920.f, 1080.f);

	// 청사진 종이: 왼쪽 위 위치와 지도 둘레 여백 (위쪽은 도면 제목 자리)
	const FVector2D SheetPos(44.f, 22.f);
	constexpr float SheetPadLeft = 26.f;
	constexpr float SheetPadTop = 58.f;
	constexpr float SheetPadRight = 26.f;
	constexpr float SheetPadBottom = 22.f;

	// 모눈 한 칸 = 지도 텍스처 250.8px (수첩 지도 탭의 52.6px 칸과 같은 비율)
	constexpr float GridTileInTexturePixels = 250.8f;

	// 오른쪽 종이 카드
	const FVector2D CardPos(1346.f, 100.f);
	const FVector2D CardSize(534.f, 900.f);
	constexpr float CardContentX = 62.f;   // 카드 왼쪽에서 글자 시작까지
	constexpr float CardMarginLineX = 44.f; // 빨간 여백 선

	const FVector2D CloseButtonPos(1832.f, 34.f);
	constexpr float CloseButtonSize = 48.f;

	constexpr float MarkerSize = 30.f;

	// 색 (sRGB)
	const FColor Ink(31, 56, 107);
	const FColor BlueprintPaper(209, 222, 230);
	const FColor Paper(240, 233, 214);
	const FColor Dark(40, 32, 26);
	const FColor Red(176, 52, 44);
	const FColor HeaderColor(120, 100, 85);
	const FColor LocationColor(52, 86, 160);
	const FColor LegendTextColor(60, 50, 42);
	const FColor RuleColor(205, 208, 214);
	const FColor MarginColor(226, 168, 158);
	const FColor KeyOutline(90, 78, 66);
	const FColor KeyFill(250, 246, 236);

	// 범례 아이콘: 본관 1F 지도 텍스처에서 잘라 씀 (텍스처 px, 2086x1621)
	const FBox2f LegendStairs(FVector2f(770.f, 686.f), FVector2f(838.f, 752.f));
	const FBox2f LegendElevator(FVector2f(800.f, 572.f), FVector2f(834.f, 606.f));
	const FBox2f LegendGarden(FVector2f(410.f, 630.f), FVector2f(470.f, 690.f));
	const FVector2f LegendTextureSize(2086.f, 1621.f);

	FLinearColor Lin(const FColor& Color, float Alpha = 1.f)
	{
		FLinearColor Result = FLinearColor::FromSRGBColor(Color);
		Result.A = Alpha;
		return Result;
	}

	// 챕터 진행 순서 (모르는 ID / 없음 = 0)
	int32 GetChapterOrder(FName ChapterID)
	{
		if (ChapterID == LCOStoryIDs::Chapter1) { return 1; }
		if (ChapterID == LCOStoryIDs::Chapter2) { return 2; }
		if (ChapterID == LCOStoryIDs::Chapter3) { return 3; }
		return 0;
	}

	FString GetCurrentLevelPackageName(const UWorld* World)
	{
		return World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
	}
}

ULCOMapScreenWidget::ULCOMapScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	MapData = TSoftObjectPtr<ULCONotebookMapData>(FSoftObjectPath(TEXT("/Game/Data/DA/DA_NotebookMap.DA_NotebookMap")));
	TabItemWidgetClass = TSoftClassPtr<ULCONotebookListItemWidget>(FSoftObjectPath(TEXT("/Game/UI/NoteBook/WBP_NotebookFloorItem.WBP_NotebookFloorItem_C")));
	RoomTextColor = LCOMapScreen::Lin(LCOMapScreen::Ink);
	RoomChipColor = LCOMapScreen::Lin(LCOMapScreen::BlueprintPaper, 0.88f);
	LeaderColor = LCOMapScreen::Lin(LCOMapScreen::Red, 0.9f);
	SetIsFocusable(true);
}

// ======================================================================
// 열기 / 닫기
// ======================================================================

bool ULCOMapScreenWidget::CanOpenFor(APlayerController* PlayerController, TSubclassOf<ULCOMapScreenWidget> WidgetClass)
{
	if (!PlayerController || !PlayerController->IsLocalController())
	{
		return false;
	}

	// 일시정지 메뉴 / 대화 로그 등으로 이미 멈춰 있으면 열지 않음
	if (UGameplayStatics::IsGamePaused(PlayerController))
	{
		return false;
	}

	// 인벤토리 / 수첩 / 퍼즐 / 휴대폰 / 컨테이너 / 연출(행동 제한) / 택시 인트로·이름 입력(대화 로그 차단)
	if (const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController))
	{
		if (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsPhoneMenuOpen() || LCOPC->IsContainerOpen()
			|| LCOPC->IsActionRestricted() || LCOPC->IsDialogueLogBlocked() || LCOPC->IsLoadingActive())
		{
			return false;
		}
	}
	if (PlayerController->bShowMouseCursor)
	{
		return false;
	}

	// 퀵슬롯 휠이 열려 있으면 열지 않음
	if (const ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(PlayerController->GetPawn()))
	{
		if (const ULCOQuickSlotComponent* QuickSlot = PlayerCharacter->GetQuickSlot(); QuickSlot && QuickSlot->IsWheelOpen())
		{
			return false;
		}
	}

	// 대화 중에는 열지 않음 (대화 로그와 다름)
	if (const ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer())
	{
		if (const ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			if (Dialogue->IsDialogueActive() || Dialogue->IsWaitingForExternalInput())
			{
				return false;
			}
		}
	}

	if (const UGameInstance* GameInstance = PlayerController->GetGameInstance())
	{
		if (const ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			if (Loading->IsLoading())
			{
				return false;
			}
		}

		// 수첩 압수 구간 (설정으로 막을 수 있게)
		const ULCOMapScreenWidget* Settings = WidgetClass ? WidgetClass->GetDefaultObject<ULCOMapScreenWidget>() : GetDefault<ULCOMapScreenWidget>();
		if (Settings && !Settings->bOpenWhileNotebookConfiscated)
		{
			if (const ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>())
			{
				if (Story->HasStateFlag(LCOStoryIDs::NotebookConfiscatedFlag))
				{
					return false;
				}
			}
		}
	}

	return true;
}

void ULCOMapScreenWidget::OpenMap()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || IsInViewport())
	{
		return;
	}

	if (!LoadedMapData)
	{
		LoadedMapData = MapData.LoadSynchronous();
		if (!LoadedMapData)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOMapScreen] MapData를 불러오지 못함: %s"), *MapData.ToString());
		}
	}

	// 열 때마다 현재 언어 / 현재 위치 / 열린 구역으로 다시 구성
	RefreshTexts();
	RebuildAreaTabs();
	AddToViewport(ViewportZOrder);

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (ULCOInteractionPromptSubsystem* InteractionPrompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			InteractionPrompt->NotifyBlockingWidgetVisibilityChanged(this, true);
		}
	}

	UGameplayStatics::SetGamePaused(this, true);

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
	UE_LOG(LogTemp, Log, TEXT("[LCOMapScreen] Open (area %d, floor %d)"), SelectedAreaIndex, SelectedFloorIndex);
}

void ULCOMapScreenWidget::CloseMap()
{
	if (!IsInViewport())
	{
		return;
	}

	RemoveFromParent();
	RestoreInputAfterClose();
	UE_LOG(LogTemp, Log, TEXT("[LCOMapScreen] Close"));
}

void ULCOMapScreenWidget::RestoreInputAfterClose()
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
}

// ======================================================================
// 위젯 수명 / 입력
// ======================================================================

void ULCOMapScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
}

void ULCOMapScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOMapScreenWidget::NativeDestruct()
{
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}

	Super::NativeDestruct();
}

FReply ULCOMapScreenWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const bool bRepeat = InKeyEvent.IsRepeat();

	// M / 패드 십자키 위 / ESC / 취소 키 / 패드 일시정지 키: 지도만 닫음 (ESC가 일시정지 메뉴로 넘어가지 않음)
	if (Key == EKeys::M || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key)
		|| Key == ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("PadPause")))
	{
		if (!bRepeat)
		{
			CloseMap();
		}
		return FReply::Handled();
	}

	// 층 이동: 층 탭이 위층부터 놓여 있어 ← / ↑ = 위층, → / ↓ = 아래층
	// 패드 십자키는 좌우만 층 이동 (위 = 지도 닫기, 아래 = 쓰지 않음)
	if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Up || Key == EKeys::W
		|| Key == EKeys::Gamepad_DPad_Left
		|| Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftStick_Up)
	{
		StepFloor(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Down || Key == EKeys::S
		|| Key == EKeys::Gamepad_DPad_Right
		|| Key == EKeys::Gamepad_LeftStick_Right || Key == EKeys::Gamepad_LeftStick_Down)
	{
		StepFloor(1);
		return FReply::Handled();
	}

	// 구역 이동: Tab / Shift+Tab / 패드 LB RB
	if (Key == EKeys::Tab)
	{
		if (!bRepeat)
		{
			StepArea(InKeyEvent.IsShiftDown() ? -1 : 1);
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder)
	{
		if (!bRepeat)
		{
			StepArea(Key == EKeys::Gamepad_LeftShoulder ? -1 : 1);
		}
		return FReply::Handled();
	}

	// 나머지 키는 지도가 먹어서 뒤의 게임으로 넘어가지 않게
	return FReply::Handled();
}

FReply ULCOMapScreenWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsInViewport() && (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, InMouseEvent.GetEffectingButton())))
	{
		CloseMap();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULCOMapScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 빈 곳 클릭은 먹고, 키보드 포커스는 지도 화면에 유지
	SetKeyboardFocus();
	return FReply::Handled();
}

void ULCOMapScreenWidget::HandleCloseClicked()
{
	CloseMap();
}

void ULCOMapScreenWidget::HandleAreaClicked(int32 ItemIndex)
{
	SelectArea(ItemIndex);
	SetKeyboardFocus();
}

void ULCOMapScreenWidget::HandleFloorClicked(int32 ItemIndex)
{
	SelectFloor(ItemIndex);
	SetKeyboardFocus();
}

void ULCOMapScreenWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshTexts();
	if (IsInViewport())
	{
		const int32 Area = SelectedAreaIndex;
		const int32 Floor = SelectedFloorIndex;
		RebuildAreaTabs();
		SelectArea(Area, Floor);
	}
}

// ======================================================================
// 위젯 구성
// ======================================================================

UTextBlock* ULCOMapScreenWidget::MakeText(const FSlateFontInfo& Font, const FLinearColor& Color)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Text;
}

UImage* ULCOMapScreenWidget::AddImage(UCanvasPanel* Canvas, UTexture2D* Texture, const FVector2D& Position, const FVector2D& Size, float Angle)
{
	UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (Texture)
	{
		Image->SetBrushFromTexture(Texture);
	}
	Image->SetVisibility(ESlateVisibility::HitTestInvisible);
	Image->SetRenderTransformAngle(Angle);
	if (UCanvasPanelSlot* ImageSlot = Canvas->AddChildToCanvas(Image))
	{
		ImageSlot->SetAutoSize(false);
		ImageSlot->SetPosition(Position);
		ImageSlot->SetSize(Size);
	}
	return Image;
}

UImage* ULCOMapScreenWidget::AddSolid(UCanvasPanel* Canvas, const FLinearColor& Color, const FVector2D& Position, const FVector2D& Size)
{
	UImage* Image = AddImage(Canvas, nullptr, Position, Size);
	Image->SetColorAndOpacity(Color);
	return Image;
}

void ULCOMapScreenWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas)
	{
		return;
	}

	UObject* PenFontObject = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumPen_Font.NanumPen_Font"));
	UObject* TitleFontObject = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"));
	PenFont = FSlateFontInfo(PenFontObject, 20);
	PlanTitleFont = FSlateFontInfo(TitleFontObject, 17);

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapRoot"));
	WidgetTree->RootWidget = RootCanvas;

	// 화면 전체를 어둡게 덮는 배경 (뒤 화면 클릭도 막음)
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MapBackdrop"));
	Backdrop->SetBrushColor(BackdropColor);
	if (UCanvasPanelSlot* BackdropSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		BackdropSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		BackdropSlot->SetOffsets(FMargin(0.f));
	}

	// 1920x1080 기준 화면을 비율 유지하며 화면에 맞춤
	UScaleBox* ScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("MapScale"));
	ScaleBox->SetStretch(EStretch::ScaleToFit);
	if (UCanvasPanelSlot* ScaleSlot = RootCanvas->AddChildToCanvas(ScaleBox))
	{
		ScaleSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScaleSlot->SetOffsets(FMargin(0.f));
	}
	USizeBox* ScreenSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MapScreenSize"));
	ScreenSizeBox->SetWidthOverride(LCOMapScreen::ScreenSize.X);
	ScreenSizeBox->SetHeightOverride(LCOMapScreen::ScreenSize.Y);
	ScaleBox->AddChild(ScreenSizeBox);
	ScreenCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapScreenCanvas"));
	ScreenSizeBox->AddChild(ScreenCanvas);

	BuildBlueprintSheet();
	BuildSidePanel();

	// X 버튼 (오른쪽 위)
	// 키보드 포커스를 받지 않는 버튼 (포커스는 지도 화면에 유지)
	CloseButton = WidgetTree->ConstructWidget<ULCONotebookTagButton>(ULCONotebookTagButton::StaticClass(), TEXT("MapCloseButton"));
	{
		FButtonStyle Style = CloseButton->GetStyle();
		const FSlateRoundedBoxBrush Normal(LCOMapScreen::Lin(LCOMapScreen::Paper), 6.f, LCOMapScreen::Lin(LCOMapScreen::KeyOutline), 1.f);
		const FSlateRoundedBoxBrush Hovered(LCOMapScreen::Lin(LCOMapScreen::KeyFill), 6.f, LCOMapScreen::Lin(LCOMapScreen::Dark), 1.5f);
		const FSlateRoundedBoxBrush Pressed(LCOMapScreen::Lin(LCOMapScreen::Paper) * 0.9f, 6.f, LCOMapScreen::Lin(LCOMapScreen::Dark), 1.5f);
		Style.SetNormal(Normal);
		Style.SetHovered(Hovered);
		Style.SetPressed(Pressed);
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		CloseButton->SetStyle(Style);
	}
	UTextBlock* CloseLabel = MakeText(FSlateFontInfo(PenFont.FontObject, 26), LCOMapScreen::Lin(LCOMapScreen::Dark));
	CloseLabel->SetText(FText::FromString(TEXT("X")));
	CloseLabel->SetJustification(ETextJustify::Center);
	CloseButton->AddChild(CloseLabel);
	if (UCanvasPanelSlot* CloseSlot = ScreenCanvas->AddChildToCanvas(CloseButton))
	{
		CloseSlot->SetAutoSize(false);
		CloseSlot->SetPosition(LCOMapScreen::CloseButtonPos);
		CloseSlot->SetSize(FVector2D(LCOMapScreen::CloseButtonSize));
	}
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
}

void ULCOMapScreenWidget::BuildBlueprintSheet()
{
	using namespace LCOMapScreen;

	// 크기는 지도 이미지에 맞춰 ShowMapImage에서 다시 잡음
	SheetShadow = AddImage(ScreenCanvas, nullptr, SheetPos + FVector2D(6.f, 8.f), FVector2D(100.f));
	SheetShadow->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f), 4.f));

	SheetCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapSheet"));
	if (UCanvasPanelSlot* SheetSlot = ScreenCanvas->AddChildToCanvas(SheetCanvas))
	{
		SheetSlot->SetAutoSize(false);
		SheetSlot->SetPosition(SheetPos);
		SheetSlot->SetSize(FVector2D(100.f));
	}

	UTexture2D* SheetTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_Blueprint.T_NB_Blueprint"));
	SheetImage = AddImage(SheetCanvas, SheetTexture, FVector2D::ZeroVector, FVector2D(100.f));
	if (!SheetTexture)
	{
		SheetImage->SetColorAndOpacity(Lin(BlueprintPaper));
	}

	SheetGrid = AddImage(SheetCanvas, LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_BlueprintGrid.T_NB_BlueprintGrid")), FVector2D::ZeroVector, FVector2D(100.f));

	MapImage = AddImage(SheetCanvas, nullptr, FVector2D(SheetPadLeft, SheetPadTop), FVector2D(100.f));

	LabelCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapLabels"));
	LabelCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* LabelSlot = SheetCanvas->AddChildToCanvas(LabelCanvas))
	{
		LabelSlot->SetAutoSize(false);
		LabelSlot->SetPosition(FVector2D(SheetPadLeft, SheetPadTop));
		LabelSlot->SetSize(FVector2D(100.f));
	}

	PlanTitleText = MakeText(PlanTitleFont, Lin(Ink));
	if (UCanvasPanelSlot* TitleSlot = SheetCanvas->AddChildToCanvas(PlanTitleText))
	{
		TitleSlot->SetAutoSize(true);
		TitleSlot->SetPosition(FVector2D(118.f, 16.f));
	}

	// 도장 / 테이프 (종이 밖으로 걸치게 화면 캔버스에, 위치는 ShowMapImage에서)
	UTexture2D* TapeTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_Tape.T_NB_Tape"));
	Stamp = AddImage(ScreenCanvas, LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_Stamp_Copy1993.T_NB_Stamp_Copy1993")), FVector2D::ZeroVector, FVector2D(150.f, 31.f), 8.f);
	TapeLeft = AddImage(ScreenCanvas, TapeTexture, FVector2D::ZeroVector, FVector2D(130.f, 38.f), -32.f);
	TapeRight = AddImage(ScreenCanvas, TapeTexture, FVector2D::ZeroVector, FVector2D(130.f, 38.f), 30.f);
}

void ULCOMapScreenWidget::BuildSidePanel()
{
	using namespace LCOMapScreen;

	// 종이 카드 + 그림자
	UImage* CardShadow = AddImage(ScreenCanvas, nullptr, CardPos + FVector2D(5.f, 7.f), CardSize);
	CardShadow->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.4f), 6.f));
	UImage* Card = AddImage(ScreenCanvas, nullptr, CardPos, CardSize);
	Card->SetBrush(FSlateRoundedBoxBrush(Lin(Paper), 6.f));

	// 줄 노트 선 + 빨간 여백 선
	for (float Y = 206.f; Y < CardPos.Y + CardSize.Y - 10.f; Y += 38.f)
	{
		AddSolid(ScreenCanvas, Lin(RuleColor), FVector2D(CardPos.X + 14.f, Y), FVector2D(CardSize.X - 28.f, 1.f));
	}
	AddSolid(ScreenCanvas, Lin(MarginColor), FVector2D(CardPos.X + CardMarginLineX, CardPos.Y + 4.f), FVector2D(1.f, CardSize.Y - 8.f));

	const float X = CardPos.X + CardContentX;
	const float ContentWidth = CardPos.X + CardSize.X - 24.f - X;
	auto AddText = [this, X](UTextBlock* Text, float Y, float Indent = 0.f, float WrapWidth = 0.f)
	{
		if (UCanvasPanelSlot* TextSlot = ScreenCanvas->AddChildToCanvas(Text))
		{
			TextSlot->SetAutoSize(true);
			TextSlot->SetPosition(FVector2D(X + Indent, Y));
		}
		if (WrapWidth > 0.f)
		{
			Text->SetAutoWrapText(true);
			Text->SetWrapTextAt(WrapWidth);
		}
	};
	auto PenAt = [this](float Size)
	{
		FSlateFontInfo Font = PenFont;
		Font.Size = Size;
		return Font;
	};

	TitleText = MakeText(PenAt(34.f), Lin(Dark));
	AddText(TitleText, 118.f);

	// 구역 / 층 탭 (손글씨 층 버튼을 가로로)
	AreaHeaderText = MakeText(PenAt(15.f), Lin(HeaderColor));
	AddText(AreaHeaderText, 222.f);
	AreaTabBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapAreaTabs"));
	if (UCanvasPanelSlot* AreaSlot = ScreenCanvas->AddChildToCanvas(AreaTabBox))
	{
		AreaSlot->SetAutoSize(true);
		AreaSlot->SetPosition(FVector2D(X - 8.f, 248.f));
	}

	FloorHeaderText = MakeText(PenAt(15.f), Lin(HeaderColor));
	AddText(FloorHeaderText, 314.f);
	FloorTabBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapFloorTabs"));
	if (UCanvasPanelSlot* FloorSlot = ScreenCanvas->AddChildToCanvas(FloorTabBox))
	{
		FloorSlot->SetAutoSize(true);
		FloorSlot->SetPosition(FVector2D(X - 8.f, 340.f));
	}

	// 현재 위치
	UTexture2D* MarkerTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_MapMarker.T_NB_MapMarker"));
	AddImage(ScreenCanvas, MarkerTexture, FVector2D(X, 438.f), FVector2D(22.f));
	LocationText = MakeText(PenAt(18.f), Lin(LocationColor));
	AddText(LocationText, 432.f, 30.f, ContentWidth - 30.f);

	// 범례
	LegendTitleText = MakeText(PenAt(18.f), Lin(Dark));
	AddText(LegendTitleText, 548.f);

	LegendSourceTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Maps/T_Map_HotelNew_1F.T_Map_HotelNew_1F"));
	auto AddLegendIcon = [this](const FVector2D& Position, const FBox2f& PixelRegion)
	{
		UImage* Icon = AddImage(ScreenCanvas, nullptr, Position, FVector2D(22.f));
		if (LegendSourceTexture)
		{
			FSlateBrush Brush;
			Brush.SetResourceObject(LegendSourceTexture);
			Brush.SetImageSize(FVector2D(22.f));
			Brush.SetUVRegion(FBox2f(PixelRegion.Min / LegendTextureSize, PixelRegion.Max / LegendTextureSize));
			Icon->SetBrush(Brush);
		}
	};

	LegendTexts.Reset();
	float LegendY = 594.f;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D IconPos(X + 2.f, LegendY + 6.f);
		switch (i)
		{
		case 0: AddImage(ScreenCanvas, MarkerTexture, IconPos, FVector2D(22.f)); break;
		case 1: AddLegendIcon(IconPos, LegendStairs); break;
		case 2: AddLegendIcon(IconPos, LegendElevator); break;
		default: AddLegendIcon(IconPos, LegendGarden); break;
		}
		UTextBlock* LegendText = MakeText(PenAt(17.f), Lin(LegendTextColor));
		AddText(LegendText, LegendY + 2.f, 38.f, ContentWidth - 38.f);
		LegendTexts.Add(LegendText);
		LegendY += 40.f;
	}

	// 키 안내: [M] [ESC] 닫기
	UHorizontalBox* KeyRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapKeyHints"));
	KeyRow->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* KeySlot = ScreenCanvas->AddChildToCanvas(KeyRow))
	{
		KeySlot->SetAutoSize(true);
		KeySlot->SetPosition(FVector2D(X, 940.f));
	}
	static const TCHAR* KeyNames[] = { TEXT("M"), TEXT("ESC") };
	for (const TCHAR* KeyName : KeyNames)
	{
		UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Cap->SetBrush(FSlateRoundedBoxBrush(Lin(KeyFill), 4.f, Lin(KeyOutline), 1.f));
		Cap->SetPadding(FMargin(8.f, 1.f, 8.f, 1.f));
		Cap->SetHorizontalAlignment(HAlign_Center);
		UTextBlock* CapText = MakeText(PenAt(15.f), Lin(Dark));
		CapText->SetText(FText::FromString(KeyName));
		Cap->SetContent(CapText);
		USizeBox* CapSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CapSize->SetMinDesiredWidth(30.f);
		CapSize->SetHeightOverride(30.f);
		CapSize->AddChild(Cap);
		if (UHorizontalBoxSlot* CapSlot = KeyRow->AddChildToHorizontalBox(CapSize))
		{
			CapSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
			CapSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
	CloseHintText = MakeText(PenAt(16.f), Lin(KeyOutline));
	if (UHorizontalBoxSlot* HintSlot = KeyRow->AddChildToHorizontalBox(CloseHintText))
	{
		HintSlot->SetPadding(FMargin(4.f, 0.f, 0.f, 0.f));
		HintSlot->SetVerticalAlignment(VAlign_Center);
	}
}

// ======================================================================
// 구역 / 층
// ======================================================================

bool ULCOMapScreenWidget::IsAreaUnlocked(int32 AreaIndex) const
{
	if (!LoadedMapData || !LoadedMapData->Areas.IsValidIndex(AreaIndex))
	{
		return false;
	}

	const FLCONotebookMapArea& Area = LoadedMapData->Areas[AreaIndex];
	if (Area.UnlockChapterID.IsNone())
	{
		return true;
	}

	// 이미 그 구역 맵에 와 있으면 표시 (에디터에서 별관 맵을 바로 플레이할 때 등)
	if (Area.Levels.Num() > 0 && Area.IsUsedInLevel(LCOMapScreen::GetCurrentLevelPackageName(GetWorld())))
	{
		return true;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return Story && LCOMapScreen::GetChapterOrder(Story->GetCurrentChapterID()) >= LCOMapScreen::GetChapterOrder(Area.UnlockChapterID);
}

const FLCONotebookMapArea* ULCOMapScreenWidget::GetSelectedArea() const
{
	return (LoadedMapData && LoadedMapData->Areas.IsValidIndex(SelectedAreaIndex)) ? &LoadedMapData->Areas[SelectedAreaIndex] : nullptr;
}

const FLCONotebookMapFloor* ULCOMapScreenWidget::GetSelectedFloor() const
{
	const FLCONotebookMapArea* Area = GetSelectedArea();
	return (Area && Area->Floors.IsValidIndex(SelectedFloorIndex)) ? &Area->Floors[SelectedFloorIndex] : nullptr;
}

int32 ULCOMapScreenWidget::FindDefaultFloor(const FLCONotebookMapArea& Area)
{
	// 처음 여는 구역은 1F부터 (없으면 맨 위 층)
	for (int32 i = 0; i < Area.Floors.Num(); ++i)
	{
		if (Area.Floors[i].FloorName.ToString().Equals(TEXT("1F"), ESearchCase::IgnoreCase))
		{
			return i;
		}
	}
	return 0;
}

void ULCOMapScreenWidget::RebuildAreaTabs()
{
	if (!AreaTabBox)
	{
		return;
	}

	AreaTabBox->ClearChildren();
	AreaItems.Reset();

	int32 FirstUnlockedAreaIndex = INDEX_NONE;
	const TSubclassOf<ULCONotebookListItemWidget> ItemClass = TabItemWidgetClass.LoadSynchronous();
	if (LoadedMapData)
	{
		for (int32 i = 0; i < LoadedMapData->Areas.Num(); ++i)
		{
			// 숨긴 구역(2막 전 별관 등)도 빈 칸으로 넣어 AreaItems 인덱스 = 구역 인덱스 유지
			if (!IsAreaUnlocked(i))
			{
				AreaItems.Add(nullptr);
				continue;
			}
			if (FirstUnlockedAreaIndex == INDEX_NONE)
			{
				FirstUnlockedAreaIndex = i;
			}

			ULCONotebookListItemWidget* Item = ItemClass ? CreateWidget<ULCONotebookListItemWidget>(GetOwningPlayer(), ItemClass) : nullptr;
			AreaItems.Add(Item);
			if (!Item)
			{
				continue;
			}
			Item->SetItemData(i, GetAreaDisplayName(LoadedMapData->Areas[i].AreaName), false);
			Item->OnItemClicked.AddUniqueDynamic(this, &ThisClass::HandleAreaClicked);
			if (UHorizontalBoxSlot* ItemSlot = AreaTabBox->AddChildToHorizontalBox(Item))
			{
				ItemSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
				ItemSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
	}

	if (FirstUnlockedAreaIndex == INDEX_NONE)
	{
		SelectedAreaIndex = INDEX_NONE;
		SelectedFloorIndex = INDEX_NONE;
		RebuildFloorTabs();
		ShowMapImage(nullptr);
		UpdatePlanTitle();
		UpdateLocationText();
		return;
	}

	// 플레이어가 있는 구역/층을 먼저 보여주고, 위치를 모르면 마지막으로 보던 구역 유지
	RefreshPlayerLocation();
	if (IsAreaUnlocked(PlayerAreaIndex))
	{
		SelectArea(PlayerAreaIndex, PlayerFloorIndex);
	}
	else
	{
		SelectArea(IsAreaUnlocked(SelectedAreaIndex) ? SelectedAreaIndex : FirstUnlockedAreaIndex);
	}
	UpdateLocationText();
}

void ULCOMapScreenWidget::RebuildFloorTabs()
{
	if (!FloorTabBox)
	{
		return;
	}

	FloorTabBox->ClearChildren();
	FloorItems.Reset();

	const FLCONotebookMapArea* Area = GetSelectedArea();
	const bool bHasFloors = Area && Area->Floors.Num() > 0;
	FloorTabBox->SetVisibility(bHasFloors ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (FloorHeaderText)
	{
		FloorHeaderText->SetVisibility(bHasFloors ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	const TSubclassOf<ULCONotebookListItemWidget> ItemClass = TabItemWidgetClass.LoadSynchronous();
	if (!bHasFloors || !ItemClass)
	{
		return;
	}

	// DA에 입력한 순서 그대로 (위층부터)
	for (int32 i = 0; i < Area->Floors.Num(); ++i)
	{
		ULCONotebookListItemWidget* Item = CreateWidget<ULCONotebookListItemWidget>(GetOwningPlayer(), ItemClass);
		FloorItems.Add(Item);
		if (!Item)
		{
			continue;
		}
		Item->SetItemData(i, Area->Floors[i].FloorName, false);
		Item->OnItemClicked.AddUniqueDynamic(this, &ThisClass::HandleFloorClicked);
		if (UHorizontalBoxSlot* ItemSlot = FloorTabBox->AddChildToHorizontalBox(Item))
		{
			ItemSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
			ItemSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
}

void ULCOMapScreenWidget::SelectArea(int32 AreaIndex, int32 PreferredFloorIndex)
{
	if (!IsAreaUnlocked(AreaIndex))
	{
		return;
	}

	const bool bAreaChanged = (AreaIndex != SelectedAreaIndex);
	SelectedAreaIndex = AreaIndex;
	for (int32 i = 0; i < AreaItems.Num(); ++i)
	{
		if (AreaItems[i])
		{
			AreaItems[i]->SetSelected(i == SelectedAreaIndex);
		}
	}

	const FLCONotebookMapArea& Area = LoadedMapData->Areas[AreaIndex];
	RebuildFloorTabs();

	// 층이 없는 구역 (외부 등) → 구역 이미지 한 장
	if (Area.Floors.Num() == 0)
	{
		SelectedFloorIndex = INDEX_NONE;
		ShowMapImage(Area.MapImage);
		UpdatePlanTitle();
		RebuildRoomLabels();
		UpdatePlayerMarker();
		return;
	}

	// 보여줄 층: 지정 층 → 플레이어 층 → 같은 구역에서 보던 층 → 1F → 첫 번째 층
	int32 FloorIndex = PreferredFloorIndex;
	if (!Area.Floors.IsValidIndex(FloorIndex))
	{
		if (PlayerAreaIndex == AreaIndex && Area.Floors.IsValidIndex(PlayerFloorIndex))
		{
			FloorIndex = PlayerFloorIndex;
		}
		else if (!bAreaChanged && Area.Floors.IsValidIndex(SelectedFloorIndex))
		{
			FloorIndex = SelectedFloorIndex;
		}
		else
		{
			FloorIndex = FindDefaultFloor(Area);
		}
	}
	SelectFloor(FloorIndex);
}

void ULCOMapScreenWidget::SelectFloor(int32 FloorIndex)
{
	const FLCONotebookMapArea* Area = GetSelectedArea();
	if (!Area || !Area->Floors.IsValidIndex(FloorIndex))
	{
		return;
	}

	SelectedFloorIndex = FloorIndex;
	for (int32 i = 0; i < FloorItems.Num(); ++i)
	{
		if (FloorItems[i])
		{
			FloorItems[i]->SetSelected(i == SelectedFloorIndex);
		}
	}

	const FLCONotebookMapFloor& Floor = Area->Floors[FloorIndex];
	// 층 이미지가 비어 있으면 구역 이미지로 대체
	ShowMapImage(Floor.MapImage ? Floor.MapImage.Get() : Area->MapImage.Get());
	UpdatePlanTitle();
	RebuildRoomLabels();
	UpdatePlayerMarker();
}

void ULCOMapScreenWidget::StepFloor(int32 Direction)
{
	const FLCONotebookMapArea* Area = GetSelectedArea();
	if (!Area || Area->Floors.Num() <= 1)
	{
		return;
	}
	const int32 NextIndex = FMath::Clamp(SelectedFloorIndex + Direction, 0, Area->Floors.Num() - 1);
	if (NextIndex != SelectedFloorIndex)
	{
		SelectFloor(NextIndex);
	}
}

void ULCOMapScreenWidget::StepArea(int32 Direction)
{
	if (!LoadedMapData || LoadedMapData->Areas.Num() <= 1)
	{
		return;
	}

	// 열린 구역 사이에서만, 끝에서 멈춤
	for (int32 Index = SelectedAreaIndex + Direction; LoadedMapData->Areas.IsValidIndex(Index); Index += Direction)
	{
		if (IsAreaUnlocked(Index))
		{
			SelectArea(Index);
			return;
		}
	}
}

// ======================================================================
// 지도 / 방 이름 / 마커
// ======================================================================

void ULCOMapScreenWidget::ShowMapImage(UTexture2D* Texture)
{
	using namespace LCOMapScreen;

	// 이미지 비율을 유지하며 (MaxMapWidth x MapHeight) 안에 맞춤
	FVector2D DrawSize(MaxMapWidth, MapHeight);
	if (Texture && Texture->GetSizeX() > 0 && Texture->GetSizeY() > 0)
	{
		const FVector2D TextureSize(Texture->GetSizeX(), Texture->GetSizeY());
		const float Scale = FMath::Min(MaxMapWidth / TextureSize.X, MapHeight / TextureSize.Y);
		DrawSize = TextureSize * Scale;
	}
	MapDrawSize = DrawSize;

	if (MapImage)
	{
		if (Texture)
		{
			MapImage->SetBrushFromTexture(Texture);
			MapImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			MapImage->SetVisibility(ESlateVisibility::Hidden);
		}
		if (UCanvasPanelSlot* MapSlot = Cast<UCanvasPanelSlot>(MapImage->Slot))
		{
			MapSlot->SetSize(DrawSize);
		}
	}
	if (LabelCanvas)
	{
		if (UCanvasPanelSlot* LabelSlot = Cast<UCanvasPanelSlot>(LabelCanvas->Slot))
		{
			LabelSlot->SetSize(DrawSize);
		}
	}

	// 종이 크기 = 지도 + 여백
	const FVector2D SheetSize(DrawSize.X + SheetPadLeft + SheetPadRight, DrawSize.Y + SheetPadTop + SheetPadBottom);
	if (SheetCanvas)
	{
		if (UCanvasPanelSlot* SheetSlot = Cast<UCanvasPanelSlot>(SheetCanvas->Slot))
		{
			SheetSlot->SetSize(SheetSize);
		}
	}
	if (SheetShadow)
	{
		if (UCanvasPanelSlot* ShadowSlot = Cast<UCanvasPanelSlot>(SheetShadow->Slot))
		{
			ShadowSlot->SetSize(SheetSize);
		}
	}
	if (SheetImage)
	{
		if (UCanvasPanelSlot* ImageSlot = Cast<UCanvasPanelSlot>(SheetImage->Slot))
		{
			ImageSlot->SetSize(SheetSize);
		}
	}
	if (SheetGrid)
	{
		// 모눈 칸 크기는 지도 축척에 맞춤 (텍스처 px 기준 고정)
		const float TextureHeight = (Texture && Texture->GetSizeY() > 0) ? static_cast<float>(Texture->GetSizeY()) : 1621.f;
		const float Tile = GridTileInTexturePixels * DrawSize.Y / TextureHeight;
		FSlateBrush GridBrush = SheetGrid->GetBrush();
		GridBrush.Tiling = ESlateBrushTileType::Both;
		GridBrush.SetImageSize(FVector2D(Tile));
		SheetGrid->SetBrush(GridBrush);
		if (UCanvasPanelSlot* GridSlot = Cast<UCanvasPanelSlot>(SheetGrid->Slot))
		{
			GridSlot->SetSize(SheetSize);
		}
	}

	// 테이프 (양쪽 위 모서리) / 도장 (오른쪽 아래)
	auto Place = [](UImage* Image, const FVector2D& Center)
	{
		if (UCanvasPanelSlot* ImageSlot = Image ? Cast<UCanvasPanelSlot>(Image->Slot) : nullptr)
		{
			ImageSlot->SetPosition(Center - ImageSlot->GetSize() * 0.5f);
		}
	};
	Place(TapeLeft, SheetPos + FVector2D(22.f, 12.f));
	Place(TapeRight, SheetPos + FVector2D(SheetSize.X - 22.f, 10.f));
	Place(Stamp, SheetPos + SheetSize - FVector2D(115.f, 40.f));
}

FVector2D ULCOMapScreenWidget::WorldToMapPixel(const FLCONotebookMapFloor& Floor, const FVector2D& World) const
{
	// FLCONotebookMapFloor::WorldToUV와 같은 계산, 지도 밖(지시선을 붙인 이름 등)도 그대로 쓰도록 0~1로 자르지 않음
	const FVector Size = Floor.WorldMax - Floor.WorldMin;
	const float RatioX = Size.X > KINDA_SMALL_NUMBER ? (World.X - Floor.WorldMin.X) / Size.X : 0.f;
	const float RatioY = Size.Y > KINDA_SMALL_NUMBER ? (World.Y - Floor.WorldMin.Y) / Size.Y : 0.f;
	float U = Floor.bSwapAxes ? RatioX : RatioY;
	float V = Floor.bSwapAxes ? RatioY : 1.f - RatioX;
	if (Floor.bFlipU) { U = 1.f - U; }
	if (Floor.bFlipV) { V = 1.f - V; }
	return FVector2D(U, V) * MapDrawSize;
}

void ULCOMapScreenWidget::RebuildRoomLabels()
{
	if (!LabelCanvas)
	{
		return;
	}

	// 마커는 남기고 방 이름 / 지시선만 다시 만듦
	LabelCanvas->ClearChildren();
	PlayerMarker = nullptr;

	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	if (Floor && Floor->HasWorldBounds())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		const FName Language = Localization ? Localization->GetLanguage() : NAME_None;
		for (const FLCOMapRoomLabel& Label : Floor->RoomLabels)
		{
			AddRoomLabel(*Floor, Label, Language);
		}
	}

	PlayerMarker = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MapPlayerMarker"));
	PlayerMarker->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_MapMarker.T_NB_MapMarker")));
	PlayerMarker->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* MarkerSlot = LabelCanvas->AddChildToCanvas(PlayerMarker))
	{
		MarkerSlot->SetAutoSize(false);
		MarkerSlot->SetSize(FVector2D(LCOMapScreen::MarkerSize));
		MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		MarkerSlot->SetZOrder(10);
	}
}

void ULCOMapScreenWidget::AddRoomLabel(const FLCONotebookMapFloor& Floor, const FLCOMapRoomLabel& Label, FName Language)
{
	if (Label.TextKey.IsNone())
	{
		return;
	}

	// 기본값 + 지금 언어의 덮어쓰기
	FVector2D WorldPosition = Label.WorldPosition;
	float FontSize = Label.FontSize > 0.f ? Label.FontSize : DefaultRoomFontSize;
	int32 WrapAfterWord = Label.WrapAfterWord;
	bool bLeader = Label.bLeader;
	FVector2D LeaderEnd = Label.LeaderEnd;
	for (const FLCOMapRoomLabelOverride& Override : Label.LanguageOverrides)
	{
		if (Override.Language != Language)
		{
			continue;
		}
		if (Override.bOverridePosition) { WorldPosition = Override.WorldPosition; }
		if (Override.bOverrideFontSize) { FontSize = Override.FontSize; }
		if (Override.bOverrideWrapAfterWord) { WrapAfterWord = Override.WrapAfterWord; }
		if (Override.bOverrideLeader)
		{
			bLeader = Override.bLeader;
			LeaderEnd = Override.LeaderEnd;
		}
	}
	FontSize = FMath::Max(FontSize, MinRoomFontSize);

	// 문구 + 줄바꿈 (WrapAfterWord 번째 단어 뒤에서 한 번)
	FText Text = GetUITextOrDefault(Label.TextKey, FText::FromName(Label.TextKey));
	if (WrapAfterWord > 0)
	{
		TArray<FString> Words;
		Text.ToString().ParseIntoArray(Words, TEXT(" "));
		if (Words.Num() > WrapAfterWord)
		{
			const FString First = FString::Join(TArrayView<const FString>(Words.GetData(), WrapAfterWord), TEXT(" "));
			const FString Rest = FString::Join(TArrayView<const FString>(Words.GetData() + WrapAfterWord, Words.Num() - WrapAfterWord), TEXT(" "));
			Text = FText::FromString(First + TEXT("\n") + Rest);
		}
	}

	const FVector2D Center = WorldToMapPixel(Floor, WorldPosition);

	// 지시선 (이름 가운데 → 끝점, 이름 바탕 아래에 그려짐) + 끝점 빨간 점
	if (bLeader)
	{
		const FVector2D End = WorldToMapPixel(Floor, LeaderEnd);
		const FVector2D Delta = End - Center;
		const float Length = Delta.Size();
		if (Length > 1.f)
		{
			UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Line->SetColorAndOpacity(LeaderColor);
			Line->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)));
			if (UCanvasPanelSlot* LineSlot = LabelCanvas->AddChildToCanvas(Line))
			{
				LineSlot->SetAutoSize(false);
				LineSlot->SetSize(FVector2D(Length, 1.8f));
				LineSlot->SetAlignment(FVector2D(0.5f, 0.5f));
				LineSlot->SetPosition((Center + End) * 0.5f);
				LineSlot->SetZOrder(0);
			}
		}
		UImage* Dot = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Dot->SetBrush(FSlateRoundedBoxBrush(FLinearColor(LeaderColor.R, LeaderColor.G, LeaderColor.B, 1.f), 3.5f));
		if (UCanvasPanelSlot* DotSlot = LabelCanvas->AddChildToCanvas(Dot))
		{
			DotSlot->SetAutoSize(false);
			DotSlot->SetSize(FVector2D(7.f));
			DotSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			DotSlot->SetPosition(End);
			DotSlot->SetZOrder(0);
		}
	}

	// 이름 (반투명 청사진색 바탕 위 나눔펜, 라틴 문자 언어는 Patrick Hand로 바뀜)
	UBorder* Chip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Chip->SetBrush(FSlateRoundedBoxBrush(RoomChipColor, 5.f));
	Chip->SetPadding(FMargin(5.f, 0.f, 5.f, 1.f));
	Chip->SetHorizontalAlignment(HAlign_Center);
	Chip->SetVerticalAlignment(VAlign_Center);

	FSlateFontInfo Font = PenFont;
	Font.Size = FontSize;
	UTextBlock* NameText = MakeText(Font, RoomTextColor);
	NameText->SetText(Text);
	NameText->SetJustification(ETextJustify::Center);
	// 나눔펜 줄 높이가 글자 크기의 1.15배라 두 줄 이름이 벌어지지 않게 조금 줄임
	NameText->SetLineHeightPercentage(0.88f);
	Chip->SetContent(NameText);

	if (UCanvasPanelSlot* ChipSlot = LabelCanvas->AddChildToCanvas(Chip))
	{
		ChipSlot->SetAutoSize(true);
		ChipSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ChipSlot->SetPosition(Center);
		ChipSlot->SetZOrder(1);
	}
}

bool ULCOMapScreenWidget::GetPlayerView(FVector& OutLocation, float& OutYaw) const
{
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	OutLocation = Pawn->GetActorLocation();
	OutYaw = PC->GetControlRotation().Yaw;
	return true;
}

bool ULCOMapScreenWidget::RefreshPlayerLocation()
{
	int32 NewAreaIndex = INDEX_NONE;
	int32 NewFloorIndex = INDEX_NONE;

	FVector Location;
	float Yaw = 0.f;
	if (LoadedMapData && GetPlayerView(Location, Yaw))
	{
		// 맵마다 좌표가 따로라(본관·별관·야외 모두 원점 기준) 구역에 지정된 맵에서만 판정
		const FString LevelPackageName = LCOMapScreen::GetCurrentLevelPackageName(GetWorld());
		for (int32 AreaIndex = 0; AreaIndex < LoadedMapData->Areas.Num() && NewAreaIndex == INDEX_NONE; ++AreaIndex)
		{
			if (!LoadedMapData->Areas[AreaIndex].IsUsedInLevel(LevelPackageName) || !IsAreaUnlocked(AreaIndex))
			{
				continue;
			}
			const TArray<FLCONotebookMapFloor>& Floors = LoadedMapData->Areas[AreaIndex].Floors;
			for (int32 FloorIndex = 0; FloorIndex < Floors.Num(); ++FloorIndex)
			{
				if (Floors[FloorIndex].ContainsLocation(Location))
				{
					NewAreaIndex = AreaIndex;
					NewFloorIndex = FloorIndex;
					break;
				}
			}
		}
	}

	const bool bChanged = (NewAreaIndex != PlayerAreaIndex) || (NewFloorIndex != PlayerFloorIndex);
	PlayerAreaIndex = NewAreaIndex;
	PlayerFloorIndex = NewFloorIndex;
	return bChanged;
}

void ULCOMapScreenWidget::UpdatePlayerMarker()
{
	if (RefreshPlayerLocation())
	{
		UpdateLocationText();
	}
	if (!PlayerMarker)
	{
		return;
	}

	// 플레이어가 있는 층을 보고 있을 때만 마커 표시
	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	FVector Location;
	float Yaw = 0.f;
	const bool bShowMarker = Floor && SelectedAreaIndex == PlayerAreaIndex && SelectedFloorIndex == PlayerFloorIndex && GetPlayerView(Location, Yaw);
	PlayerMarker->SetVisibility(bShowMarker ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShowMarker)
	{
		return;
	}

	if (UCanvasPanelSlot* MarkerSlot = Cast<UCanvasPanelSlot>(PlayerMarker->Slot))
	{
		MarkerSlot->SetPosition(Floor->WorldToUV(Location) * MapDrawSize);
	}
	// 마커 이미지는 위쪽을 가리키는 화살표 기준
	PlayerMarker->SetRenderTransformAngle(Yaw + Floor->MarkerYawOffset);
}

// ======================================================================
// 문구
// ======================================================================

FText ULCOMapScreenWidget::GetUITextOrDefault(FName Key, const FText& Default) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (!Localization || Key.IsNone())
	{
		return Default;
	}
	// UI.csv에 키가 없으면 키 이름이 그대로 오므로 기본 문구로 대체
	const FText Text = Localization->GetUIText(Key);
	if (Text.IsEmpty() || Text.ToString() == Key.ToString())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOMapScreen] Missing UI text '%s' (language = %s)"), *Key.ToString(), *Localization->GetLanguage().ToString());
		return Default;
	}
	return Text;
}

FText ULCOMapScreenWidget::GetAreaDisplayName(const FText& AreaName) const
{
	if (AreaName.IsEmpty())
	{
		return AreaName;
	}
	return GetUITextOrDefault(FName(*(FString(TEXT("NOTEBOOK_MAP_AREA_")) + AreaName.ToString())), AreaName);
}

void ULCOMapScreenWidget::RefreshTexts()
{
	if (TitleText)
	{
		TitleText->SetText(GetUITextOrDefault(TEXT("MAP_SCREEN_TITLE"), FText::FromString(TEXT("지도"))));
	}
	if (AreaHeaderText)
	{
		AreaHeaderText->SetText(FText::Format(FText::FromString(TEXT("— {0}")), GetUITextOrDefault(TEXT("MAP_SCREEN_AREA"), FText::FromString(TEXT("구역")))));
	}
	if (FloorHeaderText)
	{
		FloorHeaderText->SetText(FText::Format(FText::FromString(TEXT("— {0}")), GetUITextOrDefault(TEXT("MAP_SCREEN_FLOOR"), FText::FromString(TEXT("층")))));
	}
	if (LegendTitleText)
	{
		LegendTitleText->SetText(GetUITextOrDefault(TEXT("MAP_SCREEN_LEGEND"), FText::FromString(TEXT("범례"))));
	}
	static const TCHAR* LegendKeys[] = { TEXT("MAP_SCREEN_LEGEND_HERE"), TEXT("MAP_SCREEN_LEGEND_STAIRS"), TEXT("MAP_SCREEN_LEGEND_ELEVATOR"), TEXT("MAP_SCREEN_LEGEND_GARDEN") };
	static const TCHAR* LegendDefaults[] = { TEXT("현재 위치"), TEXT("계단"), TEXT("엘리베이터"), TEXT("정원 (바깥)") };
	for (int32 i = 0; i < LegendTexts.Num() && i < static_cast<int32>(UE_ARRAY_COUNT(LegendKeys)); ++i)
	{
		if (LegendTexts[i])
		{
			LegendTexts[i]->SetText(GetUITextOrDefault(LegendKeys[i], FText::FromString(LegendDefaults[i])));
		}
	}
	if (CloseHintText)
	{
		CloseHintText->SetText(GetUITextOrDefault(TEXT("KEYHINT_CLOSE"), FText::FromString(TEXT("닫기"))));
	}
	UpdatePlanTitle();
	UpdateLocationText();
}

void ULCOMapScreenWidget::UpdatePlanTitle()
{
	if (!PlanTitleText)
	{
		return;
	}

	// 층이 없는 구역은 도면 제목 없음
	const FLCONotebookMapArea* Area = GetSelectedArea();
	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	if (!Area || !Floor)
	{
		PlanTitleText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 구역별 형식 (UI.csv "NOTEBOOK_MAP_PLAN_TITLE_<구역 이름>"), 없으면 기본 형식
	FText Format = PlanTitleDefaultFormat;
	if (!Area->AreaName.IsEmpty())
	{
		Format = GetUITextOrDefault(FName(*(FString(TEXT("NOTEBOOK_MAP_PLAN_TITLE_")) + Area->AreaName.ToString())), PlanTitleDefaultFormat);
	}
	PlanTitleText->SetText(FText::Format(Format, Floor->FloorName));
	PlanTitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOMapScreenWidget::UpdateLocationText()
{
	if (!LocationText)
	{
		return;
	}

	if (LoadedMapData && LoadedMapData->Areas.IsValidIndex(PlayerAreaIndex) && LoadedMapData->Areas[PlayerAreaIndex].Floors.IsValidIndex(PlayerFloorIndex))
	{
		const FLCONotebookMapArea& Area = LoadedMapData->Areas[PlayerAreaIndex];
		const FText Format = GetUITextOrDefault(TEXT("NOTEBOOK_MAP_CURRENT_LOCATION"), FText::FromString(TEXT("현재 위치: {0} {1}")));
		LocationText->SetText(FText::Format(Format, GetAreaDisplayName(Area.AreaName), Area.Floors[PlayerFloorIndex].FloorName));
	}
	else
	{
		LocationText->SetText(GetUITextOrDefault(TEXT("NOTEBOOK_MAP_LOCATION_UNKNOWN"), FText::FromString(TEXT("현재 위치: 확인 불가"))));
	}
}
