#include "UI/LCOObjectiveGuideWidget.h"
#include "UI/LCOControlHints.h"
#include "Engine/World.h"
#include "Notebook/LCONotebookSubsystem.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/SizeBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Game/LCOWaypointMarker.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Sound/SoundBase.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* const InputFolder = TEXT("/Game/Characters/Player/Input/");

	TSoftObjectPtr<UInputAction> MakeActionPath(const TCHAR* AssetName)
	{
		return TSoftObjectPtr<UInputAction>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), InputFolder, AssetName, AssetName)));
	}

	FLCOControlHintEntry MakeHint(const TCHAR* LabelKey, std::initializer_list<const TCHAR*> MappingNames, const TCHAR* ActionAsset)
	{
		FLCOControlHintEntry Entry;
		Entry.LabelKey = FName(LabelKey);
		for (const TCHAR* Name : MappingNames)
		{
			Entry.MappingNames.Add(FName(Name));
		}
		Entry.Action = MakeActionPath(ActionAsset);
		return Entry;
	}

	bool IsPlaceholderBrush(const FSlateBrush& Brush)
	{
		return Brush.GetResourceObject() == nullptr;
	}
}

ULCOObjectiveGuideWidget::ULCOObjectiveGuideWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UFont> RegularFont(
		TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	static ConstructorHelpers::FObjectFinder<UFont> BoldFont(
		TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"));
	ObjectiveLabelFont = BoldFont.Succeeded() ? FSlateFontInfo(BoldFont.Object, 13) : FCoreStyle::GetDefaultFontStyle("Bold", 13);
	ObjectiveTextFont = RegularFont.Succeeded() ? FSlateFontInfo(RegularFont.Object, 23) : FCoreStyle::GetDefaultFontStyle("Regular", 23);
	ObjectiveDistanceFont = ObjectiveTextFont;
	ObjectiveDistanceFont.Size = 13;
	MarkerDistanceFont = FCoreStyle::GetDefaultFontStyle("Regular", 12);
	ControlsLabelFont = ObjectiveTextFont;
	ControlsLabelFont.Size = 16;
	ControlsKeyFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);

	// 임시 도형: 이미지 없이 단색 (아이콘 = 마름모, 화살표 = 방향을 가리키는 막대)
	MarkerIconBrush.DrawAs = ESlateBrushDrawType::Image;
	MarkerIconBrush.ImageSize = FVector2D(22.f, 22.f);
	MarkerIconBrush.TintColor = FSlateColor(FLinearColor(0.95f, 0.8f, 0.45f, 1.f));

	MarkerArrowBrush.DrawAs = ESlateBrushDrawType::Image;
	MarkerArrowBrush.ImageSize = FVector2D(34.f, 12.f);
	MarkerArrowBrush.TintColor = FSlateColor(FLinearColor(0.95f, 0.8f, 0.45f, 1.f));

	// 목표 갱신 소리: 기본값 없음 (팀 결정으로 끔). 다시 쓰려면 WBP_ObjectiveGuide의 ObjectiveAppearSound에 지정

	// 이동 / 달리기 / 웅크리기 / 상호작용 / 수첩 (직감, 카메라는 전화 튜토리얼 카드에서 안내)
	ControlHints.Add(MakeHint(TEXT("KEYBIND_MOVE"), { TEXT("Move_Forward"), TEXT("Move_Left"), TEXT("Move_Backward"), TEXT("Move_Right") }, TEXT("IA_Move")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_SPRINT"), { TEXT("Sprint") }, TEXT("IA_Sprint")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_CROUCH"), { TEXT("Crouch") }, TEXT("IA_Crouch")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_INTERACT"), { TEXT("Interact") }, TEXT("IA_Interact")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_INVENTORY"), { TEXT("Inventory") }, TEXT("IA_Inventory")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_NOTEBOOK"), { TEXT("Notebook") }, TEXT("IA_Notebook")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_QUICKSLOT"), { TEXT("QuickSlot") }, TEXT("IA_QuickSlot")));
}

void ULCOObjectiveGuideWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	BuildWidgetTree();

	// 시작 전에는 숨김 (StartGuide에서 표시)
	SetVisibility(ESlateVisibility::Collapsed);
}

UTextBlock* ULCOObjectiveGuideWidget::MakeText(const FSlateFontInfo& Font, const FSlateColor& Color, ETextJustify::Type Justify)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetFont(Font);
	Text->SetColorAndOpacity(Color);
	Text->SetJustification(Justify);
	Text->SetShadowOffset(FVector2D(1.f, 1.f));
	Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
	return Text;
}

void ULCOObjectiveGuideWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas)
	{
		return;
	}

	RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!RootCanvas)
	{
		if (WidgetTree->RootWidget)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] %s: 디자이너 루트가 Canvas Panel이 아니라서 C++ 구성으로 교체함"), *GetName());
		}
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("GuideRoot"));
		WidgetTree->RootWidget = RootCanvas;
	}

	// 목표 패널 (좌측 상단)
	ObjectivePanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ObjectivePanel"));
	ObjectivePanel->SetBrush(MakeRoundedBrush(PanelColor, PanelBorderColor, PanelBorderWidth, PanelCornerRadius));
	ObjectivePanel->SetPadding(ObjectivePanelPadding);

	UHorizontalBox* ObjectiveContent = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	ObjectivePanel->SetContent(ObjectiveContent);

	ObjectiveAccent = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ObjectiveAccent"));
	FSlateBrush AccentBrush;
	AccentBrush.DrawAs = ESlateBrushDrawType::Image;
	AccentBrush.ImageSize = FVector2D(2.f, 1.f);
	AccentBrush.TintColor = FSlateColor(AccentColor);
	ObjectiveAccent->SetBrush(AccentBrush);
	ObjectiveContent->AddChildToHorizontalBox(ObjectiveAccent)->SetPadding(FMargin(0.f, 2.f, 10.f, 2.f));

	ObjectiveBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ObjectiveBox"));
	ObjectiveContent->AddChildToHorizontalBox(ObjectiveBox);
	ObjectiveLabelText = MakeText(ObjectiveLabelFont, ObjectiveLabelColor, ETextJustify::Left);
	ObjectiveText = MakeText(ObjectiveTextFont, ObjectiveTextColor, ETextJustify::Left);
	ObjectiveText->SetWrapTextAt(360.f);
	ObjectiveBox->AddChildToVerticalBox(ObjectiveLabelText);

	// 목표 문구 위에 취소선 (달성 연출 때 왼쪽부터 그어짐)
	UOverlay* ObjectiveOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("ObjectiveOverlay"));
	ObjectiveOverlay->AddChildToOverlay(ObjectiveText);
	StrikeLine = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("StrikeLine"));
	FSlateBrush StrikeBrush;
	StrikeBrush.DrawAs = ESlateBrushDrawType::Image;
	StrikeBrush.ImageSize = FVector2D(1.f, StrikeThickness);
	StrikeLine->SetBrush(StrikeBrush);
	StrikeLine->SetColorAndOpacity(StrikeColor);
	StrikeLine->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
	StrikeLine->SetVisibility(ESlateVisibility::Collapsed);
	if (UOverlaySlot* StrikeSlot = ObjectiveOverlay->AddChildToOverlay(StrikeLine))
	{
		StrikeSlot->SetHorizontalAlignment(HAlign_Fill);
		StrikeSlot->SetVerticalAlignment(VAlign_Center);
	}
	ObjectiveBox->AddChildToVerticalBox(ObjectiveOverlay)->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));

	// 거리 (목표 문구 글자 시작 위치에 맞춤)
	ObjectiveDistanceText = MakeText(ObjectiveDistanceFont, ObjectiveDistanceColor, ETextJustify::Left);
	ObjectiveDistanceText->SetVisibility(ESlateVisibility::Collapsed);
	ObjectiveBox->AddChildToVerticalBox(ObjectiveDistanceText)->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));

	if (UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(ObjectivePanel))
	{
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
		CanvasSlot->SetAlignment(FVector2D(0.f, 0.f));
		CanvasSlot->SetPosition(ObjectivePosition);
		CanvasSlot->SetAutoSize(true);
	}

	// 화면 마커 (전체 화면 레이어 안에서 위치를 매 프레임 갱신)
	MarkerLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MarkerLayer"));
	if (UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(MarkerLayer))
	{
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		CanvasSlot->SetOffsets(FMargin(0.f));
	}

	auto AddMarkerChild = [this](UWidget* Child, const FVector2D& Alignment)
	{
		if (UCanvasPanelSlot* CanvasSlot = MarkerLayer->AddChildToCanvas(Child))
		{
			CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
			CanvasSlot->SetAlignment(Alignment);
			CanvasSlot->SetAutoSize(true);
		}
		Child->SetVisibility(ESlateVisibility::Collapsed);
	};

	// 이미지가 없으면 임시 도형을 금색 + 어두운 테두리로 (이미지를 넣었으면 브러시 그대로)
	auto MakeMarkerBrush = [this](const FSlateBrush& Source, float CornerRadius)
	{
		if (!IsPlaceholderBrush(Source))
		{
			return Source;
		}
		FSlateBrush Brush = MakeRoundedBrush(AccentColor, MarkerOutlineColor, MarkerOutlineWidth, CornerRadius);
		Brush.ImageSize = Source.ImageSize;
		return Brush;
	};

	MarkerIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerIcon"));
	MarkerIcon->SetBrush(MakeMarkerBrush(MarkerIconBrush, 2.f));
	MarkerIcon->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	AddMarkerChild(MarkerIcon, FVector2D(0.5f, 0.5f));

	MarkerArrow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerArrow"));
	MarkerArrow->SetBrush(MakeMarkerBrush(MarkerArrowBrush, MarkerArrowBrush.ImageSize.Y * 0.5f));
	MarkerArrow->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	AddMarkerChild(MarkerArrow, FVector2D(0.5f, 0.5f));

	MarkerDistanceText = MakeText(MarkerDistanceFont, ObjectiveTextColor, ETextJustify::Center);
	AddMarkerChild(MarkerDistanceText, FVector2D(0.5f, 0.f));

	// 조작키 안내 패널 (우측 중단): 줄마다 [기능 이름] [키캡들]
	ControlsPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ControlsPanel"));
	ControlsPanel->SetBrush(MakeRoundedBrush(PanelColor, PanelBorderColor, PanelBorderWidth, PanelCornerRadius));
	ControlsPanel->SetPadding(ControlsPanelPadding);
	ControlsPanel->SetVisibility(ESlateVisibility::Collapsed);

	ControlsGrid = WidgetTree->ConstructWidget<UGridPanel>(UGridPanel::StaticClass(), TEXT("ControlsGrid"));
	ControlsPanel->SetContent(ControlsGrid);

	if (UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(ControlsPanel))
	{
		CanvasSlot->SetAnchors(FAnchors(1.f, 0.5f));
		CanvasSlot->SetAlignment(FVector2D(1.f, 0.5f));
		CanvasSlot->SetPosition(FVector2D(-ControlsCenterOffset.X, ControlsCenterOffset.Y));
		CanvasSlot->SetAutoSize(true);
	}

	for (int32 Index = 0; Index < ControlHints.Num(); ++Index)
	{
		FHintRow Row;
		Row.KeysBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Row.LabelText = MakeText(ControlsLabelFont, ControlsLabelColor, ETextJustify::Left);

		const int32 GridRow = Index * 2;
		if (Index > 0)
		{
			UImage* Separator = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			FSlateBrush SeparatorBrush;
			SeparatorBrush.DrawAs = ESlateBrushDrawType::Image;
			SeparatorBrush.ImageSize = FVector2D(1.f, 1.f);
			SeparatorBrush.TintColor = FSlateColor(FLinearColor(0.8f, 0.76f, 0.68f, 0.14f));
			Separator->SetBrush(SeparatorBrush);
			ControlsGrid->AddChildToGrid(Separator, GridRow - 1, 0)->SetColumnSpan(2);
		}
		if (UGridSlot* KeysSlot = ControlsGrid->AddChildToGrid(Row.KeysBox, GridRow, 1))
		{
			KeysSlot->SetVerticalAlignment(VAlign_Center);
			KeysSlot->SetHorizontalAlignment(HAlign_Right);
			KeysSlot->SetPadding(FMargin(KeyLabelSpacing, ControlsRowSpacing, 0.f, ControlsRowSpacing));
		}
		if (UGridSlot* LabelSlot = ControlsGrid->AddChildToGrid(Row.LabelText, GridRow, 0))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
			LabelSlot->SetHorizontalAlignment(HAlign_Left);
			LabelSlot->SetPadding(FMargin(0.f, ControlsRowSpacing));
		}

		HintRowObjects.Add(Row.KeysBox);
		HintRowObjects.Add(Row.LabelText);
		HintRows.Add(Row);
	}
}

