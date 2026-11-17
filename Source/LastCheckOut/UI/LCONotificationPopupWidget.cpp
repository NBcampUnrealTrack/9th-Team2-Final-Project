#include "UI/LCONotificationPopupWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName LCOItemAcquiredFormatKey(TEXT("NOTIFICATION_ITEM_ACQUIRED_FORMAT"));
}

ULCONotificationPopupWidget::ULCONotificationPopupWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ItemAcquiredSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Audio/SFX/Switch/SFX_Switch_Click.SFX_Switch_Click")));
}

void ULCONotificationPopupWidget::SetNotificationId(FName InNotificationId)
{
	NotificationId = InNotificationId;
	ItemID = NAME_None;
	bIsItemAcquiredNotification = false;
	SetIcon(nullptr);
	RefreshText();
}

void ULCONotificationPopupWidget::SetItemAcquiredNotification(FName InItemID, UTexture2D* InIcon)
{
	NotificationId = NAME_None;
	ItemID = InItemID;
	bIsItemAcquiredNotification = true;
	SetIcon(InIcon);
	RefreshText();
}

void ULCONotificationPopupWidget::SetIcon(UTexture2D* InIcon)
{
	const ESlateVisibility IconVisibility = InIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;

	if (Img_ItemIcon)
	{
		if (InIcon)
		{
			Img_ItemIcon->SetBrushFromTexture(InIcon, false);
		}
		Img_ItemIcon->SetVisibility(IconVisibility);
	}

	// 테두리가 있으면 테두리째 접어서 빈 칸이 남지 않게
	if (IconFrame)
	{
		IconFrame->SetVisibility(IconVisibility);
	}
}

void ULCONotificationPopupWidget::RefreshText()
{
	if (!TextBlock_Notification)
	{
		return;
	}

	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem();
	if (bIsItemAcquiredNotification)
	{
		TextBlock_Notification->SetText(BuildItemAcquiredText(LocalizationSubsystem));
		return;
	}

	if (NotificationId.IsNone())
	{
		TextBlock_Notification->SetText(FText::GetEmpty());
		return;
	}

	if (LocalizationSubsystem)
	{
		TextBlock_Notification->SetText(LocalizationSubsystem->GetUIText(NotificationId));
		return;
	}

	TextBlock_Notification->SetText(FText::FromName(NotificationId));
}

void ULCONotificationPopupWidget::StartLifetime(float HoldTime)
{
	HoldDuration = FMath::Max(0.0f, HoldTime);
	PhaseTime = 0.0f;
	Phase = EnterDuration > 0.0f ? EPhase::Enter : EPhase::Hold;

	// 첫 Tick 전에 한 프레임 보이는 것 방지
	ApplyAnimation(Phase == EPhase::Enter ? 0.0f : 1.0f, Phase == EPhase::Enter ? 0.0f : 1.0f);
}

void ULCONotificationPopupWidget::SetStackOpacity(float InStackOpacity)
{
	StackOpacity = FMath::Clamp(InStackOpacity, 0.0f, 1.0f);

	// 애니메이션 중이 아니면 바로 반영 (애니메이션 중이면 다음 Tick에서 반영)
	if (Phase == EPhase::Hold || Phase == EPhase::Idle)
	{
		ApplyAnimation(1.0f, 1.0f);
	}
}

void ULCONotificationPopupWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (Phase == EPhase::Idle || Phase == EPhase::Done)
	{
		return;
	}

	PhaseTime += InDeltaTime;

	switch (Phase)
	{
	case EPhase::Enter:
	{
		const float Alpha = FMath::Clamp(PhaseTime / EnterDuration, 0.0f, 1.0f);
		// 끝으로 갈수록 느려지는 이동 (ease-out)
		ApplyAnimation(Alpha, 1.0f - FMath::Square(1.0f - Alpha));
		if (Alpha >= 1.0f)
		{
			Phase = EPhase::Hold;
			PhaseTime = 0.0f;
		}
		break;
	}
	case EPhase::Hold:
		if (PhaseTime >= HoldDuration)
		{
			Phase = ExitDuration > 0.0f ? EPhase::Exit : EPhase::Done;
			PhaseTime = 0.0f;
		}
		break;
	case EPhase::Exit:
	{
		const float Alpha = FMath::Clamp(PhaseTime / ExitDuration, 0.0f, 1.0f);
		ApplyAnimation(1.0f - Alpha, 1.0f);
		if (Alpha >= 1.0f)
		{
			Phase = EPhase::Done;
		}
		break;
	}
	default:
		break;
	}

	if (Phase == EPhase::Done)
	{
		ApplyAnimation(0.0f, 1.0f);
		OnFinished.ExecuteIfBound(this);
	}
}

void ULCONotificationPopupWidget::ApplyAnimation(float AnimAlpha, float SlideAlpha)
{
	SetRenderOpacity(StackOpacity * FMath::Clamp(AnimAlpha, 0.0f, 1.0f));
	SetRenderTranslation(EnterOffset * (1.0f - FMath::Clamp(SlideAlpha, 0.0f, 1.0f)));
}

ULCOLocalizationSubsystem* ULCONotificationPopupWidget::GetLocalizationSubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;
}

FText ULCONotificationPopupWidget::BuildItemAcquiredText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const
{
	if (ItemID.IsNone())
	{
		return FText::GetEmpty();
	}

	const FText ItemName = LocalizationSubsystem
		? LocalizationSubsystem->GetItemText(ItemID)
		: FText::FromName(ItemID);

	if (!LocalizationSubsystem)
	{
		return ItemName;
	}

	const FText FormatText = LocalizationSubsystem->GetUIText(LCOItemAcquiredFormatKey);
	if (FormatText.IsEmpty() || FormatText.ToString() == LCOItemAcquiredFormatKey.ToString())
	{
		return ItemName;
	}

	return FText::Format(FormatText, ItemName);
}
