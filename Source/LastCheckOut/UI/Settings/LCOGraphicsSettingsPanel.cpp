#include "UI/Settings/LCOGraphicsSettingsPanel.h"

#include "Components/Button.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/CheckBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "UI/Settings/LCOGraphicsConfirmWidget.h"
#include "Engine/LocalPlayer.h"
#include "UI/LCONotificationSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"

namespace
{
	struct FWindowModeOption
	{
		EWindowMode::Type Mode;
		const TCHAR* TextKey;
	};

	const FWindowModeOption WindowModeOptions[] =
	{
		{ EWindowMode::Fullscreen, TEXT("SETTINGS_WINDOW_FULLSCREEN") },
		{ EWindowMode::WindowedFullscreen, TEXT("SETTINGS_WINDOW_BORDERLESS") },
		{ EWindowMode::Windowed, TEXT("SETTINGS_WINDOW_WINDOWED") }
	};
	
	// ULCOGameSettingsSubsystem 그래픽 프리셋 순서 (0 슈퍼 최저 ~ 5 최고)
	const TCHAR* QualityOptionKeys[] =
	{
		TEXT("SETTINGS_QUALITY_SUPERLOWEST"),
		TEXT("SETTINGS_QUALITY_LOWEST"),
		TEXT("SETTINGS_QUALITY_LOW"),
		TEXT("SETTINGS_QUALITY_MEDIUM"),
		TEXT("SETTINGS_QUALITY_HIGH"),
		TEXT("SETTINGS_QUALITY_EPIC")
	};

	// 0 = 무제한
	const float FrameRateLimitPresets[] = { 30.f, 60.f, 120.f, 144.f, 0.f };

	constexpr int32 NumWindowModeOptions = UE_ARRAY_COUNT(WindowModeOptions);
	constexpr int32 NumQualityOptions = UE_ARRAY_COUNT(QualityOptionKeys);
	constexpr int32 ConfirmWidgetZOrder = 100;

	void SelectComboBoxIndex(UComboBoxString* ComboBox, int32 Index)
	{
		if (Index >= 0 && Index < ComboBox->GetOptionCount())
		{
			ComboBox->SetSelectedIndex(Index);
		}
		else
		{
			ComboBox->ClearSelection();
		}
	}

	FString GetResolutionDisplayName(const FIntPoint& Resolution)
	{
		return FString::Printf(TEXT("%d x %d"), Resolution.X, Resolution.Y);
	}

	bool IsSameFrameRate(float A, float B)
	{
		return FMath::Abs(A - B) < 0.5f;
	}
}

TSharedRef<SWidget> ULCOGraphicsSettingsPanel::RebuildWidget()
{
	BuildDynamicResolutionRow();
	return Super::RebuildWidget();
}