FSlateBrush ULCOObjectiveGuideWidget::MakeRoundedBrush(const FLinearColor& FillColor, const FLinearColor& OutlineColor, float OutlineWidth, float CornerRadius)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.TintColor = FSlateColor(FillColor);
	Brush.OutlineSettings.CornerRadii = FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius);
	Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
	Brush.OutlineSettings.Width = OutlineWidth;
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	// 둥근 상자의 테두리 색은 이 값이 꺼져 있으면 위젯 투명도(SetRenderOpacity)를 무시하고 항상 그려짐
	// → 켜서 테두리 투명도를 (배경 투명도 × 위젯 투명도)로 따라가게 함. 그래야 위젯 전체를 숨길 때 테두리·키캡 상자도 같이 사라짐
	// (테두리 색의 A 값 대신 배경 A 값이 쓰임)
	Brush.OutlineSettings.bUseBrushTransparency = true;
	return Brush;
}

void ULCOObjectiveGuideWidget::RebuildKeycaps(FHintRow& Row, const TArray<FString>& KeyNames)
{
	if (!Row.KeysBox || !WidgetTree)
	{
		return;
	}

	Row.KeysBox->ClearChildren();

	const FSlateBrush KeycapBrush = MakeRoundedBrush(KeycapColor, KeycapBorderColor, KeycapBorderWidth, KeycapCornerRadius);
	for (int32 KeyIndex = 0; KeyIndex < KeyNames.Num(); ++KeyIndex)
	{
		UTextBlock* KeyText = MakeText(ControlsKeyFont, ControlsKeyColor, ETextJustify::Center);
		KeyText->SetText(FText::FromString(KeyNames[KeyIndex]));

		UBorder* Keycap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Keycap->SetBrush(KeycapBrush);
		Keycap->SetPadding(KeycapPadding);
		Keycap->SetHorizontalAlignment(HAlign_Center);
		Keycap->SetVerticalAlignment(VAlign_Center);
		Keycap->SetContent(KeyText);

		USizeBox* KeycapSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		KeycapSize->SetMinDesiredWidth(KeycapMinWidth);
		KeycapSize->SetContent(Keycap);

		if (UHorizontalBoxSlot* KeySlot = Row.KeysBox->AddChildToHorizontalBox(KeycapSize))
		{
			KeySlot->SetVerticalAlignment(VAlign_Center);
			KeySlot->SetPadding(FMargin(KeyIndex > 0 ? KeycapSpacing : 0.f, 0.f, 0.f, 0.f));
		}
	}
}

