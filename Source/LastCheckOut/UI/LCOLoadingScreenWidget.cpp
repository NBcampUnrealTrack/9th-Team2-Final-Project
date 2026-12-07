#include "UI/LCOLoadingScreenWidget.h"

#include "Components/TextBlock.h"
#include "HAL/PlatformTime.h"
#include "UI/LCOLoadingSettings.h"
#include "UI/LCOLoadingTipRotation.h"
#include "Localization/LCOLocalizationSubsystem.h"

ULCOLoadingScreenWidget::ULCOLoadingScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	LoadingTipKeys =
	{
		FName(TEXT("LOADING_TIP_001")),
		FName(TEXT("LOADING_TIP_002")),
		FName(TEXT("LOADING_TIP_003")),
		FName(TEXT("LOADING_TIP_004"))
	};
}

void ULCOLoadingScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindLocalizationEvents();
	SelectRandomTip();
	RefreshTipText();
	TipStartTime = FPlatformTime::Seconds();
	if (Text_Tip) Text_Tip->SetRenderOpacity(1.f);
}

void ULCOLoadingScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	int32 Index;
	float Opacity;
	LCOLoadingTips::Evaluate(FPlatformTime::Seconds() - TipStartTime, ULCOLoadingSettings::Get()->TipRotateSeconds,
		SessionTipKeys.Num(), TipStartIndex, Index, Opacity);
	if (SessionTipKeys.IsValidIndex(Index) && CurrentTipKey != SessionTipKeys[Index])
	{
		CurrentTipKey = SessionTipKeys[Index];
		RefreshTipText();
	}
	if (Text_Tip) Text_Tip->SetRenderOpacity(Opacity);
}

void ULCOLoadingScreenWidget::NativeDestruct()
{
	UnbindLocalizationEvents();

	Super::NativeDestruct();
}

void ULCOLoadingScreenWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshTipText();
}

void ULCOLoadingScreenWidget::SelectRandomTip()
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;
	TArray<FName> TipKeys = LocalizationSubsystem
		? LocalizationSubsystem->GetUITextKeysWithPrefix(TEXT("LOADING_TIP_"))
		: TArray<FName>();
	if (TipKeys.IsEmpty())
	{
		// Keep the existing defaults (and any authored override) only as a fallback.
		TipKeys = LoadingTipKeys;
	}

	SessionTipKeys = MoveTemp(TipKeys);
	TipStartIndex = SessionTipKeys.IsEmpty() ? 0 : FMath::RandRange(0, SessionTipKeys.Num() - 1);
	CurrentTipKey = SessionTipKeys.IsEmpty() ? NAME_None : SessionTipKeys[TipStartIndex];
}

void ULCOLoadingScreenWidget::RefreshTipText()
{
	if (!Text_Tip)
	{
		return;
	}

	if (CurrentTipKey.IsNone())
	{
		Text_Tip->SetText(FText::GetEmpty());
		return;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;

	Text_Tip->SetText(LocalizationSubsystem
		? LocalizationSubsystem->GetUIText(CurrentTipKey)
		: FText::FromName(CurrentTipKey));
}

void ULCOLoadingScreenWidget::BindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		LocalizationSubsystem->OnLanguageChanged.AddDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}

void ULCOLoadingScreenWidget::UnbindLocalizationEvents()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULCOLocalizationSubsystem* LocalizationSubsystem = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		LocalizationSubsystem->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
}
