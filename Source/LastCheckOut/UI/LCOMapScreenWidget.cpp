#include "UI/LCOMapScreenWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Notebook/LCONotebookTypes.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOControlHints.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCONotebookListItemWidget.h"
#include "UObject/Package.h"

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

	const FVector2D DarkPlanCenter(881.f, 527.f);
	const FVector2D DarkPlanSize(1530.f, 960.f);
	const FVector2D FloorMaskSize(1920.f, 1080.f);
	const FVector2D FloorCropMin(425.f, 150.f);
	const FVector2D FloorCropSize(1070.f, 780.f);
	const FName MainFirstFloorTexture(TEXT("T_Map_HotelNew_1F"));
	const FName MainSecondFloorTexture(TEXT("T_Map_HotelNew_2F"));
	const FName MainBasementTexture(TEXT("T_Map_Hotel_FloorMask_B1"));
	const FBox2D KnownBasementBounds({806.f, 459.f}, {1114.f, 802.f});
	const FBox2D UnknownBasementRegion({806.f, 273.f}, {1114.f, 423.f});
	const FBox2D BasementBanquetRoom({872.f, 546.f}, {1048.f, 798.f});
	const FName BasementBanquetLabel(TEXT("PHOTO_SPOT_PHOTO_MAIN_BANQUET"));
	const FColor DarkUIForeground(225, 221, 212);
	const FColor DarkUIDim(144, 141, 135);

	bool IsBasement(const FLCONotebookMapFloor& Floor)
	{
		const FString Name = Floor.FloorName.ToString();
		return Name.StartsWith(TEXT("B")) && Name.RightChop(1).IsNumeric();
	}

	bool IsMainBasement(const FLCONotebookMapFloor* Floor)
	{
		return Floor && Floor->MapImage && Floor->MapImage->GetFName() == MainBasementTexture;
	}

	bool HasDarkFloorMap(const FLCONotebookMapFloor* Floor)
	{
		return Floor && Floor->MapImage && (!IsBasement(*Floor) || IsMainBasement(Floor));
	}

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

	void StyleFloorArrow(UButton* Button)
	{
		FButtonStyle Style = Button->GetStyle();
		Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent, 2.f, Lin(DarkUIDim, .36f), 1.f));
		Style.SetHovered(FSlateRoundedBoxBrush(Lin(FColor(53, 51, 47)), 2.f, Lin(DarkUIForeground, .8f), 1.f));
		Style.SetPressed(Style.Hovered);
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		Button->SetStyle(Style);
	}
}

ULCOMapRoomButton::ULCOMapRoomButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(false);
}

void ULCOMapRoomButton::SetRoom(ULCOMapScreenWidget* InMap, int32 InIndex)
{
	Map = InMap;
	Index = InIndex;
	OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
	OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleUnhovered);
}

void ULCOMapRoomButton::HandleHovered()
{
	if (ULCOMapScreenWidget* Widget = Map.Get())
	{
		Widget->HoveredRoomIndex = Index;
		Widget->SetFloorControlsFocused(false);
		Widget->RefreshRoomHighlight();
	}
}