void ULCOObjectiveGuideWidget::StartGuide(ALCOWaypointMarker* InMarker, bool bFirstInMap, FName InObjectiveKey)
{
	Marker = InMarker;
	ExplicitObjectiveKey = InObjectiveKey;
	bStarted = true;
	ObjectiveAlpha = 0.f;
	SuppressAlpha = 0.f;
	bCompletePending = false;
	bCompleting = false;
	bFinished = false;
	CompleteElapsed = 0.f;

	bAppearSoundPending = !ObjectiveAppearSound.IsNull();
	AppearSoundDelayRemaining = bFirstInMap ? FirstObjectiveSoundDelay : 0.f;

	// 조작키 안내는 마커에서 켠 단계(도착 직후)에서만
	const bool bMarkerWantsHints = InMarker && InMarker->ShouldShowControlHints();
	// 우측 중단 조작키 안내는 쓰지 않음 (이동 튜토 카드로 대체)
	bControlsDisabled = true;
	(void)bMarkerWantsHints;

	if (ObjectiveText)
	{
		ObjectiveText->SetColorAndOpacity(ObjectiveTextColor);
	}
	if (ObjectiveAccent)
	{
		ObjectiveAccent->SetColorAndOpacity(FLinearColor::White);
	}
	if (StrikeLine)
	{
		StrikeLine->SetVisibility(ESlateVisibility::Collapsed);
		StrikeLine->SetRenderScale(FVector2D(0.f, 1.f));
	}
	SetObjectiveDistance(-1.f);

	for (int32 Index = 0; Index < HintRows.Num() && Index < ControlHints.Num(); ++Index)
	{
		FHintRow& Row = HintRows[Index];
		Row.Action = ControlHints[Index].Action.LoadSynchronous();
		if (Row.Action)
		{
			HintRowObjects.AddUnique(Row.Action);
		}
		Row.bDone = false;
		if (Row.KeysBox)
		{
			Row.KeysBox->SetRenderOpacity(1.f);
		}
		if (Row.LabelText)
		{
			Row.LabelText->SetRenderOpacity(1.f);
		}
	}

	if (ControlsPanel)
	{
		ControlsPanel->SetVisibility(bControlsDisabled ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		ControlsPanel->SetRenderOpacity(1.f);
	}
	bControlsOccluded = false;
	ControlsOccludeAlpha = 1.f;

	RefreshTexts();
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOObjectiveGuideWidget::SetMarkerTarget(ALCOWaypointMarker* InMarker)
{
	Marker = InMarker;
	bControlsDisabled = true;	// 우측 중단 조작키 안내는 쓰지 않음
	if (ControlsPanel)
	{
		ControlsPanel->SetVisibility(bControlsDisabled ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	SetObjectiveDistance(-1.f);
	UpdateMarker(0.f);
}

void ULCOObjectiveGuideWidget::SetSuppressed(bool bInSuppressed)
{
	bSuppressed = bInSuppressed;
}

void ULCOObjectiveGuideWidget::UpdateAppearSound(float InDeltaTime)
{
	if (!bAppearSoundPending)
	{
		return;
	}

	// 보이기 전에 달성되면 소리 없이 넘어감 (달성 연출만)
	if (bCompletePending || bCompleting)
	{
		bAppearSoundPending = false;
		return;
	}

	// 다른 UI에 가려져 있으면 다시 보일 때까지 기다림 (지연 시간도 보이는 동안만 셈)
	if (bSuppressed)
	{
		return;
	}

	AppearSoundDelayRemaining -= InDeltaTime;
	if (AppearSoundDelayRemaining > 0.f)
	{
		return;
	}

	bAppearSoundPending = false;
	if (USoundBase* Sound = ObjectiveAppearSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, Sound, ObjectiveAppearVolume, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] Objective appear sound not found: %s"), *ObjectiveAppearSound.ToString());
	}
}

void ULCOObjectiveGuideWidget::CompleteObjective()
{
	if (!bStarted || bCompletePending || bCompleting || bFinished)
	{
		return;
	}

	// 실제 연출은 화면에 완전히 보이는 상태가 되었을 때 시작 (대화 중 획득 → 대화가 끝난 뒤 연출)
	bCompletePending = true;
}

float ULCOObjectiveGuideWidget::UpdateComplete(float InDeltaTime)
{
	if (bCompletePending && !bSuppressed && SuppressAlpha >= 1.f)
	{
		bCompletePending = false;
		bCompleting = true;
		CompleteElapsed = 0.f;

		if (ObjectiveText)
		{
			ObjectiveText->SetColorAndOpacity(CompletedTextColor);
		}
		// ◆도 달성 색으로 흐리게, 거리 줄은 숨김 (패널 전체가 취소선 → 페이드 아웃)
		if (ObjectiveAccent)
		{
			ObjectiveAccent->SetColorAndOpacity(CompletedTextColor.GetSpecifiedColor());
		}
		SetObjectiveDistance(-1.f);
		if (StrikeLine)
		{
			StrikeLine->SetVisibility(ESlateVisibility::HitTestInvisible);
			StrikeLine->SetRenderScale(FVector2D(0.f, 1.f));
		}
		// 조작키 안내는 목표 문구와 함께 위젯 전체 페이드 아웃으로 사라짐
	}

	if (!bCompleting)
	{
		return 1.f;
	}

	// 다시 가려지면 연출도 멈춤
	if (!bSuppressed)
	{
		CompleteElapsed += InDeltaTime;
	}

	const float StrikeAlpha = CompleteStrikeTime > 0.f ? FMath::Clamp(CompleteElapsed / CompleteStrikeTime, 0.f, 1.f) : 1.f;
	if (StrikeLine)
	{
		StrikeLine->SetRenderScale(FVector2D(StrikeAlpha, 1.f));
	}

	const float FadeStart = CompleteStrikeTime + CompleteHoldTime;
	const float FadeAlpha = CompleteFadeOutTime > 0.f
		? 1.f - FMath::Clamp((CompleteElapsed - FadeStart) / CompleteFadeOutTime, 0.f, 1.f)
		: (CompleteElapsed >= FadeStart ? 0.f : 1.f);

	if (FadeAlpha <= 0.f)
	{
		bCompleting = false;
		bFinished = true;
		bStarted = false;
		SetVisibility(ESlateVisibility::Collapsed);
	}

	return FadeAlpha;
}

FText ULCOObjectiveGuideWidget::GetUIText(FName Key) const
{
	if (Key.IsNone())
	{
		return FText::GetEmpty();
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (!Localization)
	{
		return FText::GetEmpty();
	}

	// UI.csv에 없으면 키 이름이 그대로 돌아오므로 빈 글자로 처리
	const FText Text = Localization->GetUIText(Key);
	return Text.ToString() == Key.ToString() ? FText::GetEmpty() : Text;
}

TArray<FString> ULCOObjectiveGuideWidget::BuildKeyNames(const FLCOControlHintEntry& Entry) const
{
	if (LCOControlHints::UsesGamepad(this))
	{
		const FName PadAction = Entry.MappingNames.Contains(FName(TEXT("Move_Forward"))) ? FName(TEXT("Move"))
			: (Entry.MappingNames.IsEmpty() ? NAME_None : Entry.MappingNames[0]);
		const FKey PadKey = ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, PadAction);
		return PadKey.IsValid() ? TArray<FString>{ ULCOGameSettingsSubsystem::GetGamepadButtonLabel(PadKey).ToString() }
			: TArray<FString>();
	}

	TMap<FName, FKey> CurrentKeys;
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const ULCOGameSettingsSubsystem* GameSettings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			for (const FLCOKeyMappingInfo& Mapping : GameSettings->GetKeyMappings())
			{
				CurrentKeys.Add(Mapping.MappingName, Mapping.CurrentKey);
			}
		}
	}

	TArray<FString> KeyNames;
	for (const FName& MappingName : Entry.MappingNames)
	{
		if (const FKey* Key = CurrentKeys.Find(MappingName))
		{
			if (Key->IsValid())
			{
				KeyNames.Add(ULCOGameSettingsSubsystem::GetKeyDisplayTextForWorld(this, *Key).ToString());
			}
		}
	}

	// 키 설정에 등록되지 않은 경우 현재 적용된 IMC에서 키보드 키를 찾음
	if (KeyNames.IsEmpty())
	{
		UInputAction* Action = Entry.Action.Get();
		const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
		const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		if (Action && InputSubsystem)
		{
			for (const FKey& Key : InputSubsystem->QueryKeysMappedToAction(Action))
			{
				if (Key.IsValid() && !Key.IsGamepadKey())
				{
					KeyNames.AddUnique(Key.GetDisplayName(false).ToString());
				}
			}
		}
	}

	return KeyNames;
}

void ULCOObjectiveGuideWidget::RefreshTexts()
{
	if (ObjectiveLabelText)
	{
		ObjectiveLabelText->SetText(GetUIText(ObjectiveLabelKey));
	}

	if (ObjectiveText)
	{
		const ALCOWaypointMarker* CurrentMarker = Marker.Get();
		FName TextKey = !ExplicitObjectiveKey.IsNone() ? ExplicitObjectiveKey
			: (CurrentMarker && !CurrentMarker->GetObjectiveTextKey().IsNone() ? CurrentMarker->GetObjectiveTextKey() : DefaultObjectiveTextKey);
		// "사고 당일 행적을 알아보자"는 호텔 안 사람들에게 묻는 목표 → 야외에 있을 때는 먼저 호텔로 돌아가라고 표시
		if (TextKey == FName(TEXT("OBJECTIVE_C1_ASK_WITNESSES")) && GetWorld()
			&& UWorld::RemovePIEPrefix(GetWorld()->GetMapName()) == TEXT("Test_OutdoorSetting"))
		{
			TextKey = TEXT("OBJECTIVE_C1_RETURN_TO_HOTEL");
		}
		FText Text = GetUIText(TextKey);
		if (Text.IsEmpty() || Text.ToString() == TextKey.ToString())
		{
			Text = FText::FromName(TextKey);
		}
		ObjectiveText->SetText(Text);
	}

	for (int32 Index = 0; Index < HintRows.Num() && Index < ControlHints.Num(); ++Index)
	{
		const FText Label = GetUIText(ControlHints[Index].LabelKey);
		HintRows[Index].LabelText->SetText(Label);
		HintRows[Index].LabelText->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		RebuildKeycaps(HintRows[Index], BuildKeyNames(ControlHints[Index]));
	}
}

void ULCOObjectiveGuideWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bStarted)
	{
		return;
	}

	// 다른 UI가 열려 있으면 전체를 빠르게 숨기고, 닫히면 다시 표시
	const float SuppressStep = SuppressFadeTime > 0.f ? InDeltaTime / SuppressFadeTime : 1.f;
	SuppressAlpha = FMath::Clamp(SuppressAlpha + (bSuppressed ? -SuppressStep : SuppressStep), 0.f, 1.f);

	// 목표 달성 연출 (취소선 → 페이드 아웃)
	const float CompleteAlpha = UpdateComplete(InDeltaTime);
	if (bFinished)
	{
		return;
	}
	SetRenderOpacity(SuppressAlpha * CompleteAlpha);

	// 목표 갱신 소리 (가려져 있는 동안은 기다림)
	UpdateAppearSound(InDeltaTime);

	// 목표 문구 페이드 인 (가려져 있는 동안은 진행하지 않음)
	if (!bSuppressed && ObjectiveAlpha < 1.f)
	{
		ObjectiveAlpha = ObjectiveFadeInTime > 0.f ? FMath::Min(1.f, ObjectiveAlpha + InDeltaTime / ObjectiveFadeInTime) : 1.f;
	}
	if (ObjectivePanel)
	{
		ObjectivePanel->SetRenderOpacity(ObjectiveAlpha);
	}

	UpdateMarker(InDeltaTime);
	UpdateControls(InDeltaTime);

	bWasSuppressedLastFrame = bSuppressed;
}