// 모션 블러 줄을 복제해 바로 아래에 동적 해상도 줄을 만든다 (WBP 수정 없이)
void ULCOGraphicsSettingsPanel::BuildDynamicResolutionRow()
{
	if (DynamicResolutionCheckBox || !WidgetTree || !MotionBlurText || !MotionBlurCheckBox) return;

	const USizeBox* ExistingSize = Cast<USizeBox>(GetWidgetFromName(TEXT("RowSize_MotionBlurRow")));
	const UBorder* ExistingBorder = Cast<UBorder>(GetWidgetFromName(TEXT("MotionBlurRow")));
	const UHorizontalBox* ExistingContents = Cast<UHorizontalBox>(MotionBlurText->GetParent());
	const USizeBox* ExistingControl = Cast<USizeBox>(MotionBlurCheckBox->GetParent());
	const UImage* ExistingDivider = Cast<UImage>(GetWidgetFromName(TEXT("Img_Div_MotionBlurRow")));
	UVerticalBox* Layout = ExistingSize ? Cast<UVerticalBox>(ExistingSize->GetParent()) : nullptr;
	if (!Layout || !ExistingBorder || !ExistingContents || !ExistingControl || !ExistingDivider)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] DynamicResolution row not built (MotionBlur row layout differs)"));
		return;
	}

	USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>();
	RowSize->SetHeightOverride(ExistingSize->GetHeightOverride());
	UBorder* Row = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DynamicResolutionRow"));
	Row->SetBrush(ExistingBorder->Background);
	Row->SetBrushColor(ExistingBorder->GetBrushColor());
	Row->SetPadding(ExistingBorder->GetPadding());
	RowSize->AddChild(Row, ExistingBorder->Slot);

	UHorizontalBox* Contents = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChild(Contents, ExistingContents->Slot);

	DynamicResolutionText = WidgetTree->ConstructWidget<UTextBlock>();
	DynamicResolutionText->SetFont(MotionBlurText->GetFont());
	DynamicResolutionText->SetColorAndOpacity(MotionBlurText->GetColorAndOpacity());
	Contents->AddChild(DynamicResolutionText, MotionBlurText->Slot);

	USizeBox* Control = WidgetTree->ConstructWidget<USizeBox>();
	Control->SetWidthOverride(ExistingControl->GetWidthOverride());
	Contents->AddChild(Control, ExistingControl->Slot);
	DynamicResolutionCheckBox = WidgetTree->ConstructWidget<UCheckBox>();
	DynamicResolutionCheckBox->SetWidgetStyle(MotionBlurCheckBox->GetWidgetStyle());
	Control->AddChild(DynamicResolutionCheckBox, MotionBlurCheckBox->Slot);

	UImage* Divider = WidgetTree->ConstructWidget<UImage>();
	FSlateBrush DividerBrush = ExistingDivider->GetBrush();
	DividerBrush.SetImageSize(FVector2D(DividerBrush.GetImageSize().X, 2.f));
	Divider->SetBrush(DividerBrush);
	Divider->SetVisibility(ExistingDivider->GetVisibility());
	const int32 InsertionIndex = Layout->GetChildIndex(ExistingDivider) + 1;
	Layout->InsertChildAt(InsertionIndex, RowSize, ExistingSize->Slot);
	Layout->InsertChildAt(InsertionIndex + 1, Divider, ExistingDivider->Slot);
}

void ULCOGraphicsSettingsPanel::NativeConstruct()
{
	Super::NativeConstruct();

	InitializeGraphicsOptions();
	InitializeBrightness();
	BindControls();
	RefreshLocalizedTexts();

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Bound: WindowMode=%s Resolution=%s Quality=%s Brightness=%s VSync=%s FrameLimit=%s MotionBlur=%s Reset=%s ConfirmClass=%s"),
		WindowModeComboBox ? TEXT("O") : TEXT("X"), ResolutionComboBox ? TEXT("O") : TEXT("X"),
		QualityComboBox ? TEXT("O") : TEXT("X"), BrightnessSlider ? TEXT("O") : TEXT("X"),
		VSyncCheckBox ? TEXT("O") : TEXT("X"), FrameRateLimitComboBox ? TEXT("O") : TEXT("X"),
		MotionBlurCheckBox ? TEXT("O") : TEXT("X"), ResetGraphicsButton ? TEXT("O") : TEXT("X"),
		GraphicsConfirmWidgetClass ? TEXT("O") : TEXT("X"));
}

void ULCOGraphicsSettingsPanel::NativeDestruct()
{
	if (ConfirmWidget)
	{
		ConfirmWidget->OnFinished.RemoveDynamic(this, &ThisClass::HandleGraphicsConfirmFinished);
		ConfirmWidget->RevertAndClose();
		ConfirmWidget = nullptr;
	}

	RevertUnappliedGraphicsSettings();
	UnbindControls();

	Super::NativeDestruct();
}

void ULCOGraphicsSettingsPanel::RefreshLocalizedTexts()
{
	SetUIText(GraphicsTitleText, TEXT("SETTINGS_GRAPHICS_TITLE"));
	SetUIText(WindowModeText, TEXT("SETTINGS_WINDOW_MODE"));
	SetUIText(ResolutionText, TEXT("SETTINGS_RESOLUTION"));
	SetUIText(QualityText, TEXT("SETTINGS_QUALITY"));
	SetUIText(GraphicsApplyButtonText, TEXT("COMMON_APPLY"));
	SetUIText(GraphicsCancelButtonText, TEXT("COMMON_CANCEL"));
	SetUIText(BrightnessText, TEXT("SETTINGS_BRIGHTNESS"));
	SetUIText(VSyncText, TEXT("SETTINGS_VSYNC"));
	SetUIText(FrameRateLimitText, TEXT("SETTINGS_FRAME_LIMIT"));
	SetUIText(MotionBlurText, TEXT("SETTINGS_MOTION_BLUR"));
	SetUIText(DynamicResolutionText, TEXT("SETTINGS_DYNAMIC_RESOLUTION"));
	if (DynamicResolutionCheckBox)
	{
		DynamicResolutionCheckBox->SetToolTipText(GetUIText(TEXT("SETTINGS_DYNAMIC_RESOLUTION_TIP")));
	}
	SetUIText(ResetGraphicsButtonText, TEXT("SETTINGS_RESET_DEFAULTS"));
	
	InitializeGraphicsOptions();
}

