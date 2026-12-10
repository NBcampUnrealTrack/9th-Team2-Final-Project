#include "UI/LCOKeyHintBarWidget.h"
#include "UI/LCOControlHints.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Localization/LCOLocalizationSubsystem.h"

void ULCOKeyHintBarWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	BuildWidgetTree();
}

void ULCOKeyHintBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshKeyHints);
	}
	RefreshKeyHints();
}

void ULCOKeyHintBarWidget::NativeDestruct()
{
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void ULCOKeyHintBarWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas) return;
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("KeyHintRoot"));
	RootCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	UObject* FontAsset = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FLinearColor KeyColor(0.686f, 0.658f, 0.604f, 1.f);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("KeyHints"));
	Row->SetVisibility(ESlateVisibility::HitTestInvisible);
	auto MakeKeycap = [&](const FName& Name, const FText& Text, UTextBlock*& OutText)
	{
		UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(FLinearColor::Transparent);
		Brush.OutlineSettings.CornerRadii = FVector4(2.f, 2.f, 2.f, 2.f);
		Brush.OutlineSettings.Width = 1.f;
		Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.686f, 0.658f, 0.604f, 0.6f));
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.bUseBrushTransparency = false;
		Cap->SetBrush(Brush);
		Cap->SetPadding(FMargin(6.f, 1.f, 6.f, 1.f));
		OutText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		OutText->SetFont(FSlateFontInfo(FontAsset, 12));
		OutText->SetColorAndOpacity(FSlateColor(KeyColor));
		OutText->SetText(Text);
		Cap->SetContent(OutText);
		if (UHorizontalBoxSlot* CapSlot = Row->AddChildToHorizontalBox(Cap))
		{
			CapSlot->SetVerticalAlignment(VAlign_Center);
			CapSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		}
	};
	UTextBlock* EscapeText = nullptr;
	MakeKeycap(TEXT("Keycap_Esc"), FText::FromString(TEXT("Esc")), EscapeText);
	UTextBlock* CancelText = nullptr;
	MakeKeycap(TEXT("Keycap_Cancel"), FText::GetEmpty(), CancelText);
	CancelKeyText = CancelText;

	BackLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_Back"));
	BackLabel->SetFont(FSlateFontInfo(FontAsset, 13));
	BackLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.83f, 0.76f, 0.9f)));
	BackLabel->SetShadowOffset(FVector2D(1.f, 1.f));
	BackLabel->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.35f));
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(BackLabel)) LabelSlot->SetVerticalAlignment(VAlign_Center);
	if (UCanvasPanelSlot* HintSlot = RootCanvas->AddChildToCanvas(Row))
	{
		HintSlot->SetAnchors(FAnchors(0.f, 1.f));
		HintSlot->SetAlignment(FVector2D(0.f, 1.f));
		HintSlot->SetPosition(FVector2D(64.f, -48.f));
		HintSlot->SetAutoSize(true);
	}
}

void ULCOKeyHintBarWidget::RefreshKeyHints()
{
	LCOControlHints::RefreshBackKeycaps(this, CancelKeyText);
	if (BackLabel)
	{
		const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
		BackLabel->SetText(Localization ? Localization->GetUIText(TEXT("KEYHINT_BACK")) : FText::FromString(TEXT("Back")));
	}
}

void ULCOKeyHintBarWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshKeyHints();
}