void ULCOObjectiveGuideWidget::UpdateMarker(float InDeltaTime)
{
	APlayerController* PC = GetOwningPlayer();
	const ALCOWaypointMarker* CurrentMarker = Marker.Get();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	// 달성 연출이 시작되면 마커는 바로 사라짐
	if (!Pawn || !CurrentMarker || !CurrentMarker->IsMarkerEnabled() || bCompleting)
	{
		bMarkerHasDisplayPos = false;
		SetMarkerMode(false, FVector2D::ZeroVector, 0.f, 0.f, 0.f);
		return;
	}
	MarkerPulseTime += InDeltaTime;

	const float Distance = FVector::Dist(Pawn->GetActorLocation(), CurrentMarker->GetMarkerBaseLocation());
	const FVector TargetLocation = CurrentMarker->GetMarkerWorldLocation();

	// 가까워지면 서서히 사라짐
	const float Opacity = CurrentMarker->ShouldFadeWhenNear()
		? FMath::Clamp((Distance - MarkerHideDistance) / FMath::Max(MarkerFadeRange, 1.f), 0.f, 1.f)
		: 1.f;
	if (Opacity <= 0.f)
	{
		SetMarkerMode(false, FVector2D::ZeroVector, 0.f, 0.f, 0.f);
		return;
	}

	const float ViewportScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), KINDA_SMALL_NUMBER);
	const FVector2D ScreenSize = UWidgetLayoutLibrary::GetViewportSize(this) / ViewportScale;
	if (ScreenSize.X <= 0.f || ScreenSize.Y <= 0.f)
	{
		SetMarkerMode(false, FVector2D::ZeroVector, 0.f, 0.f, 0.f);
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector Local = ViewRotation.UnrotateVector(TargetLocation - ViewLocation); // X = 앞, Y = 오른쪽, Z = 위

	FVector2D ScreenPixel = FVector2D::ZeroVector;
	const bool bInFront = Local.X > 0.f;
	const bool bProjected = bInFront && UGameplayStatics::ProjectWorldToScreen(PC, TargetLocation, ScreenPixel, true);
	const FVector2D ScreenPos = ScreenPixel / ViewportScale;

	// 화면 중심 기준으로 안쪽(EdgeInsetFraction) 테두리를 넘으면 그 테두리에 붙임.
	// 화면 안 → 밖으로 넘어갈 때 같은 방향으로 이어지므로 튀지 않음
	const FVector2D Center = ScreenSize * 0.5f;
	const float Inset = 1.f - FMath::Clamp(EdgeInsetFraction, 0.f, 0.9f);
	const FVector2D HalfExtent(FMath::Max(Center.X - EdgeMargin, 1.f) * Inset, FMath::Max(Center.Y - EdgeMargin, 1.f) * Inset);
	const bool bOnScreen = bProjected
		&& FMath::Abs(ScreenPos.X - Center.X) <= HalfExtent.X
		&& FMath::Abs(ScreenPos.Y - Center.Y) <= HalfExtent.Y;

	FVector2D TargetPos = ScreenPos;
	float TargetAngle = MarkerDisplayAngle;
	FVector2D Direction;
	if (bOnScreen)
	{
		Direction = FVector2D::ZeroVector;
	}
	else if (bProjected)
	{
		Direction = ScreenPos - Center;
	}
	else if (bInFront)
	{
		Direction = FVector2D(Local.Y, -Local.Z);
	}
	else
	{
		// 카메라 뒤: 화면 아래쪽 가장자리를 가리킴 (좌우는 실제 방향대로, 높이 차이는 무시)
		Direction = FVector2D(Local.Y, FMath::Max(FMath::Abs(Local.X), 1.f));
	}
	if (!bOnScreen)
	{
		if (Direction.IsNearlyZero())
		{
			Direction = FVector2D(0.f, 1.f);
		}
		Direction.Normalize();
		const float ScaleX = FMath::Abs(Direction.X) > KINDA_SMALL_NUMBER ? HalfExtent.X / FMath::Abs(Direction.X) : TNumericLimits<float>::Max();
		const float ScaleY = FMath::Abs(Direction.Y) > KINDA_SMALL_NUMBER ? HalfExtent.Y / FMath::Abs(Direction.Y) : TNumericLimits<float>::Max();
		TargetPos = Center + Direction * FMath::Min(ScaleX, ScaleY);
		TargetAngle = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	}

	// 부드럽게 따라가기: 화면 안에서 계속 추적 중이면 바로, 가장자리로 붙거나 떨어질 때(카메라 뒤 전환 포함)는 보간
	const bool bSteadyOnScreen = bOnScreen && MarkerArrowAlpha <= 0.f;
	if (!bMarkerHasDisplayPos || bSteadyOnScreen || InDeltaTime <= 0.f)
	{
		MarkerDisplayPos = TargetPos;
	}
	else
	{
		MarkerDisplayPos = FMath::Vector2DInterpTo(MarkerDisplayPos, TargetPos, InDeltaTime, MarkerFollowSpeed);
	}
	if (!bMarkerHasDisplayPos)
	{
		MarkerDisplayAngle = TargetAngle;
		MarkerArrowAlpha = bOnScreen ? 0.f : 1.f;
	}
	else if (InDeltaTime > 0.f)
	{
		const float AngleDelta = FMath::FindDeltaAngleDegrees(MarkerDisplayAngle, TargetAngle);
		MarkerDisplayAngle = FRotator::NormalizeAxis(MarkerDisplayAngle + AngleDelta * FMath::Min(1.f, InDeltaTime * MarkerFollowSpeed * 1.5f));
		MarkerArrowAlpha = FMath::FInterpConstantTo(MarkerArrowAlpha, bOnScreen ? 0.f : 1.f, InDeltaTime, 1.f / 0.18f);
	}
	bMarkerHasDisplayPos = true;

	SetMarkerMode(MarkerArrowAlpha < 0.5f, MarkerDisplayPos, MarkerDisplayAngle, Opacity, Distance / 100.f);
}