void ULCOGraphicsSettingsPanel::HandleWindowModeSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bUpdatingControls || !WindowModeComboBox)
	{
		return;
	}

	const int32 SelectedIndex = WindowModeComboBox->GetSelectedIndex();
	if (SelectedIndex < 0 || SelectedIndex >= NumWindowModeOptions)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Window mode changed: %s"), *SelectedItem);
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetWindowMode(WindowModeOptions[SelectedIndex].Mode);
		bGraphicsSettingsDirty = true;
	}
}

void ULCOGraphicsSettingsPanel::HandleResolutionSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bUpdatingControls || !ResolutionComboBox)
	{
		return;
	}

	const int32 SelectedIndex = ResolutionComboBox->GetSelectedIndex();
	if (!ResolutionOptions.IsValidIndex(SelectedIndex))
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Resolution changed: %s"), *SelectedItem);
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetResolution(ResolutionOptions[SelectedIndex]);
		bGraphicsSettingsDirty = true;
	}
}

void ULCOGraphicsSettingsPanel::HandleQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bUpdatingControls || !QualityComboBox)
	{
		return;
	}

	const int32 SelectedIndex = QualityComboBox->GetSelectedIndex();
	if (SelectedIndex < 0 || SelectedIndex >= NumQualityOptions)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Quality changed: %s"), *SelectedItem);
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetGraphicsPreset(SelectedIndex);
		bGraphicsSettingsDirty = true;
	}
}

void ULCOGraphicsSettingsPanel::HandleGraphicsApplyClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Apply clicked"));
	ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings || ConfirmWidget)
	{
		return;
	}

	bGraphicsSettingsDirty = false;
	bChangingSettings = true;

	if (GraphicsConfirmWidgetClass)
	{
		GameSettings->ApplyGraphicsSettingsForConfirm();

		ConfirmWidget = CreateWidget<ULCOGraphicsConfirmWidget>(GetOwningPlayer(), GraphicsConfirmWidgetClass);
		if (ConfirmWidget)
		{
			ConfirmWidget->OnFinished.AddDynamic(this, &ThisClass::HandleGraphicsConfirmFinished);
			ConfirmWidget->AddToViewport(ConfirmWidgetZOrder);
			if (GameSettings->RequiresGraphicsRestart())
			{
				if (UTextBlock* ConfirmText = Cast<UTextBlock>(ConfirmWidget->GetWidgetFromName(TEXT("GraphicsConfirmText"))))
				{
					ConfirmText->SetText(FText::Format(INVTEXT("{0}\n\n{1}"), ConfirmText->GetText(), GetUIText(TEXT("SETTINGS_RESTART_REQUIRED"))));
				}
			}
		}
		else
		{
			GameSettings->ConfirmGraphicsSettings();
		}
	}
	else
	{
		GameSettings->ApplyGraphicsSettings();
	}

	bChangingSettings = false;
	if (!ConfirmWidget) ShowRestartRequiredNotice();
	
	InitializeGraphicsOptions();
	InitializeBrightness();
}

void ULCOGraphicsSettingsPanel::HandleGraphicsCancelClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Cancel clicked"));
	RevertUnappliedGraphicsSettings();
	InitializeGraphicsOptions();
}

void ULCOGraphicsSettingsPanel::HandleBrightnessChanged(float Value)
{
	if (bUpdatingControls)
	{
		return;
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		bChangingSettings = true;
		GameSettings->SetBrightness(Value);
		bChangingSettings = false;
	}
	RefreshBrightnessValueText();
}