void ULCOMapRoomButton::HandleUnhovered()
{
	if (ULCOMapScreenWidget* Widget = Map.Get(); Widget && Widget->HoveredRoomIndex == Index)
	{
		Widget->HoveredRoomIndex = INDEX_NONE;
		Widget->RefreshRoomHighlight();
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
	if (Key == EKeys::M || (!bDarkMap && Key == EKeys::Gamepad_DPad_Up) || Key == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key)
		|| Key == ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, TEXT("PadPause")))
	{
		if (!bRepeat)
		{
			CloseMap();
		}
		return FReply::Handled();
	}

	if (bDarkMap)
	{
		const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
		const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
		const bool bRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right;
		const bool bLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left;
		if (bUp || bDown)
		{
			HandleGamepadFloorDirection(bUp ? -1 : 1);
		}
		else if (bRight && RoomButtons.Num() > 0 && NavigatedRoomIndex == INDEX_NONE)
		{
			NavigateRoomIndex(1);
		}
		else if (bLeft && NavigatedRoomIndex != INDEX_NONE)
		{
			NavigatedRoomIndex = INDEX_NONE;
			HoveredRoomIndex = INDEX_NONE;
			RefreshRoomHighlight();
			SetFloorControlsFocused(true);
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

void ULCOMapScreenWidget::HandleFloorUp()
{
	StepFloor(-1);
}

void ULCOMapScreenWidget::HandleFloorDown()
{
	StepFloor(1);
}

bool ULCOMapScreenWidget::HandleGamepadFloorDirection(int32 Direction)
{
	if (bDarkMap && IsMapOpen())
	{
		if (NavigatedRoomIndex == INDEX_NONE)
		{
			StepFloor(Direction);
			SetFloorControlsFocused(true);
		}
		else
		{
			NavigateRoomIndex(Direction);
		}
		return true;
	}
	return false;
}

void ULCOMapScreenWidget::HandleLanguageChanged(FName NewLanguage)
{
	RefreshTexts();
	if (IsInViewport())
	{
		if (bDarkMap)
		{
			RefreshFloorArrows();
			RebuildRoomLabels();
			UpdatePlayerMarker();
			return;
		}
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

	if (!bUseLegacyMap)
	{
		MainFirstFloorMask = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Maps/T_Map_Hotel_FloorMask_1F_Rev2.T_Map_Hotel_FloorMask_1F_Rev2"));
		MainSecondFloorMask = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Maps/T_Map_Hotel_FloorMask_2F_Rev2.T_Map_Hotel_FloorMask_2F_Rev2"));
		if (!MainFirstFloorMask || !MainSecondFloorMask)
		{
			MainFirstFloorMask = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Maps/T_Map_Hotel_FloorMask_1F.T_Map_Hotel_FloorMask_1F"));
			MainSecondFloorMask = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Maps/T_Map_Hotel_FloorMask_2F.T_Map_Hotel_FloorMask_2F"));
		}
		bDarkMap = MainFirstFloorMask && MainSecondFloorMask;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapRoot"));
	WidgetTree->RootWidget = RootCanvas;

	// 화면 전체를 어둡게 덮는 배경 (뒤 화면 클릭도 막음)
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MapBackdrop"));
	Backdrop->SetBrushColor(bDarkMap ? FLinearColor(0.f, 0.f, 0.f, .83f) : BackdropColor);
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

	if (bDarkMap)
	{
		BuildDarkMap();
		return;
	}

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

void ULCOMapScreenWidget::BuildDarkMap()
{
	using namespace LCOMapScreen;

	auto Place = [this](UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		UCanvasPanelSlot* CanvasSlot = ScreenCanvas->AddChildToCanvas(Widget);
		CanvasSlot->SetPosition(Position);
		CanvasSlot->SetSize(Size);
	};
	const FVector2D PlanPosition = DarkPlanCenter - DarkPlanSize * .5f;
	LowerFloorImage = AddImage(ScreenCanvas, nullptr, PlanPosition, DarkPlanSize);
	MapImage = AddImage(ScreenCanvas, nullptr, PlanPosition, DarkPlanSize);
	LabelCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MapLabels"));
	LabelCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(LabelCanvas, PlanPosition, DarkPlanSize);

	BasementUnknownPanel = AddImage(ScreenCanvas, nullptr, PlanPosition, FVector2D::ZeroVector);
	BasementUnknownPanel->SetBrush(FSlateRoundedBoxBrush(Lin(FColor(43, 36, 27), .35f), 2.f,
		Lin(FColor(188, 170, 140), .5f), 1.f));
	BasementUnknownPanel->SetVisibility(ESlateVisibility::Collapsed);

	NoMapText = MakeText(FSlateFontInfo(PlanTitleFont.FontObject, 26), Lin(DarkUIForeground));
	NoMapText->SetJustification(ETextJustify::Center);
	Place(NoMapText, FVector2D(420.f, 515.f), FVector2D(1080.f, 52.f));

	auto MakeArrow = [this, &Place](const TCHAR* Glyph, float Y)
	{
		UButton* Button = WidgetTree->ConstructWidget<ULCONotebookTagButton>(ULCONotebookTagButton::StaticClass());
		StyleFloorArrow(Button);
		UTextBlock* Arrow = MakeText(FSlateFontInfo(PlanTitleFont.FontObject, 28), Lin(DarkUIForeground));
		Arrow->SetText(FText::AsCultureInvariant(Glyph));
		Arrow->SetJustification(ETextJustify::Center);
		Button->AddChild(Arrow);
		Place(Button, FVector2D(136.f, Y), FVector2D(54.f, 48.f));
		return Button;
	};
	FloorFocusFrame = AddImage(ScreenCanvas, nullptr, FVector2D(122.f, 413.f), FVector2D(82.f, 220.f));
	FloorFocusFrame->SetBrush(FSlateRoundedBoxBrush(Lin(FColor(225, 198, 146), .055f), 3.f,
		Lin(FColor(225, 198, 146), .78f), 1.5f));
	FloorFocusFrame->SetVisibility(ESlateVisibility::Collapsed);
	FloorUpButton = MakeArrow(TEXT("↑"), 426.f);
	FloorUpButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFloorUp);
	FloorDownButton = MakeArrow(TEXT("↓"), 572.f);
	FloorDownButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFloorDown);
	BrowsedFloorText = MakeText(PlanTitleFont, Lin(DarkUIForeground));
	BrowsedFloorText->SetJustification(ETextJustify::Center);
	Place(BrowsedFloorText, FVector2D(86.f, 511.f), FVector2D(154.f, 34.f));

	LocationText = MakeText(PlanTitleFont, Lin(DarkUIForeground));
	LocationText->SetJustification(ETextJustify::Right);
	Place(LocationText, FVector2D(1070.f, 63.f), FVector2D(778.f, 36.f));

	RoomIndexBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapRoomIndex"));
	UCanvasPanelSlot* IndexSlot = ScreenCanvas->AddChildToCanvas(RoomIndexBox);
	IndexSlot->SetPosition(FVector2D(1536.f, 534.f));
	IndexSlot->SetAlignment(FVector2D(0.f, .5f));
	IndexSlot->SetAutoSize(true);

	CloseButton = WidgetTree->ConstructWidget<ULCONotebookTagButton>(ULCONotebookTagButton::StaticClass(), TEXT("MapCloseButton"));
	FButtonStyle CloseStyle = CloseButton->GetStyle();
	const FSlateRoundedBoxBrush ClearBrush(FLinearColor::Transparent, 0.f);
	CloseStyle.SetNormal(ClearBrush).SetHovered(ClearBrush).SetPressed(ClearBrush);
	CloseStyle.SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
	CloseButton->SetStyle(CloseStyle);

	UHorizontalBox* CloseRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	auto AddKeycap = [this, CloseRow](TObjectPtr<UTextBlock>& KeyLabel)
	{
		UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Cap->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 1.f, Lin(DarkUIForeground, .50f), 1.f));
		Cap->SetPadding(FMargin(5.f, 1.f));
		KeyLabel = MakeText(FSlateFontInfo(PlanTitleFont.FontObject, 14), Lin(DarkUIForeground));
		Cap->SetContent(KeyLabel);
		UHorizontalBoxSlot* CapSlot = CloseRow->AddChildToHorizontalBox(Cap);
		CapSlot->SetPadding(FMargin(0.f, 0.f, 5.f, 0.f));
		CapSlot->SetVerticalAlignment(VAlign_Center);
		return Cap;
	};
	AddKeycap(ClosePrimaryKey);
	CloseSecondaryCap = AddKeycap(CloseSecondaryKey);
	CloseHintText = MakeText(FSlateFontInfo(PlanTitleFont.FontObject, 15), Lin(DarkUIDim));
	CloseRow->AddChildToHorizontalBox(CloseHintText)->SetVerticalAlignment(VAlign_Center);
	CloseButton->AddChild(CloseRow);
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	UCanvasPanelSlot* CloseSlot = ScreenCanvas->AddChildToCanvas(CloseButton);
	CloseSlot->SetPosition(FVector2D(60.f, 1015.f));
	CloseSlot->SetAutoSize(true);

	if (UMaterialInterface* Lines = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Maps/M_Map_PlanLines.M_Map_PlanLines")))
	{
		DarkPlanLineMaterial = UMaterialInstanceDynamic::Create(Lines, this);
	}
	UMaterialInterface* Outline = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Maps/M_Map_FloorOutlineLayered.M_Map_FloorOutlineLayered"));
	if (!Outline)
	{
		Outline = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Maps/M_Map_FloorOutlineSmooth.M_Map_FloorOutlineSmooth"));
	}
	if (!Outline)
	{
		Outline = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Maps/M_Map_FloorOutline.M_Map_FloorOutline"));
	}
	if (Outline)
	{
		DarkMainFloorMaterial = UMaterialInstanceDynamic::Create(Outline, this);
		DarkLowerFloorMaterial = UMaterialInstanceDynamic::Create(Outline, this);
		for (UMaterialInstanceDynamic* Material : { DarkMainFloorMaterial.Get(), DarkLowerFloorMaterial.Get() })
		{
			const FVector2D CropMin = FloorCropMin / FloorMaskSize;
			const FVector2D CropScale = FloorCropSize / FloorMaskSize;
			Material->SetVectorParameterValue(TEXT("CropMin"), FLinearColor(CropMin.X, CropMin.Y, 0.f));
			Material->SetVectorParameterValue(TEXT("CropScale"), FLinearColor(CropScale.X, CropScale.Y, 0.f));
		}
		DarkLowerFloorMaterial->SetScalarParameterValue(TEXT("Underlay"), 1.f);
		DarkLowerFloorMaterial->SetTextureParameterValue(TEXT("UpperPlan"), MainSecondFloorMask);
	}
	DarkPlayerPositionMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Maps/M_Map_PlayerPosition.M_Map_PlayerPosition"));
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
	if (bDarkMap)
	{
		OpenLocalMap();
		return;
	}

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
		if (UHorizontalBoxSlot* ItemSlot = CastChecked<UHorizontalBox>(FloorTabBox)->AddChildToHorizontalBox(Item))
		{
			ItemSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
			ItemSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
}

FText ULCOMapScreenWidget::GetFloorDisplayName(const FLCONotebookMapFloor& Floor) const
{
	const FString Name = Floor.FloorName.ToString();
	if (Name == TEXT("1F"))
	{
		return GetUITextOrDefault(TEXT("MAP_SCREEN_FIRST_FLOOR"), Floor.FloorName);
	}
	if (Name == TEXT("2F"))
	{
		return GetUITextOrDefault(TEXT("MAP_SCREEN_SECOND_FLOOR"), Floor.FloorName);
	}
	if (LCOMapScreen::IsMainBasement(&Floor))
	{
		return GetUITextOrDefault(TEXT("MAP_SCREEN_BASEMENT_FLOOR"), Floor.FloorName);
	}
	return Floor.FloorName;
}

void ULCOMapScreenWidget::OpenLocalMap()
{
	RefreshPlayerLocation();
	SelectedAreaIndex = PlayerAreaIndex;
	SelectedFloorIndex = PlayerFloorIndex;
	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	if (LCOMapScreen::HasDarkFloorMap(Floor))
	{
		SelectFloor(SelectedFloorIndex);
	}
	else
	{
		SelectedAreaIndex = INDEX_NONE;
		SelectedFloorIndex = INDEX_NONE;
		ShowMapImage(nullptr);
		RebuildRoomLabels();
		RefreshFloorArrows();
	}
	UpdateLocationText();
	SetFloorControlsFocused(LCOControlHints::UsesGamepad(this));
}

void ULCOMapScreenWidget::SetFloorControlsFocused(bool bFocused)
{
	if (FloorFocusFrame)
	{
		const bool bShow = bFocused && (FindAdjacentFloor(-1) != INDEX_NONE || FindAdjacentFloor(1) != INDEX_NONE);
		FloorFocusFrame->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		BrowsedFloorText->SetColorAndOpacity(FSlateColor(LCOMapScreen::Lin(
			bShow ? FColor(238, 211, 155) : LCOMapScreen::DarkUIForeground)));
	}
}

int32 ULCOMapScreenWidget::FindAdjacentFloor(int32 Direction) const
{
	const FLCONotebookMapArea* Area = GetSelectedArea();
	if (Direction == 0 || !Area || !Area->Floors.IsValidIndex(SelectedFloorIndex))
	{
		return INDEX_NONE;
	}
	for (int32 Index = SelectedFloorIndex + Direction; Area->Floors.IsValidIndex(Index); Index += Direction)
	{
		const FLCONotebookMapFloor& Floor = Area->Floors[Index];
		if (LCOMapScreen::HasDarkFloorMap(&Floor))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void ULCOMapScreenWidget::RefreshFloorArrows()
{
	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	const ESlateVisibility ArrowVisibility = Floor ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	FloorUpButton->SetVisibility(ArrowVisibility);
	FloorDownButton->SetVisibility(ArrowVisibility);
	FloorUpButton->SetIsEnabled(FindAdjacentFloor(-1) != INDEX_NONE);
	FloorDownButton->SetIsEnabled(FindAdjacentFloor(1) != INDEX_NONE);
	BrowsedFloorText->SetVisibility(Floor ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	const bool bPartialBasement = LCOMapScreen::IsMainBasement(Floor);
	NoMapText->SetVisibility(!Floor || bPartialBasement ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	BasementUnknownPanel->SetVisibility(bPartialBasement ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UCanvasPanelSlot* NoticeSlot = CastChecked<UCanvasPanelSlot>(NoMapText->Slot);
	if (bPartialBasement)
	{
		const FBox2D Region = ArtboardRegionToMap(LCOMapScreen::UnknownBasementRegion);
		const FVector2D Position = LCOMapScreen::DarkPlanCenter - MapDrawSize * .5f + Region.Min;
		UCanvasPanelSlot* PanelSlot = CastChecked<UCanvasPanelSlot>(BasementUnknownPanel->Slot);
		PanelSlot->SetPosition(Position);
		PanelSlot->SetSize(Region.GetSize());
		NoticeSlot->SetPosition(Position + FVector2D(0.f, Region.GetSize().Y * .5f - 17.f));
		NoticeSlot->SetSize(FVector2D(Region.GetSize().X, 40.f));
	}
	else
	{
		NoticeSlot->SetPosition(FVector2D(420.f, 515.f));
		NoticeSlot->SetSize(FVector2D(1080.f, 52.f));
	}
	if (Floor)
	{
		BrowsedFloorText->SetText(GetFloorDisplayName(*Floor));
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
	if (bDarkMap)
	{
		RefreshFloorArrows();
	}
	UpdatePlanTitle();
	RebuildRoomLabels();
	UpdatePlayerMarker();
}

void ULCOMapScreenWidget::StepFloor(int32 Direction)
{
	if (bDarkMap)
	{
		const int32 FloorIndex = FindAdjacentFloor(Direction);
		if (FloorIndex != INDEX_NONE)
		{
			SelectFloor(FloorIndex);
		}
		return;
	}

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

	if (bDarkMap)
	{
		ShowDarkMapImage(Texture);
		return;
	}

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

void ULCOMapScreenWidget::ShowDarkMapImage(UTexture2D* LegacyTexture)
{
	using namespace LCOMapScreen;

	const FName TextureName = LegacyTexture ? LegacyTexture->GetFName() : NAME_None;
	const bool bFirstFloor = TextureName == MainFirstFloorTexture;
	const bool bSecondFloor = TextureName == MainSecondFloorTexture;
	bShowingMainFloorMask = bFirstFloor || bSecondFloor || TextureName == MainBasementTexture;
	UTexture2D* Texture = bSecondFloor ? MainSecondFloorMask.Get()
		: bFirstFloor ? MainFirstFloorMask.Get() : LegacyTexture;
	MapDrawSize = DarkPlanSize;
	if (Texture)
	{
		const FVector2D SourceSize = bShowingMainFloorMask ? FloorCropSize : FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		MapDrawSize = SourceSize * FMath::Min(DarkPlanSize.X / SourceSize.X, DarkPlanSize.Y / SourceSize.Y);
	}

	const FVector2D Position = DarkPlanCenter - MapDrawSize * .5f;
	for (UWidget* Widget : { static_cast<UWidget*>(MapImage.Get()), static_cast<UWidget*>(LowerFloorImage.Get()), static_cast<UWidget*>(LabelCanvas.Get()) })
	{
		UCanvasPanelSlot* CanvasSlot = CastChecked<UCanvasPanelSlot>(Widget->Slot);
		CanvasSlot->SetPosition(Position);
		CanvasSlot->SetSize(MapDrawSize);
	}

	auto ApplyMaterial = [this](UImage* Layer, UMaterialInstanceDynamic* Material, UTexture2D* LayerTexture)
	{
		Layer->SetVisibility(LayerTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (LayerTexture)
		{
			Material->SetTextureParameterValue(TEXT("Plan"), LayerTexture);
			FSlateBrush Brush;
			Brush.SetResourceObject(Material);
			Brush.SetImageSize(MapDrawSize);
			Layer->SetBrush(Brush);
			Layer->SetColorAndOpacity(FLinearColor::White);
		}
	};
	if (bShowingMainFloorMask && DarkMainFloorMaterial && DarkLowerFloorMaterial)
	{
		ApplyMaterial(LowerFloorImage, DarkLowerFloorMaterial, bSecondFloor ? MainFirstFloorMask.Get() : nullptr);
		ApplyMaterial(MapImage, DarkMainFloorMaterial, Texture);
		return;
	}

	auto ApplyLayer = [this](UImage* Layer, UTexture2D* LayerTexture, const FLinearColor& Tint)
	{
		Layer->SetVisibility(LayerTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (!LayerTexture)
		{
			return;
		}
		FSlateBrush Brush;
		Brush.SetResourceObject(LayerTexture);
		Brush.SetImageSize(MapDrawSize);
		if (bShowingMainFloorMask)
		{
			Brush.SetUVRegion(FBox2f(FVector2f(FloorCropMin / FloorMaskSize), FVector2f((FloorCropMin + FloorCropSize) / FloorMaskSize)));
		}
		Layer->SetBrush(Brush);
		Layer->SetColorAndOpacity(Tint);
	};
	ApplyLayer(LowerFloorImage, bSecondFloor ? MainFirstFloorMask.Get() : nullptr, Lin(FColor(151, 151, 148), .11f));
	if (Texture && !bShowingMainFloorMask && DarkPlanLineMaterial)
	{
		ApplyMaterial(MapImage, DarkPlanLineMaterial, Texture);
	}
	else
	{
		ApplyLayer(MapImage, Texture, bShowingMainFloorMask ? Lin(FColor(153, 153, 150)) : FLinearColor::White);
	}
}

FVector2D ULCOMapScreenWidget::PlanUVToMapPixel(const FVector2D& UV) const
{
	using namespace LCOMapScreen;
	if (!bShowingMainFloorMask)
	{
		return UV * MapDrawSize;
	}

	// Match the old plan to the new artboard using the shared stairwells and outer corridors.
	const FVector2D OldPlanPixel = UV * FVector2D(LegendTextureSize);
	const FVector2D MaskPixel = OldPlanPixel * .45f + FVector2D(490.f, 151.f);
	return ((MaskPixel - FloorCropMin) / FloorCropSize) * MapDrawSize;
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
	return PlanUVToMapPixel(FVector2D(U, V));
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
	if (bDarkMap)
	{
		HoveredRoomIndex = INDEX_NONE;
		NavigatedRoomIndex = INDEX_NONE;
		RoomKeys.Reset();
		RoomRegions.Reset();
		RoomButtons.Reset();
		RoomIndexBox->ClearChildren();
		RoomHighlightCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		RoomHighlightCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* HighlightSlot = LabelCanvas->AddChildToCanvas(RoomHighlightCanvas);
		HighlightSlot->SetSize(MapDrawSize);
	}

	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	if (Floor && Floor->HasWorldBounds())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		const FName Language = Localization ? Localization->GetLanguage() : NAME_None;
		if (bDarkMap && bShowingMainFloorMask)
		{
			AddTransportMarkers(*Floor);
		}
		for (const FLCOMapRoomLabel& Label : Floor->RoomLabels)
		{
			AddRoomLabel(*Floor, Label, Language);
		}
	}

	PlayerMarker = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MapPlayerMarker"));
	if (bDarkMap && DarkPlayerPositionMaterial)
	{
		PlayerMarker->SetBrushFromMaterial(DarkPlayerPositionMaterial);
	}
	else
	{
		PlayerMarker->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/NoteBook/Textures/Deco/T_NB_MapMarker.T_NB_MapMarker")));
	}
	PlayerMarker->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* MarkerSlot = LabelCanvas->AddChildToCanvas(PlayerMarker))
	{
		MarkerSlot->SetAutoSize(false);
		MarkerSlot->SetSize(FVector2D(LCOMapScreen::MarkerSize));
		MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		MarkerSlot->SetZOrder(10);
	}
}

void ULCOMapScreenWidget::AddTransportMarkers(const FLCONotebookMapFloor& Floor)
{
	using namespace LCOMapScreen;
	const auto AddBadge = [this](const FVector2D& Center, bool bElevator)
	{
		const float Scale = bElevator ? .75f : .82f;
		const FVector2D Size(24.f * Scale);
		UImage* Badge = AddImage(LabelCanvas, nullptr, Center - Size * .5f, Size);
		Badge->SetBrush(FSlateRoundedBoxBrush(Lin(FColor(39, 33, 26), .94f), 3.f,
			Lin(FColor(215, 195, 160), .65f), 1.f));
		CastChecked<UCanvasPanelSlot>(Badge->Slot)->SetZOrder(2);

		const auto Stroke = [this, &Center, Scale](const FVector2D& Start, const FVector2D& End)
		{
			const FVector2D Delta = End - Start;
			const FVector2D LineSize = FVector2D(Delta.Size() + 1.f, 1.4f) * Scale;
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
			const FVector2D Position = Center + ((Start + End) * Scale - LineSize) * .5f;
			UImage* Line = AddImage(LabelCanvas, nullptr, Position, LineSize, Angle);
			Line->SetBrush(FSlateRoundedBoxBrush(Lin(FColor(237, 218, 182)), .4f));
			CastChecked<UCanvasPanelSlot>(Line->Slot)->SetZOrder(3);
		};

		if (bElevator)
		{
			// Paired door panels with an up/down indicator.
			Stroke({-6.f, -2.f}, {6.f, -2.f});
			Stroke({-6.f, -2.f}, {-6.f, 7.f});
			Stroke({6.f, -2.f}, {6.f, 7.f});
			Stroke({-6.f, 7.f}, {6.f, 7.f});
			Stroke({0.f, -2.f}, {0.f, 7.f});
			Stroke({-6.f, -6.f}, {-3.f, -9.f});
			Stroke({-3.f, -9.f}, {0.f, -6.f});
			Stroke({0.f, -8.f}, {3.f, -5.f});
			Stroke({3.f, -5.f}, {6.f, -8.f});
		}
		else
		{
			const FVector2D Steps[] = {{-8.f, 6.f}, {-4.f, 6.f}, {-4.f, 2.f}, {0.f, 2.f},
				{0.f, -2.f}, {4.f, -2.f}, {4.f, -6.f}, {8.f, -6.f}};
			for (int32 Index = 1; Index < UE_ARRAY_COUNT(Steps); ++Index)
			{
				Stroke(Steps[Index - 1], Steps[Index]);
			}
		}
	};

	// Every floor uses the first-floor artboard coordinates for shared shafts and stairs.
	// 바깥 계단 / 승강기: 방 가장자리에 붙어 있던 것을 방 가운데로 (계단은 위로 튀어나온 칸, 승강기는 그 아래 복도 칸)
	static const FVector2D OuterStairs[] = {{588.f, 258.f}, {1364.f, 258.f}};
	static const FVector2D CentralStairs[] = {{846.f, 477.f}, {1074.f, 477.f},
		{836.f, 675.f}, {1082.f, 675.f}};
	static const FVector2D OuterElevators[] = {{548.f, 294.f}, {568.f, 294.f},
		{1324.f, 294.f}, {1344.f, 294.f}};
	static const FVector2D CenterElevators[] = {{859.f, 418.f}, {859.f, 438.f},
		{1060.f, 418.f}, {1060.f, 438.f}};
	static const FVector2D LowerElevators[] = {{825.f, 612.f}, {845.f, 612.f},
		{1073.f, 612.f}, {1093.f, 612.f}};

	const auto AddAtArtboardPositions = [this, &AddBadge](TConstArrayView<FVector2D> Positions, bool bElevator)
	{
		for (const FVector2D& Position : Positions)
		{
			AddBadge(((Position - FloorCropMin) / FloorCropSize) * MapDrawSize, bElevator);
		}
	};

	AddAtArtboardPositions(LowerElevators, true);
	AddAtArtboardPositions(CentralStairs, false);
	if (!IsMainBasement(&Floor))
	{
		AddAtArtboardPositions(OuterElevators, true);
		AddAtArtboardPositions(CenterElevators, true);
		AddAtArtboardPositions(OuterStairs, false);
	}
}

void ULCOMapScreenWidget::AddRoomLabel(const FLCONotebookMapFloor& Floor, const FLCOMapRoomLabel& Label, FName Language)
{
	using namespace LCOMapScreen;

	FName TextKey = Label.TextKey;
	const bool bSecondFloor = Floor.FloorName.EqualTo(FText::AsCultureInvariant(TEXT("2F")));
	if (bDarkMap && bShowingMainFloorMask && bSecondFloor && TextKey == TEXT("NOTEBOOK_MAP_ROOM_STORAGE"))
	{
		const FVector2D Center = WorldToMapPixel(Floor, Label.WorldPosition);
		const FName ItemStorageKey(TEXT("NOTEBOOK_MAP_ROOM_ITEM_STORAGE"));
		if (GetRoomRegion(ItemStorageKey, true, Center).IsInsideOrOn(Center))
		{
			TextKey = ItemStorageKey;
		}
	}
	if (TextKey.IsNone() || TextKey == TEXT("NOTEBOOK_MAP_ROOM_SIDEHALL"))
	{
		return;
	}
	if (bDarkMap && (TextKey == TEXT("NOTEBOOK_MAP_ROOM_GUEST") || TextKey == TEXT("NOTEBOOK_MAP_ROOM_LOBBY")
		|| (bSecondFloor && TextKey == TEXT("NOTEBOOK_MAP_ROOM_LOUNGE"))
		|| (bShowingMainFloorMask && TextKey == TEXT("NOTEBOOK_MAP_ROOM_STORAGE"))))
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
	FVector2D Center = WorldToMapPixel(Floor, WorldPosition);
	if (bShowingMainFloorMask)
	{
		// These compact labels are centered in the rooms of the replacement artboards.
		static const TMap<FName, FVector2D> FirstFloorLabels = {
			{TEXT("NOTEBOOK_MAP_ROOM_BAR"), {900.f, 243.f}},
			{TEXT("NOTEBOOK_MAP_ROOM_ARCHIVE1"), {1051.f, 243.f}},
		};
		static const TMap<FName, FVector2D> SecondFloorLabels = {
			{TEXT("NOTEBOOK_MAP_ROOM_ARCHIVE2"), {838.f, 243.f}},
			{TEXT("NOTEBOOK_MAP_ROOM_FOODSTORAGE"), {896.f, 243.f}},
			{TEXT("NOTEBOOK_MAP_ROOM_KITCHEN"), {977.f, 243.f}},
			{TEXT("NOTEBOOK_MAP_ROOM_RESTAURANT"), {1042.f, 243.f}},
		};
		const TMap<FName, FVector2D>& Positions = bSecondFloor ? SecondFloorLabels : FirstFloorLabels;
		if (const FVector2D* Pixel = Positions.Find(TextKey))
		{
			Center = ((*Pixel - FloorCropMin) / FloorCropSize) * MapDrawSize;
			bLeader = false;
			WrapAfterWord = 0;
		}
	}
	FontSize = FMath::Max(FontSize, MinRoomFontSize);
	const FLinearColor OutlineColor = bDarkMap ? LCOMapScreen::Lin(FColor(208, 197, 176), .62f) : LeaderColor;

	// 문구 + 줄바꿈 (WrapAfterWord 번째 단어 뒤에서 한 번)
	FText Text = GetUITextOrDefault(TextKey, FText::FromName(TextKey));
	if (bDarkMap)
	{
		if (IsMainBasement(&Floor) && TextKey == BasementBanquetLabel)
		{
			AddIndexedRoom(TextKey, Text, ArtboardRegionToMap(BasementBanquetRoom));
			return;
		}
		if (bShowingMainFloorMask && TextKey == TEXT("NOTEBOOK_MAP_ROOM_RESTROOM"))
		{
			// Both rooms share the Restrooms entry. These rectangles are inset from their outlines.
			if (!RoomKeys.Contains(TextKey))
			{
				AddIndexedRoom(TextKey, Text, ArtboardRegionToMap(FBox2D({932.f, 422.f}, {1010.f, 448.f})));
				AddIndexedRoom(TextKey, Text, ArtboardRegionToMap(FBox2D({910.f, 461.f}, {988.f, 489.f})));
			}
			return;
		}
		const FVector2D RoomCenter = bLeader ? WorldToMapPixel(Floor, LeaderEnd) : Center;
		AddIndexedRoom(TextKey, Text, GetRoomRegion(TextKey, bSecondFloor, RoomCenter));
		return;
	}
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

	// 지시선 (이름 가운데 → 끝점, 이름 바탕 아래에 그려짐) + 끝점 빨간 점
	if (bLeader)
	{
		const FVector2D End = WorldToMapPixel(Floor, LeaderEnd);
		const FVector2D Delta = End - Center;
		const float Length = Delta.Size();
		if (Length > 1.f)
		{
			UImage* Line = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Line->SetColorAndOpacity(OutlineColor);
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
		const float DotSize = bDarkMap ? 4.f : 7.f;
		Dot->SetBrush(FSlateRoundedBoxBrush(OutlineColor.CopyWithNewOpacity(1.f), DotSize * .5f));
		if (UCanvasPanelSlot* DotSlot = LabelCanvas->AddChildToCanvas(Dot))
		{
			DotSlot->SetAutoSize(false);
			DotSlot->SetSize(FVector2D(DotSize));
			DotSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			DotSlot->SetPosition(End);
			DotSlot->SetZOrder(0);
		}
	}

	FSlateFontInfo Font = PenFont;
	Font.Size = FontSize;
	FLinearColor NameColor = RoomTextColor;
	if (bDarkMap)
	{
		static const TSet<FName> MainRoomNames = {
			TEXT("NOTEBOOK_MAP_ROOM_LOBBY"), TEXT("NOTEBOOK_MAP_ROOM_RESTAURANT"),
			TEXT("NOTEBOOK_MAP_ROOM_MANAGER"), TEXT("NOTEBOOK_MAP_ROOM_MGMT")
		};
		const bool bMainRoom = MainRoomNames.Contains(TextKey);
		const float Size = bMainRoom ? FMath::Clamp(FontSize * .63f, 14.f, 18.f) : FMath::Clamp(FontSize * .52f, 10.f, 14.f);
		Font = FSlateFontInfo(PlanTitleFont.FontObject, Size);
		NameColor = LCOMapScreen::Lin(bMainRoom ? FColor(243, 234, 215) : FColor(191, 183, 168));
	}
	UTextBlock* NameText = MakeText(Font, NameColor);
	NameText->SetText(Text);
	NameText->SetJustification(ETextJustify::Center);
	// 나눔펜 줄 높이가 글자 크기의 1.15배라 두 줄 이름이 벌어지지 않게 조금 줄임
	NameText->SetLineHeightPercentage(0.88f);
	UWidget* LabelWidget = NameText;
	if (bDarkMap)
	{
		NameText->SetShadowOffset(FVector2D(0.f, 1.5f));
		NameText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, .94f));
	}
	else
	{
		UBorder* Chip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Chip->SetBrush(FSlateRoundedBoxBrush(RoomChipColor, 3.f));
		Chip->SetPadding(FMargin(5.f, 0.f, 5.f, 1.f));
		Chip->SetHorizontalAlignment(HAlign_Center);
		Chip->SetVerticalAlignment(VAlign_Center);
		Chip->SetContent(NameText);
		LabelWidget = Chip;
	}

	if (UCanvasPanelSlot* LabelSlot = LabelCanvas->AddChildToCanvas(LabelWidget))
	{
		LabelSlot->SetAutoSize(true);
		LabelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		LabelSlot->SetPosition(Center);
		LabelSlot->SetZOrder(1);
	}
}

FBox2D ULCOMapScreenWidget::ArtboardRegionToMap(const FBox2D& Region) const
{
	using namespace LCOMapScreen;
	return FBox2D(((Region.Min - FloorCropMin) / FloorCropSize) * MapDrawSize,
		((Region.Max - FloorCropMin) / FloorCropSize) * MapDrawSize);
}

FBox2D ULCOMapScreenWidget::GetRoomRegion(FName Key, bool bSecondFloor, const FVector2D& Center) const
{
	static const TMap<FName, FBox2D> FirstFloorRegions = {
		{TEXT("NOTEBOOK_MAP_ROOM_BAR"), {{841.f, 216.f}, {959.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_ARCHIVE1"), {{996.f, 216.f}, {1107.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_SUPPLY"), {{794.f, 500.f}, {867.f, 533.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_OFFICE"), {{794.f, 538.f}, {867.f, 591.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_MANAGER"), {{1053.f, 538.f}, {1126.f, 591.f}}},
	};
	static const TMap<FName, FBox2D> SecondFloorRegions = {
		{TEXT("NOTEBOOK_MAP_ROOM_ARCHIVE2"), {{811.f, 216.f}, {862.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_FOODSTORAGE"), {{872.f, 216.f}, {922.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_KITCHEN"), {{954.f, 216.f}, {995.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_RESTAURANT"), {{953.f, 216.f}, {1071.f, 268.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_ITEM_STORAGE"), {{1077.f, 500.f}, {1127.f, 532.f}}},
		{TEXT("NOTEBOOK_MAP_ROOM_MGMT"), {{794.f, 500.f}, {842.f, 532.f}}},
	};
	if (bShowingMainFloorMask)
	{
		const TMap<FName, FBox2D>& Regions = bSecondFloor ? SecondFloorRegions : FirstFloorRegions;
		const FBox2D* Region = Regions.Find(Key);
		const FBox2D Garden = Center.X < MapDrawSize.X * .5f
			? FBox2D({656.f, 418.f}, {784.f, 685.f}) : FBox2D({1137.f, 418.f}, {1264.f, 685.f});
		if (Key == TEXT("NOTEBOOK_MAP_ROOM_GARDEN") && !bSecondFloor)
		{
			Region = &Garden;
		}
		if (Region)
		{
			return ArtboardRegionToMap(*Region);
		}
	}
	return FBox2D(Center - FVector2D(9.f), Center + FVector2D(9.f));
}

void ULCOMapScreenWidget::AddIndexedRoom(FName Key, const FText& Name, const FBox2D& Region)
{
	using namespace LCOMapScreen;
	const int32 ExistingIndex = RoomKeys.IndexOfByKey(Key);
	if (ExistingIndex != INDEX_NONE)
	{
		RoomRegions[ExistingIndex].Add(Region);
		return;
	}

	const int32 Index = RoomKeys.Add(Key);
	RoomRegions.AddDefaulted_GetRef().Add(Region);
	ULCOMapRoomButton* Button = WidgetTree->ConstructWidget<ULCOMapRoomButton>(ULCOMapRoomButton::StaticClass());
	RoomButtons.Add(Button);
	Button->SetRoom(this, Index);
	StyleFloorArrow(Button);
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent, 2.f));
	Button->SetStyle(Style);

	UTextBlock* Text = MakeText(FSlateFontInfo(PlanTitleFont.FontObject, 18), Lin(DarkUIForeground));
	Text->SetText(Name);
	Text->SetWrapTextAt(262.f);
	Text->SetAutoWrapText(true);
	USizeBox* Row = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Row->SetWidthOverride(290.f);
	Row->SetMinDesiredHeight(38.f);
	Row->AddChild(Text);
	UButtonSlot* ContentSlot = CastChecked<UButtonSlot>(Button->AddChild(Row));
	ContentSlot->SetPadding(FMargin(16.f, 2.f, 10.f, 2.f));
	ContentSlot->SetHorizontalAlignment(HAlign_Fill);
	ContentSlot->SetVerticalAlignment(VAlign_Center);
	UVerticalBoxSlot* RoomSlot = RoomIndexBox->AddChildToVerticalBox(Button);
	RoomSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 7.f));
}

void ULCOMapScreenWidget::NavigateRoomIndex(int32 Direction)
{
	if (RoomButtons.Num() == 0)
	{
		return;
	}
	NavigatedRoomIndex = FMath::Clamp(NavigatedRoomIndex + Direction, 0, RoomButtons.Num() - 1);
	HoveredRoomIndex = INDEX_NONE;
	SetFloorControlsFocused(false);
	RefreshRoomHighlight();
}

void ULCOMapScreenWidget::RefreshRoomHighlight()
{
	using namespace LCOMapScreen;
	if (!RoomHighlightCanvas)
	{
		return;
	}
	const int32 Index = HoveredRoomIndex != INDEX_NONE ? HoveredRoomIndex : NavigatedRoomIndex;
	const FLinearColor Accent = Lin(FColor(230, 203, 152));
	RoomHighlightCanvas->ClearChildren();
	for (int32 Row = 0; Row < RoomButtons.Num(); ++Row)
	{
		UButton* Button = RoomButtons[Row];
		const bool bActive = Row == Index;
		FButtonStyle Style = Button->GetStyle();
		const FLinearColor Fill = bActive ? Accent.CopyWithNewOpacity(.16f) : FLinearColor::Transparent;
		const FLinearColor Border = bActive ? Accent.CopyWithNewOpacity(.74f) : FLinearColor::Transparent;
		Style.SetNormal(FSlateRoundedBoxBrush(Fill, 2.f, Border, 1.f));
		Button->SetStyle(Style);
	}
	if (RoomRegions.IsValidIndex(Index))
	{
		for (const FBox2D& Region : RoomRegions[Index])
		{
			const FVector2D Size = Region.GetSize();
			UImage* Highlight = AddImage(RoomHighlightCanvas, nullptr, Region.Min, Size);
			Highlight->SetBrush(FSlateRoundedBoxBrush(Accent.CopyWithNewOpacity(.24f), Size.X <= 18.f ? 9.f : 2.f, Accent, 1.5f));
		}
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

	const FLCONotebookMapFloor* Floor = GetSelectedFloor();
	const FLCONotebookMapArea* Area = GetSelectedArea();
	const FLCONotebookMapFloor* PlayerFloor = Area && SelectedAreaIndex == PlayerAreaIndex && Area->Floors.IsValidIndex(PlayerFloorIndex)
		? &Area->Floors[PlayerFloorIndex] : nullptr;
	const bool bOnViewedFloor = PlayerFloor && PlayerFloor == Floor;
	const bool bBasementMap = LCOMapScreen::IsMainBasement(Floor);
	const bool bOnOtherMainFloor = bShowingMainFloorMask && !bBasementMap && !bOnViewedFloor && PlayerFloor && PlayerFloor->MapImage
		&& (PlayerFloor->MapImage->GetFName() == LCOMapScreen::MainFirstFloorTexture
			|| PlayerFloor->MapImage->GetFName() == LCOMapScreen::MainSecondFloorTexture);
	FVector Location;
	float Yaw = 0.f;
	bool bShowMarker = (bOnViewedFloor || bOnOtherMainFloor) && GetPlayerView(Location, Yaw);
	FVector2D MarkerPosition = FVector2D::ZeroVector;
	if (bShowMarker)
	{
		MarkerPosition = PlanUVToMapPixel(PlayerFloor->WorldToUV(Location));
		if (bDarkMap && bBasementMap)
		{
			bShowMarker = ArtboardRegionToMap(LCOMapScreen::KnownBasementBounds).IsInsideOrOn(MarkerPosition);
		}
	}
	PlayerMarker->SetVisibility(bShowMarker ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShowMarker)
	{
		return;
	}

	PlayerMarker->SetRenderOpacity(bOnOtherMainFloor ? .42f : 1.f);
	if (UCanvasPanelSlot* MarkerSlot = Cast<UCanvasPanelSlot>(PlayerMarker->Slot))
	{
		MarkerSlot->SetPosition(MarkerPosition);
	}
	// 마커 이미지는 위쪽을 가리키는 화살표 기준
	PlayerMarker->SetRenderTransformAngle(Yaw + PlayerFloor->MarkerYawOffset);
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
		const FText Label = GetUITextOrDefault(TEXT("KEYHINT_CLOSE"), FText::FromString(TEXT("닫기")));
		CloseHintText->SetText(Label);
		if (bDarkMap)
		{
			const bool bGamepad = LCOControlHints::UsesGamepad(this);
			ClosePrimaryKey->SetText(bGamepad ? LCOControlHints::GetBackKeyDisplayText(this) : FText::AsCultureInvariant(TEXT("Esc")));
			ULCOGamepadGlyph::SyncTextBlock(ClosePrimaryKey);
			CloseSecondaryKey->SetText(GetUITextOrDefault(TEXT("PHONE_TUT_KEY_RMB"), FText::AsCultureInvariant(TEXT("RMB"))));
			CloseSecondaryCap->SetVisibility(bGamepad ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
			NoMapText->SetText(GetUITextOrDefault(TEXT("MAP_SCREEN_NO_INFORMATION"), FText::FromString(TEXT("정보 없음"))));
		}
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
		const FLCONotebookMapFloor& PlayerFloor = Area.Floors[PlayerFloorIndex];
		if (bDarkMap && LCOMapScreen::IsBasement(PlayerFloor) && !LCOMapScreen::IsMainBasement(&PlayerFloor))
		{
			LocationText->SetVisibility(ESlateVisibility::Collapsed);
			return;
		}
		LocationText->SetVisibility(ESlateVisibility::HitTestInvisible);
		LocationText->SetText(FText::Format(Format, GetAreaDisplayName(Area.AreaName),
			bDarkMap ? GetFloorDisplayName(PlayerFloor) : PlayerFloor.FloorName));
	}
	else if (bDarkMap)
	{
		LocationText->SetVisibility(ESlateVisibility::Collapsed);
	}
	else
	{
		LocationText->SetText(GetUITextOrDefault(TEXT("NOTEBOOK_MAP_LOCATION_UNKNOWN"), FText::FromString(TEXT("현재 위치: 확인 불가"))));
	}
}