void ULCOObjectiveGuideWidget::SetMarkerMode(bool bOnScreen, const FVector2D& Position, float AngleDegrees, float Opacity, float DistanceMeters)
{
	if (!MarkerIcon || !MarkerArrow || !MarkerDistanceText)
	{
		SetObjectiveDistance(-1.f);
		return;
	}

	SetObjectiveDistance(Opacity > 0.f ? DistanceMeters : -1.f);
	MarkerPaintOpacity = 0.f;
	if (Opacity <= 0.f)
	{
		MarkerIcon->SetVisibility(ESlateVisibility::Collapsed);
		MarkerArrow->SetVisibility(ESlateVisibility::Collapsed);
		MarkerDistanceText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 이미지를 안 넣었으면 NativePaint에서 직접 그림 (◆ + 방향 꺾쇠)
	const bool bPaintMarker = IsPlaceholderBrush(MarkerIconBrush);
	if (bPaintMarker)
	{
		MarkerIcon->SetVisibility(ESlateVisibility::Collapsed);
		MarkerArrow->SetVisibility(ESlateVisibility::Collapsed);
		MarkerPaintOpacity = Opacity;
		if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
		{
			Cached->Invalidate(EInvalidateWidgetReason::Paint);
		}
		const bool bShowDistance = bShowMarkerDistance && DistanceMeters > 0.f;
		MarkerDistanceText->SetVisibility(bShowDistance ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowDistance)
		{
			MarkerDistanceText->SetText(FText::Format(NSLOCTEXT("LCOObjectiveGuide", "DistanceFormat", "{0}m"), FText::AsNumber(FMath::RoundToInt(DistanceMeters))));
			MarkerDistanceText->SetRenderOpacity(Opacity * 0.9f);
			if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(MarkerDistanceText->Slot))
			{
				TextSlot->SetPosition(Position + FVector2D(0.f, MarkerDrawSize + 9.f));
			}
		}
		return;
	}

	UImage* Shown = bOnScreen ? MarkerIcon.Get() : MarkerArrow.Get();
	UImage* Hidden = bOnScreen ? MarkerArrow.Get() : MarkerIcon.Get();
	Hidden->SetVisibility(ESlateVisibility::Collapsed);
	Shown->SetVisibility(ESlateVisibility::HitTestInvisible);
	Shown->SetRenderOpacity(Opacity);

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Shown->Slot))
	{
		CanvasSlot->SetPosition(Position);
	}

	if (bOnScreen)
	{
		const bool bPlaceholder = IsPlaceholderBrush(MarkerIconBrush);
		Shown->SetRenderTransformAngle(bPlaceholder && bRotatePlaceholderIcon ? 45.f : 0.f);
	}
	else
	{
		Shown->SetRenderTransformAngle(AngleDegrees);
	}

	const bool bShowDistance = bShowMarkerDistance && DistanceMeters > 0.f;
	MarkerDistanceText->SetVisibility(bShowDistance ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bShowDistance)
	{
		const FSlateBrush& Brush = bOnScreen ? MarkerIconBrush : MarkerArrowBrush;
		MarkerDistanceText->SetText(FText::Format(NSLOCTEXT("LCOObjectiveGuide", "DistanceFormat", "{0}m"), FText::AsNumber(FMath::RoundToInt(DistanceMeters))));
		MarkerDistanceText->SetRenderOpacity(Opacity);
		if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(MarkerDistanceText->Slot))
		{
			TextSlot->SetPosition(Position + FVector2D(0.f, Brush.ImageSize.Y * 0.5f + 6.f));
		}
	}
}

int32 ULCOObjectiveGuideWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const float Alpha = MarkerPaintOpacity * InWidgetStyle.GetColorAndOpacityTint().A;
	if (Alpha <= 0.f || !bMarkerHasDisplayPos)
	{
		return MaxLayer;
	}

	const int32 Layer = MaxLayer + 1;
	const FVector2f C(MarkerDisplayPos);
	const float S = MarkerDrawSize;
	const float K = S / 11.f;	// 선 굵기 / 간격도 크기에 맞춰 (11 기준)
	const float LayoutScale = FMath::Max(AllottedGeometry.GetAccumulatedLayoutTransform().GetScale(), UE_SMALL_NUMBER);
	auto DrawDiamond = [&](float Radius, const FLinearColor& Fill, const FLinearColor& Outline, float OutlinePixels)
	{
		// Slate treats the ends of a polyline as separate caps even when they share a point.
		// A rotated box gives the diamond a continuous outline at all four corners.
		const float OutlineWidth = OutlinePixels / LayoutScale;
		const FVector2f Size(Radius * FMath::Sqrt(2.f) + OutlineWidth);
		FSlateBrush Brush = MakeRoundedBrush(Fill, Outline, OutlineWidth, 0.f);
		Brush.OutlineSettings.bUseBrushTransparency = false;
		FSlateDrawElement::MakeRotatedBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(C - Size * 0.5f)),
			&Brush, ESlateDrawEffect::NoPixelSnapping, UE_PI * 0.25f, TOptional<FVector2f>(),
			FSlateDrawElement::RelativeToElement, Fill);
	};
	FLinearColor Gold = AccentColor;
	Gold.A = Alpha;
	const FLinearColor Shadow(0.f, 0.f, 0.f, 0.45f * Alpha);

	// 천천히 숨 쉬는 바깥 링
	const float Pulse = 0.5f + 0.5f * FMath::Sin(MarkerPulseTime * 2.2f);
	FLinearColor Ring = Gold;
	Ring.A = Alpha * (0.22f + 0.2f * Pulse);

	// 그림자 → 바깥 링 → ◆ 외곽선 → 속 채운 작은 ◆
	DrawDiamond(S, FLinearColor::Transparent, Shadow, 4.5f * K);
	DrawDiamond(S + (5.f + Pulse * 1.5f) * K, FLinearColor::Transparent, Ring, 1.f * K);
	DrawDiamond(S, FLinearColor::Transparent, Gold, 1.8f * K);
	DrawDiamond(S * 0.42f, Gold, Gold, 0.f);

	// 화면 밖이면 마름모 바깥에 목표 방향을 가리키는 꺾쇠
	if (MarkerArrowAlpha > 0.f && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const float A = FMath::DegreesToRadians(MarkerDisplayAngle);
		const FVector2f Dir(FMath::Cos(A), FMath::Sin(A));
		const FVector2f Side(-Dir.Y, Dir.X);
		const float Head = 6.f * K;
		const FVector2f Tip = C + Dir * (S + (13.f - (1.f - MarkerArrowAlpha) * 6.f) * K);
		const FSlateResourceHandle Brush = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")));
		const FSlateRenderTransform& Transform = AllottedGeometry.GetAccumulatedRenderTransform();

		auto DrawChevron = [&](const FLinearColor& Color, float StrokePixels)
		{
			// Fill both strokes as one polygon so Slate cannot split their sharp join into two caps.
			constexpr SlateIndex PointCount = 6;
			const float HalfWidth = FMath::Min(StrokePixels * 0.5f / LayoutScale, Head * 0.65f);
			const float Feather = FMath::Min(1.f / LayoutScale, Head * 0.1f);
			TArray<FSlateVertex> Vertices;
			Vertices.Reserve(PointCount * 2);
			auto AddContour = [&](float Expansion, const FColor& Tint)
			{
				const float Corner = (HalfWidth + Expansion) / FMath::Sqrt(2.f);
				const float End = Head + Expansion / FMath::Sqrt(2.f);
				const FVector2f Points[PointCount] = {
					FVector2f(-End + Corner, End + Corner),
					FVector2f(2.f * Corner, 0.f),
					FVector2f(-End + Corner, -End - Corner),
					FVector2f(-End - Corner, -End + Corner),
					FVector2f(-2.f * Corner, 0.f),
					FVector2f(-End - Corner, End - Corner),
				};
				for (const FVector2f& Point : Points)
				{
					const FVector2f Position = Tip + Dir * Point.X + Side * Point.Y;
					Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Position, FVector2f::ZeroVector, Tint));
				}
			};
			AddContour(0.f, Color.ToFColor(true));
			AddContour(Feather, Color.CopyWithNewOpacity(0.f).ToFColor(true));

			TArray<SlateIndex> Indices = { 0, 1, 4, 0, 4, 5, 1, 2, 3, 1, 3, 4 };
			Indices.Reserve(Indices.Num() + PointCount * 6);
			for (SlateIndex Index = 0; Index < PointCount; ++Index)
			{
				const SlateIndex Next = (Index + 1) % PointCount;
				const SlateIndex Outer = Index + PointCount;
				const SlateIndex OuterNext = Next + PointCount;
				Indices.Append({ Index, Outer, OuterNext, Index, OuterNext, Next });
			}
			FSlateDrawElement::MakeCustomVerts(OutDrawElements, Layer, Brush, Vertices, Indices, nullptr, 0, 0);
		};

		DrawChevron(Shadow.CopyWithNewOpacity(Shadow.A * MarkerArrowAlpha), 4.5f * K);
		DrawChevron(Gold.CopyWithNewOpacity(Gold.A * MarkerArrowAlpha), 2.2f * K);
	}
	return Layer;
}