void ULCOGraphicsSettingsPanel::HandleVSyncChanged(bool bIsChecked)
{
	if (bUpdatingControls)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] VSync changed: %s"), bIsChecked ? TEXT("true") : TEXT("false"));
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetVSyncEnabled(bIsChecked);
		bGraphicsSettingsDirty = true;
	}
}

void ULCOGraphicsSettingsPanel::HandleFrameRateLimitSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bUpdatingControls || !FrameRateLimitComboBox)
	{
		return;
	}

	const int32 SelectedIndex = FrameRateLimitComboBox->GetSelectedIndex();
	if (!FrameRateOptions.IsValidIndex(SelectedIndex))
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Frame limit changed: %s"), *SelectedItem);
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->SetFrameRateLimit(FrameRateOptions[SelectedIndex]);
		bGraphicsSettingsDirty = true;
	}
}

void ULCOGraphicsSettingsPanel::HandleDynamicResolutionChanged(bool bIsChecked)
{
	if (bUpdatingControls)
	{
		return;
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		bChangingSettings = true;
		GameSettings->SetDynamicResolutionEnabled(bIsChecked);
		bChangingSettings = false;
	}
}

void ULCOGraphicsSettingsPanel::HandleMotionBlurChanged(bool bIsChecked)
{
	if (bUpdatingControls)
	{
		return;
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		bChangingSettings = true;
		GameSettings->SetMotionBlurEnabled(bIsChecked);
		bChangingSettings = false;
	}
}

void ULCOGraphicsSettingsPanel::HandleResetGraphicsClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Reset graphics clicked"));
	ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings || ConfirmWidget)
	{
		return;
	}

	bChangingSettings = true;
	GameSettings->ResetGraphicsToDefaults();
	bChangingSettings = false;

	InitializeBrightness();

	// 화면 모드 / 해상도가 바뀔 수 있으므로 적용 + 확인 창
	HandleGraphicsApplyClicked();
}

void ULCOGraphicsSettingsPanel::HandleGraphicsConfirmFinished(bool bKept)
{
	if (ConfirmWidget)
	{
		ConfirmWidget->OnFinished.RemoveDynamic(this, &ThisClass::HandleGraphicsConfirmFinished);
		ConfirmWidget = nullptr;
	}

	InitializeGraphicsOptions();
	InitializeBrightness();
	if (bKept) ShowRestartRequiredNotice();
}

void ULCOGraphicsSettingsPanel::ShowRestartRequiredNotice()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings || !GameSettings->RequiresGraphicsRestart()) return;
	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	ULCONotificationSubsystem* Notifications = LocalPlayer ? LocalPlayer->GetSubsystem<ULCONotificationSubsystem>() : nullptr;
	if (!Notifications || !Notifications->ShowNotification(TEXT("SETTINGS_RESTART_REQUIRED"), 6.f))
	{
		ULCOMonologueSubsystem::ShowMonologueImmediate(this, GetUIText(TEXT("SETTINGS_RESTART_REQUIRED")), 6.f);
	}
}

void ULCOGraphicsSettingsPanel::HandleGameSettingsChanged()
{
	if (bChangingSettings || bGraphicsSettingsDirty || ConfirmWidget)
	{
		return;
	}

	InitializeGraphicsOptions();
	InitializeBrightness();
}

