#include "UI/LCODialogueLogButtonWidget.h"
#include "UI/LCOControlHints.h"
#include "Engine/GameInstance.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Player/LCOPlayerController.h"

ULCODialogueLogButtonWidget::ULCODialogueLogButtonWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	FontObject = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font")));
}

void ULCODialogueLogButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	BuildWidgetTree();

	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCODialogueLogButtonWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 화면에 올라갈 때마다(대화를 열 때마다) 현재 언어로 다시 읽음
	HandleLanguageChanged(NAME_None);
	RefreshLogAvailability();
	RefreshLogKeycap();
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshLogKeycap);
		Settings->OnGamepadBindingsChanged.AddUObject(this, &ThisClass::RefreshLogKeycap);
	}
}

void ULCODialogueLogButtonWidget::NativeDestruct()
{
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.RemoveAll(this);
		Settings->OnGamepadBindingsChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void ULCODialogueLogButtonWidget::RefreshLogKeycap()
{
	if (!KeyText) return;
	if (!LCOControlHints::UsesGamepad(this))
	{
		KeyText->SetText(FText::AsCultureInvariant(TEXT("L")));
		ULCOGamepadGlyph::SyncTextBlock(KeyText);
		return;
	}
	const FKey Key = LCOControlHints::GetDialogueLogGamepadKey(this);
	const FText Label = ULCOGameSettingsSubsystem::GetGamepadButtonLabel(Key);
	KeyText->SetText(Key == EKeys::Gamepad_LeftThumbstick ? Label
		: FText::Format(FText::AsCultureInvariant(TEXT("D-pad {0}")), Label));
	ULCOGamepadGlyph::SyncTextBlock(KeyText);
}

void ULCODialogueLogButtonWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshLogAvailability();
}

void ULCODialogueLogButtonWidget::RefreshLogAvailability()
{
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer());
	if (LogButton)
	{
		// Keep the host ticking so an expired weak block source restores the button automatically.
		LogButton->SetVisibility(LCOPC && LCOPC->IsDialogueLogBlocked() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void ULCODialogueLogButtonWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas)
	{
		return;
	}

	// "기록 L" 버튼: 대사 본문과 같은 나눔명조
	UObject* FontAsset = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	if (!FontAsset) FontAsset = FontObject.LoadSynchronous();
	const FSlateFontInfo LabelFont(FontAsset, 14);
	const FSlateFontInfo KeyFont(FontAsset, 12);

	// 전체 화면 캔버스는 클릭을 통과시키고 버튼만 받음
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("LogButtonRoot"));
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	// 클릭 받는 부분 (Border는 포커스를 받지 않아 대화창 포커스 유지). 클릭은 NativeOnMouseButtonDown에서 처리
	LogButton = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DialogueLogButton"));
	LogButton->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	LogButton->SetPadding(FMargin(10.f, 6.f));
	LogButton->SetVisibility(ESlateVisibility::Visible);

	UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Content->SetVisibility(ESlateVisibility::HitTestInvisible);
	LogButton->SetContent(Content);

	LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetFont(LabelFont);
	LabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.93f, 0.92f, 0.90f, 1.f)));
	HandleLanguageChanged(NAME_None);
	if (UHorizontalBoxSlot* LabelSlot = Content->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(6.f, 2.f, 10.f, 2.f));
	}

	// 키 안내 "L": 다른 화면 키캡(아래 안내 바 Esc 등)과 같은 모양 (속 비우고 얇은 테두리)
	const FLinearColor KeyColor(0.686f, 0.658f, 0.604f, 1.f);
	UBorder* KeyBadge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	UWidget* KeyBadgeBox = LCOKeycapStyle::Wrap(WidgetTree, KeyBadge);
	KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	KeyText->SetFont(KeyFont);
	KeyText->SetJustification(ETextJustify::Center);
	KeyText->SetColorAndOpacity(FSlateColor(KeyColor));
	KeyBadge->SetContent(KeyText);
	RefreshLogKeycap();
	if (UHorizontalBoxSlot* KeySlot = Content->AddChildToHorizontalBox(KeyBadgeBox))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
	}

	if (UCanvasPanelSlot* ButtonSlot = RootCanvas->AddChildToCanvas(LogButton))
	{
		ButtonSlot->SetAnchors(FAnchors(0.f, 1.f));
		ButtonSlot->SetAlignment(FVector2D(0.f, 1.f));
		ButtonSlot->SetAutoSize(true);
		ButtonSlot->SetPosition(FVector2D(ButtonOffset.X, -ButtonOffset.Y));
	}
}

FReply ULCODialogueLogButtonWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 루트 캔버스는 클릭을 통과시키므로 여기 오는 클릭은 버튼(Border) 위 클릭뿐
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(GetOwningPlayer()))
		{
			LCOPC->ToggleDialogueLog();
		}
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void ULCODialogueLogButtonWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	if (LogButton)
	{
		LogButton->SetBrushColor(FLinearColor(0.15f, 0.13f, 0.10f, 0.75f));
	}
}

void ULCODialogueLogButtonWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	if (LogButton)
	{
		LogButton->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	}
}

void ULCODialogueLogButtonWidget::HandleLanguageChanged(FName NewLanguage)
{
	if (!LabelText)
	{
		return;
	}

	FText Label = FText::FromString(TEXT("기록"));
	if (const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		const FText Localized = Localization->GetDialogueLogText(TEXT("DIALOGUE_LOG_BUTTON"));
		if (!Localized.IsEmpty() && Localized.ToString() != TEXT("DIALOGUE_LOG_BUTTON"))
		{
			Label = Localized;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCODialogueLog] Missing text 'DIALOGUE_LOG_BUTTON' in Localization/DialogueLog.csv (language = %s) -> fallback"),
				*Localization->GetLanguage().ToString());
		}
	}
	LabelText->SetText(Label);
}
