#include "UI/LCOObjectiveGuideWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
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
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Game/LCOWaypointMarker.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Styling/CoreStyle.h"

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
	ObjectiveLabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);
	ObjectiveTextFont = FCoreStyle::GetDefaultFontStyle("Regular", 22);
	MarkerDistanceFont = FCoreStyle::GetDefaultFontStyle("Regular", 12);
	ControlsLabelFont = FCoreStyle::GetDefaultFontStyle("Regular", 16);
	ControlsKeyFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);

	// 임시 도형: 이미지 없이 단색 (아이콘 = 마름모, 화살표 = 방향을 가리키는 막대)
	MarkerIconBrush.DrawAs = ESlateBrushDrawType::Image;
	MarkerIconBrush.ImageSize = FVector2D(22.f, 22.f);
	MarkerIconBrush.TintColor = FSlateColor(FLinearColor(0.95f, 0.8f, 0.45f, 1.f));

	MarkerArrowBrush.DrawAs = ESlateBrushDrawType::Image;
	MarkerArrowBrush.ImageSize = FVector2D(34.f, 12.f);
	MarkerArrowBrush.TintColor = FSlateColor(FLinearColor(0.95f, 0.8f, 0.45f, 1.f));

	// 이동 / 달리기 / 웅크리기 / 상호작용 / 수첩 (직감, 카메라는 전화 튜토리얼 카드에서 안내)
	ControlHints.Add(MakeHint(TEXT("KEYBIND_MOVE"), { TEXT("Move_Forward"), TEXT("Move_Left"), TEXT("Move_Backward"), TEXT("Move_Right") }, TEXT("IA_Move")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_SPRINT"), { TEXT("Sprint") }, TEXT("IA_Sprint")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_CROUCH"), { TEXT("Crouch") }, TEXT("IA_Crouch")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_INTERACT"), { TEXT("Interact") }, TEXT("IA_Interact")));
	ControlHints.Add(MakeHint(TEXT("KEYBIND_NOTEBOOK"), { TEXT("Notebook") }, TEXT("IA_Notebook")));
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

	// 목표 문구 (좌측 상단)
	ObjectiveBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ObjectiveBox"));
	ObjectiveLabelText = MakeText(ObjectiveLabelFont, ObjectiveLabelColor, ETextJustify::Left);
	ObjectiveText = MakeText(ObjectiveTextFont, ObjectiveTextColor, ETextJustify::Left);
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
	ObjectiveBox->AddChildToVerticalBox(ObjectiveOverlay)->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	if (UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(ObjectiveBox))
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

	MarkerIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerIcon"));
	MarkerIcon->SetBrush(MarkerIconBrush);
	MarkerIcon->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	AddMarkerChild(MarkerIcon, FVector2D(0.5f, 0.5f));

	MarkerArrow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerArrow"));
	MarkerArrow->SetBrush(MarkerArrowBrush);
	MarkerArrow->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	AddMarkerChild(MarkerArrow, FVector2D(0.5f, 0.5f));

	MarkerDistanceText = MakeText(MarkerDistanceFont, ObjectiveTextColor, ETextJustify::Center);
	AddMarkerChild(MarkerDistanceText, FVector2D(0.5f, 0.f));

	// 조작키 안내 (우측 하단, 오른쪽 정렬)
	ControlsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ControlsBox"));
	if (UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(ControlsBox))
	{
		CanvasSlot->SetAnchors(FAnchors(1.f, 1.f));
		CanvasSlot->SetAlignment(FVector2D(1.f, 1.f));
		CanvasSlot->SetPosition(FVector2D(-ControlsMargin.X, -ControlsMargin.Y));
		CanvasSlot->SetAutoSize(true);
	}

	for (const FLCOControlHintEntry& Entry : ControlHints)
	{
		FHintRow Row;
		UHorizontalBox* RowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Row.Row = RowBox;
		Row.LabelText = MakeText(ControlsLabelFont, ControlsLabelColor, ETextJustify::Right);
		Row.KeyText = MakeText(ControlsKeyFont, ControlsKeyColor, ETextJustify::Right);

		USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
		Spacer->SetSize(FVector2D(14.f, 1.f));

		RowBox->AddChildToHorizontalBox(Row.LabelText)->SetVerticalAlignment(VAlign_Center);
		RowBox->AddChildToHorizontalBox(Spacer);
		RowBox->AddChildToHorizontalBox(Row.KeyText)->SetVerticalAlignment(VAlign_Center);

		if (UVerticalBoxSlot* RowSlot = ControlsBox->AddChildToVerticalBox(RowBox))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Right);
			RowSlot->SetPadding(FMargin(0.f, 3.f));
		}

		HintRowObjects.Add(RowBox);
		HintRowObjects.Add(Row.LabelText);
		HintRowObjects.Add(Row.KeyText);
		HintRows.Add(Row);
	}
}