void ULCOGraphicsSettingsPanel::BindControls()
{
	if (WindowModeComboBox)
	{
		WindowModeComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleWindowModeSelectionChanged);
		WindowModeComboBox->OnSelectionChanged.AddDynamic(this, &ThisClass::HandleWindowModeSelectionChanged);
	}

	if (ResolutionComboBox)
	{
		ResolutionComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleResolutionSelectionChanged);
		ResolutionComboBox->OnSelectionChanged.AddDynamic(this, &ThisClass::HandleResolutionSelectionChanged);
	}

	if (QualityComboBox)
	{
		QualityComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleQualitySelectionChanged);
		QualityComboBox->OnSelectionChanged.AddDynamic(this, &ThisClass::HandleQualitySelectionChanged);
	}

	if (GraphicsApplyButton)
	{
		GraphicsApplyButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleGraphicsApplyClicked);
		GraphicsApplyButton->OnClicked.AddDynamic(this, &ThisClass::HandleGraphicsApplyClicked);
	}

	if (GraphicsCancelButton)
	{
		GraphicsCancelButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleGraphicsCancelClicked);
		GraphicsCancelButton->OnClicked.AddDynamic(this, &ThisClass::HandleGraphicsCancelClicked);
	}

	if (BrightnessSlider)
	{
		BrightnessSlider->OnValueChanged.RemoveDynamic(this, &ThisClass::HandleBrightnessChanged);
		BrightnessSlider->OnValueChanged.AddDynamic(this, &ThisClass::HandleBrightnessChanged);
	}

	if (VSyncCheckBox)
	{
		VSyncCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleVSyncChanged);
		VSyncCheckBox->OnCheckStateChanged.AddDynamic(this, &ThisClass::HandleVSyncChanged);
	}

	if (FrameRateLimitComboBox)
	{
		FrameRateLimitComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleFrameRateLimitSelectionChanged);
		FrameRateLimitComboBox->OnSelectionChanged.AddDynamic(this, &ThisClass::HandleFrameRateLimitSelectionChanged);
	}

	if (MotionBlurCheckBox)
	{
		MotionBlurCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleMotionBlurChanged);
		MotionBlurCheckBox->OnCheckStateChanged.AddDynamic(this, &ThisClass::HandleMotionBlurChanged);
	}
	if (DynamicResolutionCheckBox)
	{
		DynamicResolutionCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleDynamicResolutionChanged);
		DynamicResolutionCheckBox->OnCheckStateChanged.AddDynamic(this, &ThisClass::HandleDynamicResolutionChanged);
	}

	if (ResetGraphicsButton)
	{
		ResetGraphicsButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetGraphicsClicked);
		ResetGraphicsButton->OnClicked.AddDynamic(this, &ThisClass::HandleResetGraphicsClicked);
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::HandleGameSettingsChanged);
		GameSettings->OnSettingsChanged.AddDynamic(this, &ThisClass::HandleGameSettingsChanged);
	}
}

void ULCOGraphicsSettingsPanel::UnbindControls()
{
	if (WindowModeComboBox)
	{
		WindowModeComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleWindowModeSelectionChanged);
	}

	if (ResolutionComboBox)
	{
		ResolutionComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleResolutionSelectionChanged);
	}

	if (QualityComboBox)
	{
		QualityComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleQualitySelectionChanged);
	}

	if (GraphicsApplyButton)
	{
		GraphicsApplyButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleGraphicsApplyClicked);
	}

	if (GraphicsCancelButton)
	{
		GraphicsCancelButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleGraphicsCancelClicked);
	}

	if (BrightnessSlider)
	{
		BrightnessSlider->OnValueChanged.RemoveDynamic(this, &ThisClass::HandleBrightnessChanged);
	}

	if (VSyncCheckBox)
	{
		VSyncCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleVSyncChanged);
	}

	if (FrameRateLimitComboBox)
	{
		FrameRateLimitComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleFrameRateLimitSelectionChanged);
	}

	if (MotionBlurCheckBox)
	{
		MotionBlurCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleMotionBlurChanged);
	}

	if (DynamicResolutionCheckBox)
	{
		DynamicResolutionCheckBox->OnCheckStateChanged.RemoveDynamic(this, &ThisClass::HandleDynamicResolutionChanged);
	}

	if (ResetGraphicsButton)
	{
		ResetGraphicsButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleResetGraphicsClicked);
	}

	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		GameSettings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::HandleGameSettingsChanged);
	}
}

