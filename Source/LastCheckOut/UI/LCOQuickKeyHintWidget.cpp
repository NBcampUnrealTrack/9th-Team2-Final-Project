#include "UI/LCOQuickKeyHintWidget.h"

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
#include "UI/LCOControlHints.h"
#include "UI/LCOGamepadGlyph.h"

namespace
{
	constexpr float QuickKeyFadeSeconds = 0.25f;
}

void ULCOQuickKeyHintWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	BuildWidgetTree();
}

void ULCOQuickKeyHintWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshTexts);
		Settings->OnGamepadBindingsChanged.AddUObject(this, &ThisClass::RefreshTexts);
		Settings->OnSettingsChanged.AddUniqueDynamic(this, &ThisClass::HandleSettingsChanged);
	}
	RefreshTexts();
	ApplyAlpha();
}

void ULCOQuickKeyHintWidget::NativeDestruct()
{
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>() : nullptr)
	{
		Settings->OnControlHintModeChanged.RemoveAll(this);
		Settings->OnGamepadBindingsChanged.RemoveAll(this);
		Settings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::HandleSettingsChanged);
	}
	Super::NativeDestruct();
}

void ULCOQuickKeyHintWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const float Target = bShown ? 1.f : 0.f;
	if (!FMath::IsNearlyEqual(ShownAlpha, Target))
	{
		ShownAlpha = FMath::FInterpConstantTo(ShownAlpha, Target, InDeltaTime, 1.f / QuickKeyFadeSeconds);
		ApplyAlpha();
	}
}

void ULCOQuickKeyHintWidget::ApplyAlpha()
{
	SetRenderOpacity(ShownAlpha);
	// 완전히 사라지면 아예 숨김 (안 그러면 테두리 선만 남음)
	if (HintRow)
	{
		const ESlateVisibility Wanted = ShownAlpha > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		if (HintRow->GetVisibility() != Wanted) HintRow->SetVisibility(Wanted);
	}
	const bool bPad = LCOControlHints::UsesGamepad(this);
	for (UBorder* Cap : KeyCaps)
	{
		// 패드 모드면 테두리를 그림 코드가 숨겨 두므로 건드리지 않음
		if (Cap && !bPad) Cap->SetBrush(LCOKeycapStyle::MakeBrush(0.6f * ShownAlpha));
	}
}

void ULCOQuickKeyHintWidget::SetShown(bool bInShown, bool bInstant)
{
	bShown = bInShown;
	if (bInstant && !bInShown && ShownAlpha > 0.f)
	{
		ShownAlpha = 0.f;
		ApplyAlpha();
	}
}

void ULCOQuickKeyHintWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshTexts();
}

void ULCOQuickKeyHintWidget::HandleSettingsChanged()
{
	RefreshTexts();
}

void ULCOQuickKeyHintWidget::BuildWidgetTree()
{
	if (!WidgetTree || RootCanvas) return;
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("QuickKeyRoot"));
	RootCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	// 아래 안내 바(뒤로 / 닫기)와 같은 글꼴 / 키캡 모양
	UObject* FontAsset = LoadObject<UObject>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FLinearColor KeyColor(0.686f, 0.658f, 0.604f, 1.f);
	const FLinearColor LabelColor(0.86f, 0.83f, 0.76f, 0.9f);

	HintRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("QuickKeyHints"));
	HintRow->SetVisibility(ESlateVisibility::HitTestInvisible);

	auto AddHint = [&](const TCHAR* Name, TObjectPtr<UTextBlock>& OutKey, TObjectPtr<UTextBlock>& OutLabel, bool bFirst)
	{
		// 키캡 공통 규격 (LCOKeycapStyle: 한 글자 키는 같은 크기 네모)
		UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(*FString::Printf(TEXT("Keycap_%s"), Name)));
		UWidget* CapBox = LCOKeycapStyle::Wrap(WidgetTree, Cap);
		KeyCaps.Add(Cap);
		OutKey = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*FString::Printf(TEXT("Txt_Keycap_%s"), Name)));
		OutKey->SetFont(FSlateFontInfo(FontAsset, LCOKeycapStyle::FontSize));
		OutKey->SetColorAndOpacity(FSlateColor(KeyColor));
		OutKey->SetJustification(ETextJustify::Center);
		Cap->SetContent(OutKey);
		if (UHorizontalBoxSlot* CapSlot = HintRow->AddChildToHorizontalBox(CapBox))
		{
			CapSlot->SetVerticalAlignment(VAlign_Center);
			CapSlot->SetPadding(FMargin(bFirst ? 0.f : 22.f, 0.f, 6.f, 0.f));
		}

		OutLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*FString::Printf(TEXT("Txt_Label_%s"), Name)));
		OutLabel->SetFont(FSlateFontInfo(FontAsset, 13));
		OutLabel->SetColorAndOpacity(FSlateColor(LabelColor));
		OutLabel->SetShadowOffset(FVector2D(1.f, 1.f));
		OutLabel->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.35f));
		if (UHorizontalBoxSlot* LabelSlot = HintRow->AddChildToHorizontalBox(OutLabel))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}
	};
	AddHint(TEXT("Inventory"), Txt_Keycap_Inventory, Txt_Label_Inventory, true);
	AddHint(TEXT("Map"), Txt_Keycap_Map, Txt_Label_Map, false);

	if (UCanvasPanelSlot* HintSlot = RootCanvas->AddChildToCanvas(HintRow))
	{
		HintSlot->SetAnchors(FAnchors(0.f, 1.f));
		HintSlot->SetAlignment(FVector2D(0.f, 1.f));
		HintSlot->SetPosition(FVector2D(64.f, -26.f));	// 다른 안내보다 조금 더 아래
		HintSlot->SetAutoSize(true);
	}
}

void ULCOQuickKeyHintWidget::RefreshTexts()
{
	if (!Txt_Keycap_Inventory || !Txt_Keycap_Map) return;
	const bool bPad = LCOControlHints::UsesGamepad(this);

	// 인벤토리: 키 설정 따라감 / 지도: 키보드 M, 패드 십자키 위 (둘 다 고정)
	Txt_Keycap_Inventory->SetText(LCOControlHints::GetActionKeyDisplayText(this, TEXT("Inventory"), EKeys::I));
	Txt_Keycap_Map->SetText(bPad ? ULCOGameSettingsSubsystem::GetGamepadButtonLabel(EKeys::Gamepad_DPad_Up)
		: FText::AsCultureInvariant(TEXT("M")));

	const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Txt_Label_Inventory) Txt_Label_Inventory->SetText(Localization ? Localization->GetUIText(TEXT("KEYBIND_INVENTORY")) : FText::FromString(TEXT("인벤토리")));
	if (Txt_Label_Map) Txt_Label_Map->SetText(Localization ? Localization->GetUIText(TEXT("MAP_SCREEN_TITLE")) : FText::FromString(TEXT("지도")));

	// 패드 모드면 키캡 글자 → 버튼 그림 (키보드로 돌아오면 테두리를 지금 투명도로 다시)
	ULCOGamepadGlyph::SyncTextBlocks(this);
	ApplyAlpha();
}