void ULCOObjectiveGuideWidget::SetObjectiveDistance(float DistanceMeters)
{
	if (!ObjectiveDistanceText)
	{
		return;
	}

	if (!bShowObjectiveDistance || DistanceMeters < 0.f)
	{
		ObjectiveDistanceText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ObjectiveDistanceText->SetText(FText::Format(NSLOCTEXT("LCOObjectiveGuide", "DistanceFormat", "{0}m"), FText::AsNumber(FMath::RoundToInt(DistanceMeters))));
	ObjectiveDistanceText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

float ULCOObjectiveGuideWidget::GetActionMagnitude(UInputAction* Action) const
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	const UEnhancedPlayerInput* PlayerInput = InputSubsystem ? InputSubsystem->GetPlayerInput() : nullptr;
	return (Action && PlayerInput) ? PlayerInput->GetActionValue(Action).GetMagnitude() : 0.f;
}

bool ULCOObjectiveGuideWidget::HasFinishedControlTutorial() const
{
	const UGameInstance* GI = GetGameInstance();
	const ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	return Notebook && Notebook->HasEntry(TEXT("E01"));
}

void ULCOObjectiveGuideWidget::UpdateControls(float InDeltaTime)
{
	if (HasFinishedControlTutorial())
	{
		bControlsDisabled = true;
		if (ControlsPanel) ControlsPanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (bControlsDisabled || !ControlsPanel)
	{
		return;
	}

	// 사진 팝업이 같은 자리에 떠 있는 동안 조작키 패널만 숨김 (다른 UI 숨김과 같은 속도로 페이드)
	const float OccludeStep = SuppressFadeTime > 0.f ? InDeltaTime / SuppressFadeTime : 1.f;
	ControlsOccludeAlpha = FMath::Clamp(ControlsOccludeAlpha + (bControlsOccluded ? -OccludeStep : OccludeStep), 0.f, 1.f);
	ControlsPanel->SetRenderOpacity(ControlsOccludeAlpha);

	// 가려져 있던 동안의 입력(대화 넘기기 등)은 세지 않음
	// 직전 프레임까지 보이고 있었으면 셈 (수첩 키처럼 누르는 순간 UI가 열리는 경우)
	const bool bCountInput = !bSuppressed || !bWasSuppressedLastFrame;
	if (!bCountInput)
	{
		return;
	}

	// 한 번 한 조작은 흐리게 (다 해도 안내는 계속 표시)
	for (FHintRow& Row : HintRows)
	{
		if (!Row.bDone && GetActionMagnitude(Row.Action) > ActionDoneThreshold)
		{
			Row.bDone = true;
			if (Row.KeysBox)
			{
				Row.KeysBox->SetRenderOpacity(DoneRowOpacity);
			}
			if (Row.LabelText)
			{
				Row.LabelText->SetRenderOpacity(DoneRowOpacity);
			}
		}
	}
}