void ULCOGraphicsSettingsPanel::InitializeGraphicsOptions()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (!GameSettings)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOGraphicsSettingsPanel] Missing game settings subsystem"));
		return;
	}

	bUpdatingControls = true;

	if (WindowModeComboBox)
	{
		WindowModeComboBox->ClearOptions();
		int32 SelectedIndex = INDEX_NONE;
		const EWindowMode::Type CurrentMode = GameSettings->GetWindowMode();
		for (int32 Index = 0; Index < NumWindowModeOptions; ++Index)
		{
			WindowModeComboBox->AddOption(GetUIText(WindowModeOptions[Index].TextKey).ToString());
			if (WindowModeOptions[Index].Mode == CurrentMode)
			{
				SelectedIndex = Index;
			}
		}
		SelectComboBoxIndex(WindowModeComboBox, SelectedIndex);
	}

	if (ResolutionComboBox)
	{
		ResolutionComboBox->ClearOptions();
		ResolutionOptions = GameSettings->GetSupportedResolutions();

		const FIntPoint CurrentResolution = GameSettings->GetResolution();
		if (!ResolutionOptions.Contains(CurrentResolution))
		{
			ResolutionOptions.Add(CurrentResolution);
		}

		for (const FIntPoint& Resolution : ResolutionOptions)
		{
			ResolutionComboBox->AddOption(GetResolutionDisplayName(Resolution));
		}
		SelectComboBoxIndex(ResolutionComboBox, ResolutionOptions.IndexOfByKey(CurrentResolution));
	}
	
	if (QualityComboBox)
	{
		QualityComboBox->ClearOptions();
		for (const TCHAR* TextKey : QualityOptionKeys)
		{
			QualityComboBox->AddOption(GetUIText(TextKey).ToString());
		}
		SelectComboBoxIndex(QualityComboBox, GameSettings->GetGraphicsPreset());
	}

	if (VSyncCheckBox)
	{
		VSyncCheckBox->SetIsChecked(GameSettings->IsVSyncEnabled());
	}

	if (FrameRateLimitComboBox)
	{
		FrameRateLimitComboBox->ClearOptions();
		FrameRateOptions.Reset();
		for (const float Preset : FrameRateLimitPresets)
		{
			FrameRateOptions.Add(Preset);
		}

		// 목록에 없는 값 (ini 직접 수정 등)은 끝에 추가
		const float CurrentLimit = GameSettings->GetFrameRateLimit();
		int32 SelectedIndex = FrameRateOptions.IndexOfByPredicate([CurrentLimit](float Option) { return IsSameFrameRate(Option, CurrentLimit); });
		if (SelectedIndex == INDEX_NONE)
		{
			SelectedIndex = FrameRateOptions.Add(CurrentLimit);
		}

		for (const float Option : FrameRateOptions)
		{
			FrameRateLimitComboBox->AddOption(Option <= 0.f
				? GetUIText(TEXT("SETTINGS_FRAME_UNLIMITED")).ToString()
				: FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(Option)));
		}
		SelectComboBoxIndex(FrameRateLimitComboBox, SelectedIndex);
	}

	bUpdatingControls = false;
}

void ULCOGraphicsSettingsPanel::InitializeBrightness()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (GameSettings && MotionBlurCheckBox)
	{
		bUpdatingControls = true;
		MotionBlurCheckBox->SetIsChecked(GameSettings->IsMotionBlurEnabled());
		bUpdatingControls = false;
	}
	if (GameSettings && DynamicResolutionCheckBox)
	{
		bUpdatingControls = true;
		DynamicResolutionCheckBox->SetIsChecked(GameSettings->IsDynamicResolutionEnabled());
		bUpdatingControls = false;
	}

	if (!GameSettings || !BrightnessSlider)
	{
		return;
	}

	bUpdatingControls = true;
	BrightnessSlider->SetMinValue(ULCOGameSettingsSubsystem::MinBrightness);
	BrightnessSlider->SetMaxValue(ULCOGameSettingsSubsystem::MaxBrightness);
	BrightnessSlider->SetStepSize(0.05f);
	BrightnessSlider->SetValue(GameSettings->GetBrightness());
	bUpdatingControls = false;

	RefreshBrightnessValueText();
}

void ULCOGraphicsSettingsPanel::RefreshBrightnessValueText()
{
	const ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem();
	if (GameSettings && BrightnessValueText)
	{
		BrightnessValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), GameSettings->GetBrightness())));
	}
}

void ULCOGraphicsSettingsPanel::RevertUnappliedGraphicsSettings()
{
	if (!bGraphicsSettingsDirty)
	{
		return;
	}
	
	if (ULCOGameSettingsSubsystem* GameSettings = GetGameSettingsSubsystem())
	{
		bChangingSettings = true;
		GameSettings->RevertGraphicsSettings();
		bChangingSettings = false;
		bGraphicsSettingsDirty = false;
	}
}