void ULCOObjectiveGuideWidget::StartGuide(ALCOWaypointMarker* InMarker)
{
	Marker = InMarker;
	bStarted = true;
	ObjectiveAlpha = 0.f;
	SuppressAlpha = 0.f;
	bCompletePending = false;
	bCompleting = false;
	bFinished = false;
	CompleteElapsed = 0.f;

	// 조작키 안내는 마커에서 켠 단계(도착 직후)에서만
	const bool bMarkerWantsHints = !InMarker || InMarker->ShouldShowControlHints();
	bControlsDisabled = HintRows.IsEmpty() || !bMarkerWantsHints;

	if (ObjectiveText)
	{
		ObjectiveText->SetColorAndOpacity(ObjectiveTextColor);
	}
	if (StrikeLine)
	{
		StrikeLine->SetVisibility(ESlateVisibility::Collapsed);
		StrikeLine->SetRenderScale(FVector2D(0.f, 1.f));
	}
	for (int32 Index = 0; Index < HintRows.Num() && Index < ControlHints.Num(); ++Index)
	{
		HintRows[Index].Action = ControlHints[Index].Action.LoadSynchronous();
		if (HintRows[Index].Action)
		{
			HintRowObjects.AddUnique(HintRows[Index].Action);
		}
		HintRows[Index].bDone = false;
		if (HintRows[Index].Row)
		{
			HintRows[Index].Row->SetRenderOpacity(1.f);
		}
	}

	if (ControlsBox)
	{
		ControlsBox->SetVisibility(bControlsDisabled ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		ControlsBox->SetRenderOpacity(1.f);
	}

	RefreshTexts();
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOObjectiveGuideWidget::SetSuppressed(bool bInSuppressed)
{
	bSuppressed = bInSuppressed;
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

FText ULCOObjectiveGuideWidget::BuildKeyText(const FLCOControlHintEntry& Entry) const
{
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
				KeyNames.Add(Key->GetDisplayName(false).ToString());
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

	return FText::FromString(FString::Join(KeyNames, TEXT(" ")));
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
		const FName TextKey = CurrentMarker && !CurrentMarker->GetObjectiveTextKey().IsNone()
			? CurrentMarker->GetObjectiveTextKey()
			: DefaultObjectiveTextKey;
		ObjectiveText->SetText(GetUIText(TextKey));
	}

	for (int32 Index = 0; Index < HintRows.Num() && Index < ControlHints.Num(); ++Index)
	{
		const FText Label = GetUIText(ControlHints[Index].LabelKey);
		HintRows[Index].LabelText->SetText(Label);
		HintRows[Index].LabelText->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		HintRows[Index].KeyText->SetText(BuildKeyText(ControlHints[Index]));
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

	// 목표 문구 페이드 인 (가려져 있는 동안은 진행하지 않음)
	if (!bSuppressed && ObjectiveAlpha < 1.f)
	{
		ObjectiveAlpha = ObjectiveFadeInTime > 0.f ? FMath::Min(1.f, ObjectiveAlpha + InDeltaTime / ObjectiveFadeInTime) : 1.f;
	}
	if (ObjectiveBox)
	{
		ObjectiveBox->SetRenderOpacity(ObjectiveAlpha);
	}

	UpdateMarker(InDeltaTime);
	UpdateControls(InDeltaTime);

	bWasSuppressedLastFrame = bSuppressed;
}

void ULCOObjectiveGuideWidget::UpdateMarker(float InDeltaTime)
{
	APlayerController* PC = GetOwningPlayer();
	const ALCOWaypointMarker* CurrentMarker = Marker.Get();
	// 달성 연출이 시작되면 마커는 바로 사라짐
	if (!PC || !CurrentMarker || !CurrentMarker->IsMarkerEnabled() || bCompleting)
	{
		SetMarkerMode(false, FVector2D::ZeroVector, 0.f, 0.f, 0.f);
		return;
	}

	const FVector TargetLocation = CurrentMarker->GetMarkerWorldLocation();
	const APawn* Pawn = PC->GetPawn();
	const float Distance = Pawn ? FVector::Dist(Pawn->GetActorLocation(), CurrentMarker->GetMarkerBaseLocation()) : TNumericLimits<float>::Max();

	// 가까워지면 서서히 사라짐
	const float Opacity = FMath::Clamp((Distance - MarkerHideDistance) / FMath::Max(MarkerFadeRange, 1.f), 0.f, 1.f);
	if (Opacity <= 0.f)
	{
		SetMarkerMode(false, FVector2D::ZeroVector, 0.f, 0.f, 0.f);
		return;
	}

	const float ViewportScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), KINDA_SMALL_NUMBER);
	const FVector2D ScreenSize = UWidgetLayoutLibrary::GetViewportSize(this) / ViewportScale;
	if (ScreenSize.X <= 0.f || ScreenSize.Y <= 0.f)
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector Local = ViewRotation.UnrotateVector(TargetLocation - ViewLocation); // X = 앞, Y = 오른쪽, Z = 위

	FVector2D ScreenPixel;
	const bool bInFront = Local.X > 0.f;
	const bool bProjected = bInFront && UGameplayStatics::ProjectWorldToScreen(PC, TargetLocation, ScreenPixel, true);
	const FVector2D ScreenPos = ScreenPixel / ViewportScale;

	const bool bOnScreen = bProjected
		&& ScreenPos.X >= EdgeMargin && ScreenPos.X <= ScreenSize.X - EdgeMargin
		&& ScreenPos.Y >= EdgeMargin && ScreenPos.Y <= ScreenSize.Y - EdgeMargin;

	if (bOnScreen)
	{
		SetMarkerMode(true, ScreenPos, 0.f, Opacity, Distance / 100.f);
		return;
	}

	// 화면 밖: 화면 중심에서 지점 방향으로 가장자리에 화살표
	const FVector2D Center = ScreenSize * 0.5f;
	FVector2D Direction;
	if (bProjected)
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
	if (Direction.IsNearlyZero())
	{
		Direction = FVector2D(0.f, 1.f);
	}
	Direction.Normalize();

	const FVector2D HalfExtent(FMath::Max(Center.X - EdgeMargin, 1.f), FMath::Max(Center.Y - EdgeMargin, 1.f));
	const float ScaleX = FMath::Abs(Direction.X) > KINDA_SMALL_NUMBER ? HalfExtent.X / FMath::Abs(Direction.X) : TNumericLimits<float>::Max();
	const float ScaleY = FMath::Abs(Direction.Y) > KINDA_SMALL_NUMBER ? HalfExtent.Y / FMath::Abs(Direction.Y) : TNumericLimits<float>::Max();
	const FVector2D EdgePos = Center + Direction * FMath::Min(ScaleX, ScaleY);
	const float AngleDegrees = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));

	SetMarkerMode(false, EdgePos, AngleDegrees, Opacity, Distance / 100.f);
}

void ULCOObjectiveGuideWidget::SetMarkerMode(bool bOnScreen, const FVector2D& Position, float AngleDegrees, float Opacity, float DistanceMeters)
{
	if (!MarkerIcon || !MarkerArrow || !MarkerDistanceText)
	{
		return;
	}

	if (Opacity <= 0.f)
	{
		MarkerIcon->SetVisibility(ESlateVisibility::Collapsed);
		MarkerArrow->SetVisibility(ESlateVisibility::Collapsed);
		MarkerDistanceText->SetVisibility(ESlateVisibility::Collapsed);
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

float ULCOObjectiveGuideWidget::GetActionMagnitude(UInputAction* Action) const
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	const UEnhancedPlayerInput* PlayerInput = InputSubsystem ? InputSubsystem->GetPlayerInput() : nullptr;
	return (Action && PlayerInput) ? PlayerInput->GetActionValue(Action).GetMagnitude() : 0.f;
}

void ULCOObjectiveGuideWidget::UpdateControls(float InDeltaTime)
{
	if (bControlsDisabled || !ControlsBox)
	{
		return;
	}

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
			if (Row.Row)
			{
				Row.Row->SetRenderOpacity(DoneRowOpacity);
			}
		}
	}
}
